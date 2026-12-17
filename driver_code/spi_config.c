/* ZFEVB SR5E1E3 SPI 主机。外设使用逻辑端口，片选、时钟和轮询均在这里处理。 */
#include "spi_config.h"
#include "spi_port.h"
#include "hal_board.h"
#include "board_pins.h"

#include <clock.h>
#include <spi_private.h>

typedef struct
{
    spi_driver_t *driver;
    gpio_io_t sck, miso, mosi, cs;
    uint32_t af;
    uint32_t sck_input;
} spi_wiring_t;

static const spi_wiring_t wiring[SPI_PORT_COUNT] =
{
    [SPI_PORT_STORAGE] = {
        STORAGE_SPI, STORAGE_SCK_PIN, STORAGE_MISO_PIN, STORAGE_MOSI_PIN, STORAGE_CS_PIN,
        STORAGE_SPI_AF, GPIO_MODE_TRIGENR_IN_DISABLED
    },
    [SPI_PORT_NETWORK] = {
        NET_SPI, NET_SCK_PIN, NET_MISO_PIN, NET_MOSI_PIN, NET_CS_PIN,
        NET_SPI_AF, GPIO_MODE_TRIGENR_IN_ENABLED
    }
};

static bool port_ready[SPI_PORT_COUNT];

static void configure_pins (const spi_wiring_t *pins)
{
    const uint32_t base = GPIO_MODE_OTYPER_PUSHPULL | GPIO_MODE_OSPEEDR_VERYHIGH |
                          GPIO_MODE_PUPDR_FLOATING | GPIO_MODE_IHYSTR_CMOS |
                          GPIO_MODE_SAFESELR_DISABLED | GPIO_MODE_SAFEVALR_LOW;
    const uint32_t alternate = base | GPIO_MODE_MODER_ALTERNATE | pins->af;

    gpio_set_pin(pins->cs);
    gpio_set_pin_mode(pins->cs, base | GPIO_MODE_MODER_OUTPUT | GPIO_MODE_TRIGENR_IN_DISABLED);
    gpio_set_pin_mode(pins->sck, alternate | pins->sck_input);
    gpio_set_pin_mode(pins->miso, alternate | GPIO_MODE_TRIGENR_IN_ENABLED);
    gpio_set_pin_mode(pins->mosi, alternate | GPIO_MODE_TRIGENR_IN_DISABLED);
}

static void cs_delay (void)
{
    __NOP(); __NOP(); __NOP(); __NOP();
    __NOP(); __NOP(); __NOP(); __NOP();
}

/* 保持原有轮询方式，避免 SDK 的 spi_start 占用中断或 DMA。 */
static void configure_master (spi_driver_t *driver, spi_protocol_mode_t mode, uint32_t br)
{
    uint32_t cr1 = SPI_CR1_MSTR | (br << SPI_CR1_BR_Pos);

    if((mode == SPI_MODE2) || (mode == SPI_MODE3)) { cr1 |= SPI_CR1_CPOL; }
    if((mode == SPI_MODE1) || (mode == SPI_MODE3)) { cr1 |= SPI_CR1_CPHA; }

    spi_init(driver);
    spi_dev_clock_enable(driver);
    driver->spi->CR1 = 0U;
    driver->spi->CR2 = SPI_CR2_SSOE | SPI_CR2_FRXTH | (SPI_FRAMESIZE_8 << SPI_CR2_DS_Pos);
    driver->spi->CR1 = cr1 | SPI_CR1_SPE;
}

static int port_init (spi_port_t port, spi_protocol_mode_t mode, uint32_t max_hz)
{
    const spi_wiring_t *pins = &wiring[port];
    const uint32_t clock_hz = spi_dev_get_clock(pins->driver);
    uint32_t br;

    port_ready[port] = false;
    if(0U == clock_hz) { return -1; }

    /* 分频依次为 2,4,...,256。同时遵守器件上限和控制器上限。 */
    const uint32_t limit = (pins->driver == &DRV_SPI1 || pins->driver == &DRV_SPI4)
                         ? CLOCK_SPICLK_MS_SPI1_4_MAX : CLOCK_SPICLK_MS_SPI2_3_MAX;
    if(max_hz > limit) { max_hz = limit; }
    for(br = 0U; br <= SPI_BAUDRATE_DIV256; ++br)
    {
        if(clock_hz <= ((uint64_t)max_hz << (br + 1U)))
        {
            configure_pins(pins);
            configure_master(pins->driver, mode, br);
            port_ready[port] = true;
            return 0;
        }
    }
    return -1;
}

/* 仅在空闲状态切换字宽。16 位字必须等到接收 FIFO 中已有完整的两个字节。 */
static void set_frame_size (SPI_TypeDef *spi, bool wide)
{
    uint32_t cr2 = spi->CR2 & ~(SPI_CR2_DS | SPI_CR2_FRXTH);
    cr2 |= wide ? (SPI_FRAMESIZE_16 << SPI_CR2_DS_Pos) :
                  (SPI_FRAMESIZE_8 << SPI_CR2_DS_Pos) | SPI_CR2_FRXTH;
    if(cr2 != spi->CR2)
    {
        spi->CR1 &= ~SPI_CR1_SPE;
        spi->CR2 = cr2;
        spi->CR1 |= SPI_CR1_SPE;
    }
}

