/*
 * spi_config.c
 *
 * 旧 SPI 接口兼容层 转调 protocol_code/spi_protocol (SPI 协议层)
 * 新代码请直接使用 spi_protocol_* 接口
 */

#include "spi_config.h"

void spi_read_8bit_array (spi_driver_t *spi_index, uint8 *buffer, uint32 len)
{
    spi_protocol_read_8bit_array(spi_index, buffer, len);
}

void spi_write_8bit_array (spi_driver_t *spi_index, uint8 *buffer, uint32 len)
{
    spi_protocol_write_8bit_array(spi_index, buffer, len);
}

void spi_transfer_8bit_array (spi_driver_t *spi_index, uint8 *tx_buffer, uint8 *rx_buffer, uint32 len)
{
    spi_protocol_transfer_8bit_array(spi_index, tx_buffer, rx_buffer, len);
}

void spi_read_16bit_array (spi_driver_t *spi_index, uint16 *buffer, uint32 len)
{
    spi_protocol_read_16bit_array(spi_index, buffer, len);
}

void spi_write_16bit_array (spi_driver_t *spi_index, uint16 *buffer, uint32 len)
{
    spi_protocol_write_16bit_array(spi_index, buffer, len);
}

void spi_transfer_16bit_array (spi_driver_t *spi_index, uint16 *tx_buffer, uint16 *rx_buffer, uint32 len)
{
    spi_protocol_transfer_16bit_array(spi_index, tx_buffer, rx_buffer, len);
}

void spi_config_init (spi_driver_t *spi_index, spi_mode_enum mode, spi_baud_div_enum baud_div)
{
    spi_protocol_init(spi_index, mode, baud_div);
}
