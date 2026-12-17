/*
 * lwipopts.h
 *
 * lwIP 2.2.0 工程裁剪配置 (FreeRTOS + SR5E1E3)
 * NO_SYS=0 tcpip_thread 核心线程模型 netconn API (无 socket)
 * 内存: MEM 走 FreeRTOS heap_4 (堆已扩容) MEMP/PBUF 静态池
 */

#ifndef LWIP_LWIPOPTS_H
#define LWIP_LWIPOPTS_H

/*------------------------------------------------------------------*/
/* 系统模型                                                          */
/*------------------------------------------------------------------*/
#define NO_SYS                      0
#define SYS_LIGHTWEIGHT_PROT        1
#define LWIP_NETCONN                1
#define LWIP_SOCKET                 0
#define LWIP_SO_RCVTIMEO            1                                       // netconn 接收超时 (远程 CLI 会话用)
#define LWIP_NETCONN_SEM_PER_THREAD 0
#define LWIP_TCPIP_CORE_LOCKING     0

#define TCPIP_THREAD_PRIO           3                                       // 与 net_task 同级
#define TCPIP_THREAD_STACKSIZE      1024                                    // 字
#define TCPIP_MBOX_SIZE             8
#define DEFAULT_THREAD_STACKSIZE    768
#define DEFAULT_THREAD_PRIO         2
#define DEFAULT_RAW_RECVMBOX_SIZE   4
#define DEFAULT_UDP_RECVMBOX_SIZE   4
#define DEFAULT_TCP_RECVMBOX_SIZE   4
#define DEFAULT_ACCEPTMBOX_SIZE     4

/*------------------------------------------------------------------*/
/* 协议裁剪                                                          */
/*------------------------------------------------------------------*/
#define LWIP_IPV4                   1
#define LWIP_IPV6                   0
#define LWIP_ARP                    1
#define LWIP_ICMP                   1
#define LWIP_UDP                    1
#define LWIP_TCP                    1
#define LWIP_RAW                    0
#define LWIP_DNS                    0
#define LWIP_DHCP                   0                                       // 静态 IP 与现状一致
#define LWIP_AUTOIP                 0
#define LWIP_IGMP                   0
#define LWIP_NETIF_API              0

/*------------------------------------------------------------------*/
/* 内存配置                                                          */
/*------------------------------------------------------------------*/
#define MEM_ALIGNMENT               4
#define MEM_SIZE                    (16 * 1024)                             // 堆内动态内存 (TCP 发送缓冲等)
#define MEM_LIBC_MALLOC             1                                       // 转 FreeRTOS heap_4
#define mem_clib_malloc             pvPortMalloc
#define mem_clib_calloc             lwip_port_calloc
#define mem_clib_free               vPortFree

#define MEMP_NUM_PBUF               8
#define PBUF_POOL_SIZE              8                                       // RX 池 8 x 1536B
#define PBUF_POOL_BUFSIZE           1536
#define MEMP_NUM_TCP_SEG            16
#define MEMP_NUM_TCP_PCB            4
#define MEMP_NUM_TCP_PCB_LISTEN     2
#define MEMP_NUM_NETCONN            6
#define MEMP_NUM_NETBUF             6
#define MEMP_NUM_API_MSG            8

/*------------------------------------------------------------------*/
/* TCP 参数 (交互式 CLI 流量 小窗口省 RAM)                            */
/*------------------------------------------------------------------*/
#define TCP_MSS                     1460
#define TCP_SND_BUF                 (2 * TCP_MSS)
#define TCP_WND                     (2 * TCP_MSS)
#define TCP_SND_QUEUELEN            ((4 * (TCP_SND_BUF) + (TCP_MSS - 1)) / (TCP_MSS))

/*------------------------------------------------------------------*/
/* 统计与调试                                                        */
/*------------------------------------------------------------------*/
#define LWIP_STATS                  1                                       // net 命令显示协议计数
#define LWIP_STATS_DISPLAY          0
#define LWIP_DEBUG                  0

#endif /* LWIP_LWIPOPTS_H */
