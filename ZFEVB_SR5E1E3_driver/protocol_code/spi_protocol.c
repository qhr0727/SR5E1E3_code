#include "spi_port.h"

#include <stddef.h>

int spi_protocol_init (spi_port_t port, spi_protocol_mode_t mode, uint32_t max_hz)
{
    if(((unsigned)port >= SPI_PORT_COUNT) || ((unsigned)mode > SPI_MODE3) ||
       (0U == max_hz) || (NULL == spi_port_ops.init))
    {
        return -1;
    }
    return spi_port_ops.init(port, mode, max_hz);
}

int spi_protocol_transfer (spi_port_t port, const uint8_t *tx, uint8_t *rx,
                           uint32_t len, uint32_t timeout_ms)
{
    if(((unsigned)port >= SPI_PORT_COUNT) || ((NULL == tx) && (NULL == rx)) ||
       (0U == len) || (0U == timeout_ms) || (NULL == spi_port_ops.transfer))
    {
        return -1;
    }
    return spi_port_ops.transfer(port, tx, rx, len, timeout_ms);
}

int spi_protocol_transfer16 (spi_port_t port, const uint16_t *tx, uint16_t *rx,
                             uint32_t len, uint32_t timeout_ms)
{
    if(((unsigned)port >= SPI_PORT_COUNT) || ((NULL == tx) && (NULL == rx)) ||
       (0U == len) || (0U == timeout_ms) || (NULL == spi_port_ops.transfer16))
    {
        return -1;
    }
    return spi_port_ops.transfer16(port, tx, rx, len, timeout_ms);
}
