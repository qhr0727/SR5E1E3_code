/*
 * 板级服务契约。由具体平台实现，应用和器件无需包含 MCU 头文件。
 * 初始化和复位在任务或启动上下文调用，网络中断回调运行在 ISR 中。
 */
#ifndef PROTOCOL_CODE_HAL_BOARD_H_
#define PROTOCOL_CODE_HAL_BOARD_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "can_protocol.h"
#include "landtower_hal_spi.h"

typedef enum
{
    HAL_LED_RED,
    HAL_LED_GREEN,
    HAL_LED_BLUE
} hal_led_t;

void hal_board_init(void);
const canp_ops_t *hal_can(void);

typedef enum
{
    HAL_SPI_PLATFORM_STORAGE,
    HAL_SPI_PLATFORM_NETWORK,
    HAL_SPI_PLATFORM_COUNT
} hal_spi_platform_endpoint_t;

/* Board startup registers static SPI buses and devices before tasks start.
 * The getter returns NULL if startup failed or the endpoint is invalid. */
int hal_spi_platform_init(void);
hal_spi_device_t *hal_spi_platform_device(hal_spi_platform_endpoint_t endpoint);
void hal_led_set(hal_led_t led, uint8_t brightness);             /* 0..100 */
uint32_t hal_console_read(uint8_t *buf, uint32_t len);           /* 非阻塞 返回实际字节数 */
void hal_board_info(char *buf, size_t size);
void hal_reset(void);

/* 系统节拍折算为毫秒。短超时用低 32 位无符号差值处理回绕。 */
uint64_t hal_time_ms(void);
void hal_delay_ms(uint32_t ms);                                 /* 仅调度器启动后使用 */

/* 网络接口的辅助引脚。复位以逻辑有效值控制，中断读回原始电平。 */
int  hal_net_io_init(void (*on_irq)(void));                     /* 0 成功，负值失败 */
void hal_net_reset(bool asserted);
bool hal_net_irq_level(void);

#endif
