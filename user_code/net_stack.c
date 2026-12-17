/*
 * net_stack.c
 *
 * lwIP 网络胶水层: netif 对接 t1s_protocol + 收帧任务 + UDP 回显服务
 * 协议处理全部在 lwIP tcpip_thread 完成 本文件只做搬运与任务组织
 * 设备模块提供 T1S 后端，禁用时仅轮询串口 CLI
 */

#include "net_stack.h"

#include <string.h>
#include <stdio.h>

#include "FreeRTOS.h"
#include "task.h"

#include "lwip/init.h"
#include "lwip/tcpip.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/etharp.h"
#include "lwip/stats.h"
#include "lwip/api.h"

#include "devices.h"
#include "cli.h"
#include "cli_tcp.h"

/*------------------------------------------------------------------*/
/* 本机网络参数与运行状态                                            */
/*------------------------------------------------------------------*/
static const uint8_t net_ip[4]  = {NET_IP_ADDR};
static const t1s_ops_t *net_t1s;                                             // 初始化成功后才允许收发和诊断

#define NET_STATUS_PERIOD_MS  30000                                           // 状态日志周期

/* IP4_ADDR 为五参宏 配置宏展开成四个八位组需经中间宏二次展开 */
#define NET_IP4_ADDR(addr, octets)  IP4_ADDR(addr, octets)

static struct netif t1s_netif;
static uint8_t tx_frame[T1S_MAX_FRAME_SIZE];                                  // 发送线性化缓冲 (tcpip 线程上下文)
static uint8_t rx_frame[T1S_MAX_FRAME_SIZE];                                  // 接收帧缓冲 (net_task 上下文)
static uint32_t rx_alloc_drop;                                                // pbuf 分配失败丢帧计数

/*------------------------------------------------------------------*/
/* netif 回调                                                        */
/*------------------------------------------------------------------*/
static err_t netif_linkoutput (struct netif *n, struct pbuf *p)
{
    (void)n;
    if(p->tot_len > T1S_MAX_FRAME_SIZE)
    {
        return ERR_BUF;
    }
    if(pbuf_copy_partial(p, tx_frame, p->tot_len, 0) != p->tot_len)
    {
        return ERR_BUF;
    }
    return (0 == t1s_transmit(net_t1s, tx_frame, p->tot_len)) ? ERR_OK : ERR_IF;
}

static err_t netif_init_cb (struct netif *n)
{
    n->name[0] = 't';
    n->name[1] = '1';
    n->output    = etharp_output;
    n->linkoutput = netif_linkoutput;
    n->mtu       = 1500;
    n->flags     = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP;
    n->hwaddr_len = 6;
    memcpy(n->hwaddr, devices_net_config()->mac, 6);
    return ERR_OK;
}

static void netif_link_up_cb (void *arg)
{
    /* 在 tcpip 线程中置位链路，lwIP 对静态 IPv4 地址自动发送免费 ARP。 */
    netif_set_link_up((struct netif *)arg);
}

/*------------------------------------------------------------------*/
/* 收帧搬运 T1S 队列 -> lwIP (tcpip_input 线程安全)                  */
/*------------------------------------------------------------------*/
static void netif_rx_feed (void)
{
    uint16_t len;

    while(0 == t1s_receive(net_t1s, rx_frame, &len))
    {
        struct pbuf *p = pbuf_alloc(PBUF_RAW, len, PBUF_POOL);

        if(NULL != p)
        {
            pbuf_take(p, rx_frame, len);
            if(ERR_OK != tcpip_input(p, &t1s_netif))
            {
                pbuf_free(p);
            }
        }
        else
        {
            rx_alloc_drop ++;
        }
    }
}