static int wait_status (SPI_TypeDef *spi, uint32_t mask, uint32_t expected,
                        uint32_t start, uint32_t timeout_ms)
{
    /* 启动时系统节拍可能还未运行，单次硬件等待另设轮询上限。 */
    uint32_t guard = 1000000U;
    for(;;)
    {
        uint32_t status = spi->SR;
        if(status & (SPI_SR_OVR | SPI_SR_MODF | SPI_SR_FRE)) { return -1; }
        if((status & mask) == expected) { return 0; }
        if(0U == --guard) { return -1; }
        /* 正常帧只轮询几个周期，长时间等待才需要反复查询系统节拍。 */
        if(((guard & 15U) == 0U) && ((uint32_t)hal_time_ms() - start >= timeout_ms)) { return -1; }
    }
}

static int exchange (spi_driver_t *driver, const void *tx, void *rx, uint32_t len,
                     uint32_t timeout_ms, bool wide, const spi_wiring_t *pins)
{
    SPI_TypeDef *spi = driver->spi;
    uint32_t start = (uint32_t)hal_time_ms();
    uint32_t cr1, cr2;
    uint32_t i;
    int result = -1;

    if((NULL == spi) || (0U == (spi->CR1 & SPI_CR1_SPE))) { return -1; }
    set_frame_size(spi, wide);
    cr1 = spi->CR1;
    cr2 = spi->CR2;
    if(NULL != pins)
    {
        gpio_clear_pin(pins->cs);
        cs_delay();
    }
    for(i = 0U; i < len; ++i)
    {
        /* 每 16 帧检查累计时间，单帧卡住时由 wait_status 独立监测。 */
        if((((i & 15U) == 0U) && ((uint32_t)hal_time_ms() - start >= timeout_ms)) ||
           wait_status(spi, SPI_SR_TXE, SPI_SR_TXE, start, timeout_ms)) { goto done; }
        if(wide)
        {
            spi->DR = tx ? ((const uint16_t *)tx)[i] : 0U;
        }
        else
        {
            *(volatile uint8_t *)&spi->DR = tx ? ((const uint8_t *)tx)[i] : 0U;
        }
        if(wait_status(spi, SPI_SR_RXNE, SPI_SR_RXNE, start, timeout_ms)) { goto done; }
        if(wide)
        {
            uint16_t data = (uint16_t)spi->DR;
            if(rx) { ((uint16_t *)rx)[i] = data; }
        }
        else
        {
            uint8_t data = *(volatile uint8_t *)&spi->DR;
            if(rx) { ((uint8_t *)rx)[i] = data; }
        }
    }
    result = wait_status(spi, SPI_SR_BSY, 0U, start, timeout_ms);
    if((uint32_t)hal_time_ms() - start >= timeout_ms) { result = -1; }

done:
    if(NULL != pins)
    {
        cs_delay();
        gpio_set_pin(pins->cs);
        cs_delay();
    }
    if(result != 0)
    {
        /* 中途超时可能残留一帧接收数据。清空控制器后再允许下一笔事务。 */
        if(driver == &DRV_SPI1)      { clock_reset_SPI1(); }
        else if(driver == &DRV_SPI2) { clock_reset_SPI2(); }
        else if(driver == &DRV_SPI3) { clock_reset_SPI3(); }
        else if(driver == &DRV_SPI4) { clock_reset_SPI4(); }
        spi->CR2 = cr2;
        spi->CR1 = cr1;
    }
    return result;
}

static int port_transfer (spi_port_t port, const uint8_t *tx, uint8_t *rx,
                          uint32_t len, uint32_t timeout_ms)
{
    if(!port_ready[port]) { return -1; }
    return exchange(wiring[port].driver, tx, rx, len, timeout_ms, false, &wiring[port]);
}

static int port_transfer16 (spi_port_t port, const uint16_t *tx, uint16_t *rx,
                            uint32_t len, uint32_t timeout_ms)
{
    if(!port_ready[port]) { return -1; }
    return exchange(wiring[port].driver, tx, rx, len, timeout_ms, true, &wiring[port]);
}

const spi_port_ops_t spi_port_ops =
{
    .init       = port_init,
    .transfer   = port_transfer,
    .transfer16 = port_transfer16
};

/* 旧接口仍由调用者自行控制 CS。 */
#define LEGACY_TIMEOUT_MS 1000U

void spi_config_init (spi_driver_t *spi_index, spi_mode_enum mode, spi_baud_div_enum baud_div)
{
    configure_master(spi_index, mode, (uint32_t)baud_div);
}

void spi_transfer_8bit_array (spi_driver_t *spi_index, uint8 *tx_buffer, uint8 *rx_buffer, uint32 len)
{
    (void)exchange(spi_index, tx_buffer, rx_buffer, len, LEGACY_TIMEOUT_MS, false, NULL);
}

void spi_read_8bit_array (spi_driver_t *spi_index, uint8 *buffer, uint32 len)
{
    spi_transfer_8bit_array(spi_index, NULL, buffer, len);
}

void spi_write_8bit_array (spi_driver_t *spi_index, uint8 *buffer, uint32 len)
{
    spi_transfer_8bit_array(spi_index, buffer, NULL, len);
}

void spi_transfer_16bit_array (spi_driver_t *spi_index, uint16 *tx_buffer, uint16 *rx_buffer, uint32 len)
{
    (void)exchange(spi_index, tx_buffer, rx_buffer, len, LEGACY_TIMEOUT_MS, true, NULL);
}

void spi_read_16bit_array (spi_driver_t *spi_index, uint16 *buffer, uint32 len)
{
    spi_transfer_16bit_array(spi_index, NULL, buffer, len);
}

void spi_write_16bit_array (spi_driver_t *spi_index, uint16 *buffer, uint32 len)
{
    spi_transfer_16bit_array(spi_index, buffer, NULL, len);
}
