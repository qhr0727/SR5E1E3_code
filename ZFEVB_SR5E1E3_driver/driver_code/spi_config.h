/*
 * spi_config.h
 *
 * 仅供原有 SR5E1 代码使用。旧接口由调用者控制片选，不返回传输状态。
 * 新代码通过 spi_protocol.h 使用带超时和片选的完整事务。
 */

#ifndef DRIVER_CODE_SPI_CONFIG_H_
#define DRIVER_CODE_SPI_CONFIG_H_

#include <spi.h>
#include "common_typedef.h"
#include "spi_protocol.h"

typedef spi_protocol_mode_t spi_mode_enum;
typedef enum
{
    SPI_BAUD_DIV2,
    SPI_BAUD_DIV4,
    SPI_BAUD_DIV8,
    SPI_BAUD_DIV16,
    SPI_BAUD_DIV32,
    SPI_BAUD_DIV64,
    SPI_BAUD_DIV128,
    SPI_BAUD_DIV256
} spi_baud_div_enum;

void spi_read_8bit_array (spi_driver_t *spi_index, uint8 *buffer, uint32 len);
void spi_write_8bit_array (spi_driver_t *spi_index, uint8 *buffer, uint32 len);
void spi_transfer_8bit_array (spi_driver_t *spi_index, uint8 *tx_buffer, uint8 *rx_buffer, uint32 len);

void spi_read_16bit_array (spi_driver_t *spi_index, uint16 *buffer, uint32 len);
void spi_write_16bit_array (spi_driver_t *spi_index, uint16 *buffer, uint32 len);
void spi_transfer_16bit_array (spi_driver_t *spi_index, uint16 *tx_buffer, uint16 *rx_buffer, uint32 len);

void spi_config_init (spi_driver_t *spi_index, spi_mode_enum mode, spi_baud_div_enum baud_div);

#endif /* DRIVER_CODE_SPI_CONFIG_H_ */
