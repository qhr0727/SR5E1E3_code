/*
 * cli.h
 *
 * RTOS 命令行核心: 命令注册表 + 解析 + 内置命令
 * 双前端共用: 远程 TCP telnet (cli_tcp.c) 与本地调试串口 (cli_uart_poll)
 */

#ifndef USER_CODE_CLI_H_
#define USER_CODE_CLI_H_

#include <stdint.h>

/* 输出回调: 由各前端提供 (TCP 会话 / 串口 printf) */
typedef void (*cli_out_fn)(const char *text, void *ctx);

/* 执行一行命令 (不含结束符) out 为输出通道 */
void cli_execute (const char *line, cli_out_fn out, void *ctx);

/* 串口 CLI 轮询: 在网络任务循环中调用 读取调试串口输入并组行执行 */
void cli_uart_poll (void);

#endif /* USER_CODE_CLI_H_ */