/**
 * @file    bsp_board_devices.h
 * @brief   Board-level device endpoint wiring
 * @details This is the adapter between logical devices and physical peripheral
 *          instances. Peripheral signal pins live in bsp_board_pinmux.h.
 */
#ifndef BSP_BOARD_DEVICES_H_
#define BSP_BOARD_DEVICES_H_

#include <exti.h>
#include <gpio.h>
#include <spi.h>

#ifndef LANDTOWER_NET_SPI_INSTANCE
#define LANDTOWER_NET_SPI_INSTANCE 4U
#endif

#define BSP_STORAGE_SPI_INSTANCE  0U
#define BSP_STORAGE_SPI           (&DRV_SPI1)

#if LANDTOWER_NET_SPI_INSTANCE == 2U
#define BSP_NETWORK_SPI_INSTANCE 1U
#define BSP_NETWORK_SPI           (&DRV_SPI2)
#elif LANDTOWER_NET_SPI_INSTANCE == 4U
#define BSP_NETWORK_SPI_INSTANCE 3U
#define BSP_NETWORK_SPI           (&DRV_SPI4)
#else
#error "LANDTOWER_NET_SPI_INSTANCE must be 2 or 4"
#endif

/* Device-level software chip selects. These are deliberately separate from
 * the SCK/MISO/MOSI group of the selected SPI controller. */
#define BSP_STORAGE_CS_PIN        gpio_iopack(GPIO_PORT_E, GPIO_PIN_8)
#define BSP_NETWORK_CS_PIN        gpio_iopack(GPIO_PORT_G, GPIO_PIN_8)

#define BSP_NETWORK_RESET_PIN     gpio_iopack(GPIO_PORT_I, GPIO_PIN_1)
#define BSP_NETWORK_IRQ_PIN       gpio_iopack(GPIO_PORT_I, GPIO_PIN_0)
#define BSP_NETWORK_IRQ_LINE      EXTI_LINE_0
#define BSP_NETWORK_IRQ_PORT      EXTI_PORT_I
#define BSP_NETWORK_IRQ_PRIORITY  IRQ_PRIORITY_6

#endif /* BSP_BOARD_DEVICES_H_ */
