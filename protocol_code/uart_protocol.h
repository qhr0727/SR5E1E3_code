/*
 * uart_protocol.h
 *
 * UART 字节流接口 (纯协议接口 不含控制器实现与后端选型)
 * 端口表示板上逻辑串口通道 控制器、引脚和时钟由平台映射
 * 当前平台实现 UART_PORT_CONSOLE (调试串口) 枚举预留扩展
 * 帧格式固定 8N1 返回值约定与其余协议层一致
 */

#ifndef PROTOCOL_CODE_UART_PROTOCOL_H_
#define PROTOCOL_CODE_UART_PROTOCOL_H_

#include <stdint.h>

typedef enum
{
    UART_PORT_CONSOLE,                                                      // 调试控制台串口
    UART_PORT_COUNT
} uart_port_t;

/*------------------------------------------------------------------*/
/* 协议 API                                                          */
/*------------------------------------------------------------------*/

/* 初始化并启动端口 0 成功 -1 失败。baudrate 为目标波特率 0 用平台默认值。
 * 仅支持平台标准波特率表中的取值 帧格式固定 8N1。重复初始化会清空接收缓冲。 */
int uart_protocol_init(uart_port_t port, uint32_t baudrate);

/* 同步发送 0 成功 -1 失败(超时或未初始化)。
 * timeout_ms 为整次调用的预算(非逐字节) 0 用默认预算 实际预算保留每字节下限。
 * 轮询实现 调度器启动前与 ISR 上下文均可用 ISR 中应限制输出长度避免长阻塞。
 * 内部不做串行化 并发调用输出可能按字节交错 需调用方自行串行化。 */
int uart_protocol_write(uart_port_t port, const uint8_t *buf, uint32_t len, uint32_t timeout_ms);

/* 读取接收数据 返回实际拷贝的字节数 (0 表示无数据 绝不返回未更新的缓冲内容)。
 * timeout_ms=0 真非阻塞立即返回 >0 至多等待相应毫秒 超时返回已收到的实际数量。
 * 仅限任务上下文调用。接收环由平台维护 环满时丢弃最旧字节。 */
uint32_t uart_protocol_read(uart_port_t port, uint8_t *buf, uint32_t len, uint32_t timeout_ms);

#endif /* PROTOCOL_CODE_UART_PROTOCOL_H_ */