/*------------------------------------------------------------------*/
// 函数简介     网络任务 初始化 T1S 后端后循环收帧喂 lwIP 并轮询串口 CLI
// 参数说明     *arg            任务参数 未使用
// 返回参数     void            无返回值
// 使用示例     由 net_stack_start 创建
// 备注信息     ping 本机 IP 验证 ICMP UDP 5000 回显 telnet 23 远程 CLI
//-------------------------------------------------------------------------------------------------------------------
void net_stack_task (void *arg)
{
    const t1s_ops_t *ops = devices_net();
    TickType_t last_print;
    int attempt;
    t1s_link_state_t link;
    t1s_stats_t eth;

    (void)arg;
    if(NULL == ops)
    {
        printf("[NET] disabled, serial CLI only\r\ncli> ");
        for( ; ; )
        {
            cli_uart_poll();
            vTaskDelay(1);
        }
    }

    for(attempt = 1; ; attempt ++)
    {
        TickType_t retry_start;
        if(0 == t1s_init(ops, devices_net_config()))
        {
            net_t1s = ops;
            break;
        }
        printf("[NET] t1s init failed (attempt %d), retry in 1s\r\n", attempt);
        retry_start = xTaskGetTickCount();
        do
        {
            cli_uart_poll();
            vTaskDelay(1);
        } while((xTaskGetTickCount() - retry_start) < pdMS_TO_TICKS(1000));
    }
    while(ERR_OK != tcpip_callback(netif_link_up_cb, &t1s_netif))
    {
        cli_uart_poll();
        vTaskDelay(1);
    }

    printf("[NET] ready (lwIP), ip %u.%u.%u.%u, udp echo port %u\r\n",
           net_ip[0], net_ip[1], net_ip[2], net_ip[3], (unsigned)NET_UDP_ECHO_PORT);
    printf("cli> ");                                                          // 串口 CLI 初始提示符
    last_print = xTaskGetTickCount();

    for( ; ; )
    {
        t1s_wait_event(net_t1s, 1);                                           // IRQ 唤醒 1ms 超时兜底轮询
        netif_rx_feed();
        cli_uart_poll();                                                      // 串口本地 CLI

        if((xTaskGetTickCount() - last_print) >= pdMS_TO_TICKS(NET_STATUS_PERIOD_MS))
        {
            last_print = xTaskGetTickCount();
            if((0 != t1s_link_state(net_t1s, &link)) || (0 != t1s_get_stats(net_t1s, &eth)))
            {
                printf("[NET] status unavailable\r\n");
                continue;
            }
            printf("[NET] link=%d plca=%d rx=%lu tx=%lu err=%lu ip_rx=%lu tcp_rx=%lu udp_rx=%lu\r\n",
                   link.link_up, link.plca_synced,
                   (unsigned long)eth.rx_frames, (unsigned long)eth.tx_frames,
                   (unsigned long)eth.rx_errors,
                   (unsigned long)lwip_stats.ip.recv,
                   (unsigned long)lwip_stats.tcp.recv,
                   (unsigned long)lwip_stats.udp.recv);
        }
    }
}

/*------------------------------------------------------------------*/
/* UDP 回显服务 (netconn 独立任务 替代手写 UDP Echo)                  */
/*------------------------------------------------------------------*/
static void udp_echo_task (void *arg)
{
    struct netconn *conn;
    struct netbuf *buf;
    err_t err;

    (void)arg;
    conn = netconn_new(NETCONN_UDP);
    if(NULL == conn)
    {
        printf("[NET] udp echo conn create failed\r\n");
        vTaskDelete(NULL);
        return;
    }
    netconn_bind(conn, IP4_ADDR_ANY, NET_UDP_ECHO_PORT);

    for( ; ; )
    {
        err = netconn_recv(conn, &buf);
        if(ERR_OK == err)
        {
            netconn_sendto(conn, buf, netbuf_fromaddr(buf), netbuf_fromport(buf));
            netbuf_delete(buf);
        }
        else
        {
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
}

/*------------------------------------------------------------------*/
/* 供 CLI 模块使用的接口                                             */
/*------------------------------------------------------------------*/
const uint8_t *net_stack_ip (void)
{
    return net_ip;
}

const t1s_ops_t *net_stack_t1s_ops (void)
{
    return net_t1s;
}

void net_stack_get_stats (uint32_t *arp, uint32_t *icmp, uint32_t *udp, uint32_t *drop)
{
    *arp  = lwip_stats.etharp.xmit;
    *icmp = lwip_stats.icmp.xmit;
    *udp  = lwip_stats.udp.xmit;
    *drop = lwip_stats.link.drop + rx_alloc_drop;
}

/*------------------------------------------------------------------*/
// 函数简介     初始化 lwIP 与 netif 并创建网络相关任务
// 备注信息     在调度器启动前调用 (rtos_demo_start) tcpip_init 创建核心线程
//-------------------------------------------------------------------------------------------------------------------
void net_stack_start (void)
{
    const t1s_ops_t *ops = devices_net();
    ip4_addr_t ip, mask, gw;

    if(NULL != ops)
    {
        tcpip_init(NULL, NULL);
        NET_IP4_ADDR(&ip,   NET_IP_ADDR);
        NET_IP4_ADDR(&mask, NET_NETMASK);
        NET_IP4_ADDR(&gw,   NET_GATEWAY);
        netif_add(&t1s_netif, &ip, &mask, &gw, NULL, netif_init_cb, tcpip_input);
        netif_set_default(&t1s_netif);
        netif_set_up(&t1s_netif);                                             // 链路状态由 net_task 初始化后置位
    }

    if(pdPASS != xTaskCreate(net_stack_task, "net_task", NET_STACK_TASK_STACK,
                             NULL, NET_STACK_TASK_PRIO, NULL))
    {
        printf("[NET] create net task failed\r\n");
        for( ; ; ) {}
    }
    if(NULL == ops)
    {
        return;
    }
    if(pdPASS != xTaskCreate(udp_echo_task, "udp_echo", 768, NULL, 2, NULL))
    {
        printf("[NET] create udp echo task failed\r\n");
        for( ; ; ) {}
    }
    cli_tcp_start();                                                          // 远程 CLI 任务 (telnet 23)
}
