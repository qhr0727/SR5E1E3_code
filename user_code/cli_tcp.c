/*
 * cli_tcp.c
 *
 * 远程 CLI 服务 lwIP netconn 实现
 * 监听 23 单连接会话: 接收字节流 -> 过滤 telnet IAC 协商 -> 组装行 -> cli_execute
 * 输出经缓冲统一 netconn_write 服务端不回显 断开后回到监听可重连
 */

#include "cli_tcp.h"

#include <string.h>
#include <stdio.h>

#include "FreeRTOS.h"
#include "task.h"

#include "lwip/api.h"
#include "lwip/stats.h"

#include "cli.h"

#define CLI_TCP_LINE_MAX    128                                               // 命令行最大长度
#define CLI_TCP_OUT_MAX     512                                               // 输出缓冲
#define CLI_TCP_PROMPT      "cli> "

static struct netconn *cli_listen_conn;
static struct netconn *cli_session_conn;
static volatile uint8_t cli_close_req;                                        // exit 命令置位
static uint8_t cli_session_active;

static char cli_line[CLI_TCP_LINE_MAX];
static uint16_t cli_line_len;
static uint8_t cli_after_cr;                                                 // 跨 TCP 分段识别 CR LF 和 CR NUL
static char cli_out_buf[CLI_TCP_OUT_MAX];
static uint16_t cli_out_len;

static cli_tcp_stats_t cli_stats;

/*------------------------------------------------------------------*/
/* 输出缓冲                                                          */
/*------------------------------------------------------------------*/
static void cli_tcp_flush (void)
{
    if((cli_out_len > 0) && (NULL != cli_session_conn))
    {
        netconn_write(cli_session_conn, cli_out_buf, cli_out_len, NETCONN_COPY);
        cli_out_len = 0;
    }
}

void cli_tcp_out (const char *text, void *ctx)
{
    size_t len = strlen(text);

    (void)ctx;
    while(len > 0)
    {
        size_t n = (CLI_TCP_OUT_MAX - cli_out_len);

        if(n > len)
        {
            n = len;
        }
        memcpy(&cli_out_buf[cli_out_len], text, n);
        cli_out_len = (uint16_t)(cli_out_len + n);
        text += n;
        len -= n;
        if(cli_out_len >= CLI_TCP_OUT_MAX)
        {
            cli_tcp_flush();
        }
    }
}

/*------------------------------------------------------------------*/
/* Telnet IAC 过滤。保留 EC 退格命令，跳过协商及子协商内容。           */
/*------------------------------------------------------------------*/
static uint8_t cli_iac_state;                                                 // 0 正常 1 IAC 2 选项 3 子协商 4 子协商内 IAC

static void cli_tcp_input_byte (uint8_t c)
{
    switch(cli_iac_state)
    {
        case 1:                                                               // IAC 后
            if(c == 247)                                                      // IAC EC (Erase Character)
            {
                cli_iac_state = 0;
                c = '\b';
                break;
            }
            if((c >= 251) && (c <= 254))                                      // WILL/WONT/DO/DONT 后跟选项字节
            {
                cli_iac_state = 2;
            }
            else if(c == 250)                                                 // SB 子协商开始
            {
                cli_iac_state = 3;
            }
            else
            {
                cli_iac_state = 0;                                            // 其他命令 (含 IAC IAC 转义) 丢弃
            }
            return;
        case 2:                                                               // 选项字节 丢弃
            cli_iac_state = 0;
            return;
        case 3:                                                               // 子协商内容 丢弃
            if(c == 255)
            {
                cli_iac_state = 4;
            }
            return;
        case 4:                                                               // 子协商内 IAC
            cli_iac_state = (c == 240) ? 0 : 3;                               // SE 结束 否则继续子协商
            return;
        default:
            break;
    }

    if(c == 255)                                                              // IAC
    {
        cli_iac_state = 1;
        return;
    }
    if(cli_after_cr)
    {
        cli_after_cr = 0;
        if((c == '\n') || (c == '\0'))
        {
            return;
        }
    }
    if((c == '\r') || (c == '\n'))
    {
        cli_after_cr = (c == '\r');
        cli_tcp_out("\r\n", NULL);
        if(cli_line_len > 0)
        {
            cli_line[cli_line_len] = 0;
            cli_execute(cli_line, cli_tcp_out, NULL);
            cli_line_len = 0;
        }
        if(!cli_close_req)
        {
            cli_tcp_out(CLI_TCP_PROMPT, NULL);
        }
        cli_tcp_flush();
        return;
    }
    if((c == '\b') || (c == 0x7F))                                           // BS / DEL，显示由客户端本地回显
    {
        if(cli_line_len > 0)
        {
            cli_line_len --;
        }
        return;
    }
    if((c >= 0x20) && (cli_line_len < (CLI_TCP_LINE_MAX - 1)))
    {
        cli_line[cli_line_len ++] = (char)c;
    }
}

