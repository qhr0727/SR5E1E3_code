/*
 * debug_uart.h
 *
 * 调试串口兼容层声明 实现已并入 uart_config.c
 * 新代码请直接使用 protocol_code/uart_protocol.h
 */

#ifndef DRIVER_CODE_DEBUG_UART_H_
#define DRIVER_CODE_DEBUG_UART_H_

#include <stdint.h>

#include "common_typedef.h"

void    debug_uart_write_string (const char *string);
uint32  debug_uart_write_buffer (const uint8 *buffer, uint32 len);            // 返回剩余未发送字节数 0 表示全部发出
uint32  debug_uart_read_buffer  (uint8 *buff, uint32 len);                    // 非阻塞 返回实际读取字节数
void    debug_uart_init         (void);

#endif /* DRIVER_CODE_DEBUG_UART_H_ */
