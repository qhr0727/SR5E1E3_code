/*
 * net_stack.h
 *
 * lwIP 网络胶水层 (FreeRTOS tcpip_thread 核心线程模型)
 * 基于 t1s_protocol 统一接口实现 10BASE-T1S 网络访问 (默认 LAN8651 后端)
 * 提供 ARP/ICMP/UDP/TCP 完整协议能力 远程 CLI 与 UDP 回显基于 netconn
 */

#ifndef USER_CODE_NET_STACK_H_
#define USER_CODE_NET_STACK_H_

#include "t1s_protocol.h"

/*------------------------------------------------------------------*/
/* 网络参数配置 按实际网段修改                                        */
/*------------------------------------------------------------------*/
#define NET_IP_ADDR                 192,168,1,100                               // 本机 IP
#define NET_NETMASK                 255,255,255,0                               // 子网掩码
#define NET_GATEWAY                 192,168,1,1                                 // 网关
#define NET_UDP_ECHO_PORT           5000                                        // UDP 回显服务端口

#define NET_STACK_TASK_STACK        1024                                        // 网络任务栈深度 字
#define NET_STACK_TASK_PRIO         3                                           // 网络任务优先级 与 tcpip 线程同级

void net_stack_start (void);                                                    // 初始化 lwIP/netif 并创建网络相关任务
void net_stack_task (void *arg);                                                // 网络任务入口 T1S 收帧喂 lwIP + 串口 CLI

/* 供 CLI 模块使用的接口 */
const uint8_t *net_stack_ip (void);                                             // 本机 IP
const t1s_ops_t *net_stack_t1s_ops (void);                                      // 本板选定的 T1S 后端
void net_stack_get_stats (uint32_t *arp, uint32_t *icmp, uint32_t *udp, uint32_t *drop); // lwIP 协议计数

#endif /* USER_CODE_NET_STACK_H_ */
