/* 逻辑端点到 ZFEVB-SR5E1E3 的映射。复用在各端点初始化时设置。
 * 更换引脚时同时检查 Config.gpio 上电默认状态以及其他模块的占用情况。 */
#ifndef DRIVER_CODE_BOARD_PINS_H_
#define DRIVER_CODE_BOARD_PINS_H_

#include <gpio.h>
#include <exti.h>
#include <spi.h>

#define STORAGE_SPI        (&DRV_SPI1)
#define STORAGE_SCK_PIN    gpio_iopack(GPIO_PORT_E, GPIO_PIN_7)
#define STORAGE_MISO_PIN   gpio_iopack(GPIO_PORT_E, GPIO_PIN_6)
#define STORAGE_MOSI_PIN   gpio_iopack(GPIO_PORT_E, GPIO_PIN_5)
#define STORAGE_CS_PIN     gpio_iopack(GPIO_PORT_E, GPIO_PIN_8)
#define STORAGE_SPI_AF     GPIO_MODE_AFR(5U)

#define NET_SPI            (&DRV_SPI4)
#define NET_SCK_PIN        gpio_iopack(GPIO_PORT_G, GPIO_PIN_5)
#define NET_MISO_PIN       gpio_iopack(GPIO_PORT_G, GPIO_PIN_6)
#define NET_MOSI_PIN       gpio_iopack(GPIO_PORT_G, GPIO_PIN_7)
#define NET_CS_PIN         gpio_iopack(GPIO_PORT_G, GPIO_PIN_8)
#define NET_SPI_AF         GPIO_MODE_AFR(5U)
#define NET_RESET_PIN      gpio_iopack(GPIO_PORT_I, GPIO_PIN_1)
#define NET_IRQ_PIN        gpio_iopack(GPIO_PORT_I, GPIO_PIN_0)
#define NET_IRQ_LINE       EXTI_LINE_0
#define NET_IRQ_PORT       EXTI_PORT_I
#define NET_IRQ_PRIORITY   IRQ_PRIORITY_6  /* 允许调用 FreeRTOS FromISR API */

#endif