/*------------------------------------------------------------------*/
/* 会话处理                                                          */
/*------------------------------------------------------------------*/
static void cli_tcp_session (struct netconn *conn)
{
    struct netbuf *buf;
    err_t err;
    uint16_t i;
    uint8_t closed_by_peer = 0;

    cli_session_conn = conn;
    cli_session_active = 1;
    cli_close_req = 0;
    cli_line_len = 0;
    cli_after_cr = 0;
    cli_out_len = 0;
    cli_iac_state = 0;
    netconn_set_recvtimeout(conn, 100);                                       // 周期检查 close 请求

    cli_tcp_out("\r\nFreeRTOS CLI (type help)\r\n" CLI_TCP_PROMPT, NULL);
    cli_tcp_flush();

    for( ; ; )
    {
        err = netconn_recv(conn, &buf);
        if(err == ERR_TIMEOUT)
        {
            if(cli_close_req)
            {
                break;
            }
            continue;
        }
        if((err != ERR_OK) || (NULL == buf))
        {
            closed_by_peer = 1;
            break;
        }
        do
        {
            void *data;
            u16_t len;

            netbuf_data(buf, &data, &len);
            for(i = 0; (i < len) && !cli_close_req; i ++)
            {
                cli_tcp_input_byte(((const uint8_t *)data)[i]);
            }
        } while(!cli_close_req && (netbuf_next(buf) >= 0));
        netbuf_delete(buf);

        if(cli_close_req)
        {
            break;
        }
    }

    cli_tcp_flush();
    netconn_close(conn);
    netconn_delete(conn);
    cli_session_conn = NULL;
    cli_session_active = 0;
    if(closed_by_peer)
    {
        cli_stats.resets ++;
    }
    else if(!cli_close_req)
    {
        cli_stats.timeouts ++;
    }
}

/*------------------------------------------------------------------*/
// 函数简介     远程 CLI 任务 监听 23 单连接循环
//-------------------------------------------------------------------------------------------------------------------
static void cli_tcp_task (void *arg)
{
    struct netconn *conn;
    err_t err;

    (void)arg;
    cli_listen_conn = netconn_new(NETCONN_TCP);
    if(NULL == cli_listen_conn)
    {
        printf("[CLI] tcp conn create failed\r\n");
        vTaskDelete(NULL);
        return;
    }
    netconn_bind(cli_listen_conn, IP4_ADDR_ANY, CLI_TCP_PORT);
    netconn_listen(cli_listen_conn);

    for( ; ; )
    {
        err = netconn_accept(cli_listen_conn, &conn);
        if(ERR_OK == err)
        {
            cli_tcp_session(conn);
        }
        else
        {
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }
}

void cli_tcp_start (void)
{
    if(pdPASS != xTaskCreate(cli_tcp_task, "cli_tcp", 1024, NULL, 3, NULL))
    {
        printf("[CLI] create tcp task failed\r\n");
    }
}

/*------------------------------------------------------------------*/
/* 状态与统计                                                        */
/*------------------------------------------------------------------*/
const char *cli_tcp_state_name (void)
{
    return cli_session_active ? "established" : "listen";
}

const cli_tcp_stats_t *cli_tcp_get_stats (void)
{
    cli_stats.rx_errors   = lwip_stats.tcp.chkerr + lwip_stats.tcp.lenerr;
    cli_stats.retransmits = lwip_stats.tcp.drop;                                // lwIP 2.2 无重传计数 以丢段近似
    return &cli_stats;
}

void cli_tcp_close (void)
{
    cli_close_req = 1;
}
