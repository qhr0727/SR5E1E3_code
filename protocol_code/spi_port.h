/* 平台实现此操作表，协议代码仅依赖接口约定。 */
#ifndef PROTOCOL_CODE_SPI_PORT_H_
#define PROTOCOL_CODE_SPI_PORT_H_

#include "spi_protocol.h"

typedef struct
{
    int (*init)       (spi_port_t port, spi_protocol_mode_t mode, uint32_t max_hz);
    int (*transfer)   (spi_port_t port, const uint8_t *tx, uint8_t *rx,
                       uint32_t len, uint32_t timeout_ms);
    int (*transfer16) (spi_port_t port, const uint16_t *tx, uint16_t *rx,
                       uint32_t len, uint32_t timeout_ms);
} spi_port_ops_t;

extern const spi_port_ops_t spi_port_ops;

#endif /* PROTOCOL_CODE_SPI_PORT_H_ */
