/* Deprecated compatibility include. New code must use the BSP board resource
 * catalog and logical device map directly. */
#ifndef DRIVER_CODE_BOARD_PINS_H_
#define DRIVER_CODE_BOARD_PINS_H_

#include "bsp_board_devices.h"

#define STORAGE_SPI        (&DRV_SPI1)
#define STORAGE_SPI_INDEX  BSP_STORAGE_SPI_INSTANCE
#define STORAGE_CS_PIN     BSP_STORAGE_CS_PIN

#define NET_SPI            BSP_NETWORK_SPI
#define NET_SPI_INDEX      BSP_NETWORK_SPI_INSTANCE
#define NET_CS_PIN         BSP_NETWORK_CS_PIN
#define NET_RESET_PIN      BSP_NETWORK_RESET_PIN
#define NET_IRQ_PIN        BSP_NETWORK_IRQ_PIN
#define NET_IRQ_LINE       BSP_NETWORK_IRQ_LINE
#define NET_IRQ_PORT       BSP_NETWORK_IRQ_PORT
#define NET_IRQ_PRIORITY   BSP_NETWORK_IRQ_PRIORITY

#endif /* DRIVER_CODE_BOARD_PINS_H_ */
