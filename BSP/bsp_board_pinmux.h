/**
 * @file    bsp_board_pinmux.h
 * @brief   SR5E1E3 physical peripheral pin resources and instance switches
 * @details This file describes board resources by peripheral instance. Device
 *          drivers select an instance and own only device-level CS/IRQ/reset
 *          signals. Application names such as LAN8651 or FRAM do not appear in
 *          this resource catalog.
 */
#ifndef BSP_BOARD_PINMUX_H_
#define BSP_BOARD_PINMUX_H_

#include <stdbool.h>
#include <stdint.h>

#include <gpio.h>
#include "Config.h"

#define BSP_BOARD_SPI_INSTANCE_COUNT    4U

#ifndef BSP_SPI1_INSTANCE_ENABLE
#define BSP_SPI1_INSTANCE_ENABLE        1U
#endif
#ifndef BSP_SPI2_INSTANCE_ENABLE
#define BSP_SPI2_INSTANCE_ENABLE        0U
#endif
#ifndef BSP_SPI3_INSTANCE_ENABLE
#define BSP_SPI3_INSTANCE_ENABLE        0U
#endif
#ifndef BSP_SPI4_INSTANCE_ENABLE
#define BSP_SPI4_INSTANCE_ENABLE        1U
#endif

#ifndef BSP_CAN1_INSTANCE_ENABLE
#define BSP_CAN1_INSTANCE_ENABLE        1U
#endif
#ifndef BSP_UART3_INSTANCE_ENABLE
#define BSP_UART3_INSTANCE_ENABLE       1U
#endif

#if ((BSP_SPI1_INSTANCE_ENABLE != 0U) && (BSP_SPI1_INSTANCE_ENABLE != 1U)) || \
    ((BSP_SPI2_INSTANCE_ENABLE != 0U) && (BSP_SPI2_INSTANCE_ENABLE != 1U)) || \
    ((BSP_SPI3_INSTANCE_ENABLE != 0U) && (BSP_SPI3_INSTANCE_ENABLE != 1U)) || \
    ((BSP_SPI4_INSTANCE_ENABLE != 0U) && (BSP_SPI4_INSTANCE_ENABLE != 1U)) || \
    ((BSP_CAN1_INSTANCE_ENABLE != 0U) && (BSP_CAN1_INSTANCE_ENABLE != 1U)) || \
    ((BSP_UART3_INSTANCE_ENABLE != 0U) && (BSP_UART3_INSTANCE_ENABLE != 1U))
#error "BSP peripheral instance enable switches must be 0 or 1"
#endif

typedef struct
{
    bool available;
    gpio_io_t sck;
    gpio_io_t miso;
    gpio_io_t mosi;
    uint32_t af;
    uint32_t sck_input;
} bsp_board_spi_pin_group_t;

typedef struct
{
    bool available;
    gpio_io_t rx;
    gpio_io_t tx;
    uint32_t rx_mode;
    uint32_t tx_mode;
} bsp_board_serial_pin_group_t;

/* Signal pins are board resources. CS remains a device-level GPIO because a
 * controller can serve several devices with separate software chip selects. */
static const bsp_board_spi_pin_group_t bsp_board_spi_pin_groups[
    BSP_BOARD_SPI_INSTANCE_COUNT] =
{
    /* SPI1: PE7=SCK, PE6=MISO, PE5=MOSI. */
    { true, gpio_iopack(GPIO_PORT_E, GPIO_PIN_7),
      gpio_iopack(GPIO_PORT_E, GPIO_PIN_6), gpio_iopack(GPIO_PORT_E, GPIO_PIN_5),
      GPIO_MODE_AFR(5U), GPIO_MODE_TRIGENR_IN_DISABLED },
    /* SPI2: the active Config.gpio route is PG11/F2/F3. */
    { true, gpio_iopack(GPIO_PORT_G, GPIO_PIN_11),
      gpio_iopack(GPIO_PORT_F, GPIO_PIN_2), gpio_iopack(GPIO_PORT_F, GPIO_PIN_3),
      GPIO_MODE_AFR(5U), GPIO_MODE_TRIGENR_IN_ENABLED },
    /* SPI3 pins are not assigned in the current board Config.gpio. */
    { false, 0U, 0U, 0U, GPIO_MODE_AFR(5U),
      GPIO_MODE_TRIGENR_IN_ENABLED },
    /* SPI4: PG5=SCK, PG6=MISO, PG7=MOSI. */
    { true, gpio_iopack(GPIO_PORT_G, GPIO_PIN_5),
      gpio_iopack(GPIO_PORT_G, GPIO_PIN_6), gpio_iopack(GPIO_PORT_G, GPIO_PIN_7),
      GPIO_MODE_AFR(5U), GPIO_MODE_TRIGENR_IN_ENABLED }
};

/* Current Config.gpio routes for the enabled board instances. */
static const bsp_board_serial_pin_group_t bsp_board_can_pin_groups[1] =
{
    { true, gpio_iopack(GPIO_PORT_A, GPIO_PIN_4),
      gpio_iopack(GPIO_PORT_A, GPIO_PIN_5), CAN1_RX_A4_CFG, CAN1_TX_A5_CFG }
};

static const bsp_board_serial_pin_group_t bsp_board_uart_pin_groups[1] =
{
    { true, gpio_iopack(GPIO_PORT_E, GPIO_PIN_9),
      gpio_iopack(GPIO_PORT_E, GPIO_PIN_10), DEBUG_UART_RX_E9_CFG,
      DEBUG_UART_TX_E10_CFG }
};

static inline bool bsp_board_spi_instance_enabled(uint32_t instance)
{
    static const uint8_t enabled[BSP_BOARD_SPI_INSTANCE_COUNT] =
    {
        (BSP_SPI1_INSTANCE_ENABLE != 0U),
        (BSP_SPI2_INSTANCE_ENABLE != 0U),
        (BSP_SPI3_INSTANCE_ENABLE != 0U),
        (BSP_SPI4_INSTANCE_ENABLE != 0U)
    };

    return (instance < BSP_BOARD_SPI_INSTANCE_COUNT) &&
           (enabled[instance] != 0U) && bsp_board_spi_pin_groups[instance].available;
}

static inline bool bsp_board_can_instance_enabled(uint32_t instance)
{
    return (instance == 0U) && (BSP_CAN1_INSTANCE_ENABLE != 0U) &&
           bsp_board_can_pin_groups[0].available;
}

static inline bool bsp_board_uart_instance_enabled(uint32_t instance)
{
    return (instance == 0U) && (BSP_UART3_INSTANCE_ENABLE != 0U) &&
           bsp_board_uart_pin_groups[0].available;
}

static inline void bsp_board_enable_can1_pins(void)
{
    const bsp_board_serial_pin_group_t *pins = &bsp_board_can_pin_groups[0];
    gpio_set_pin_mode(pins->rx, pins->rx_mode);
    gpio_set_pin_mode(pins->tx, pins->tx_mode);
}

static inline void bsp_board_enable_uart3_pins(void)
{
    const bsp_board_serial_pin_group_t *pins = &bsp_board_uart_pin_groups[0];
    gpio_set_pin_mode(pins->rx, pins->rx_mode);
    gpio_set_pin_mode(pins->tx, pins->tx_mode);
}

#endif /* BSP_BOARD_PINMUX_H_ */
