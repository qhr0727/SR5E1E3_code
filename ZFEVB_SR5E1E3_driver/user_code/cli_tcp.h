/*
 * cli_tcp.h
 *
 * 远程 CLI 服务 (端口 23 telnet 兼容) 基于 lwIP netconn
 * 单连接会话 断开后回到监听可重连 与串口前端共用 cli_execute 命令核心
 */

#ifndef USER_CODE_CLI_TCP_H_
#define USER_CODE_CLI_TCP_H_

#include <stdint.h>

#define CLI_TCP_PORT    23                                                      // 监听端口 telnet 默认

typedef struct
{
    uint32_t rx_errors;                                                         // TCP 校验/长度错误 (lwIP 统计)
    uint32_t retransmits;                                                       // TCP 丢段计数 (lwIP 2.2 无重传计数 以 drop 近似)
    uint32_t timeouts;                                                          // 异常中断的会话数
    uint32_t resets;                                                            // 对端关闭/RST 的会话数
} cli_tcp_stats_t;

/* 创建远程 CLI 任务 由 net_stack_start 调用 */
void cli_tcp_start (void);

/* CLI 输出回调只入缓冲 命令执行完统一发送 */
void cli_tcp_out (const char *text, void *ctx);

/* 会话状态名 供 net 命令显示 */
const char *cli_tcp_state_name (void);

/* 统计自开机起累积，断开重连后仍可查看 */
const cli_tcp_stats_t *cli_tcp_get_stats (void);

/* 主动关闭会话 (exit 命令) */
void cli_tcp_close (void);

#endif /* USER_CODE_CLI_TCP_H_ */
