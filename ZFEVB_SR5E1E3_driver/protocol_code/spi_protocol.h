/*
 * spi_protocol.h
 *
 * SPI 总线协议层 (纯协议接口 不含任何器件实现)
 * 提供 SPI 初始化/全双工传输/读/写的统一接口 以 SPI 实例为操作对象
 * SPI 器件 (FRAM / MAC-PHY / 编码器等) 在本协议层之上做二次封装
 * 实现基于 SR5E1 SDK spi 驱动 阻塞式传输
 */

#ifndef PROTOCOL_CODE_SPI_PROTOCOL_H_
#define PROTOCOL_CODE_SPI_PROTOCOL_H_

#include <config.h>

#include <gpio.h>
#include <spi.h>
#include <spi_private.h>

#include "zf_common_typedef.h"

typedef enum
{
    SPI_MODE0,
    SPI_MODE1,
    SPI_MODE2,
    SPI_MODE3,
}spi_mode_enum;

typedef enum
{
    SPI_BAUD_DIV2,
    SPI_BAUD_DIV4,
    SPI_BAUD_DIV8,
    SPI_BAUD_DIV16,
    SPI_BAUD_DIV32,
    SPI_BAUD_DIV64,
    SPI_BAUD_DIV128,
    SPI_BAUD_DIV256,
}spi_baud_div_enum;

/*------------------------------------------------------------------*/
/* 协议 API 片选由器件层自行管理 (软件 CS 或硬件 NSS)                 */
/*------------------------------------------------------------------*/
void spi_protocol_init             (spi_driver_t *spi_index, spi_mode_enum mode, spi_baud_div_enum baud_div);

void spi_protocol_read_8bit_array  (spi_driver_t *spi_index, uint8 *buffer, uint32 len);
void spi_protocol_write_8bit_array (spi_driver_t *spi_index, uint8 *buffer, uint32 len);
void spi_protocol_transfer_8bit_array (spi_driver_t *spi_index, uint8 *tx_buffer, uint8 *rx_buffer, uint32 len);

void spi_protocol_read_16bit_array (spi_driver_t *spi_index, uint16 *buffer, uint32 len);
void spi_protocol_write_16bit_array (spi_driver_t *spi_index, uint16 *buffer, uint32 len);
void spi_protocol_transfer_16bit_array (spi_driver_t *spi_index, uint16 *tx_buffer, uint16 *rx_buffer, uint32 len);

#endif /* PROTOCOL_CODE_SPI_PROTOCOL_H_ */
