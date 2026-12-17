/* SPI 同步事务。端口表示板上连接位置，控制器、引脚和时钟由平台映射。 */
#ifndef PROTOCOL_CODE_SPI_PROTOCOL_H_
#define PROTOCOL_CODE_SPI_PROTOCOL_H_

#include <stdint.h>

typedef enum
{
    SPI_PORT_STORAGE,
    SPI_PORT_NETWORK,
    SPI_PORT_COUNT
} spi_port_t;

typedef enum
{
    SPI_MODE0,
    SPI_MODE1,
    SPI_MODE2,
    SPI_MODE3
} spi_protocol_mode_t;

/* MSB 先行，选取不高于 max_hz 的可用频率。所有接口成功返回 0，失败返回 -1。 */
int spi_protocol_init (spi_port_t port, spi_protocol_mode_t mode, uint32_t max_hz);

/* 每次调用对应一次完整片选。len 为字节数或 16 位字数，timeout_ms 为整次事务超时。
 * tx 为空时发送零，rx 为空时丢弃接收数据。调用方须串行访问同一总线。 */
int spi_protocol_transfer (spi_port_t port, const uint8_t *tx, uint8_t *rx,
                           uint32_t len, uint32_t timeout_ms);
int spi_protocol_transfer16 (spi_port_t port, const uint16_t *tx, uint16_t *rx,
                             uint32_t len, uint32_t timeout_ms);

#endif /* PROTOCOL_CODE_SPI_PROTOCOL_H_ */
