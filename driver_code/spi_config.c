/* SR5E1E3 polling backend for the shared synchronous SPI HAL. */
#include "hal_board.h"
#include "board_pins.h"

#include <clock.h>
#include <spi_private.h>
#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

typedef struct
{
    spi_driver_t *driver;
    gpio_io_t sck, miso, mosi, cs;
    uint32_t af;
    uint32_t sck_input;
} spi_wiring_t;

typedef struct
{
    const spi_wiring_t *pins;
    StaticSemaphore_t mutex_storage;
    SemaphoreHandle_t mutex;
    bool mutex_taken;
    uint8_t data_width;
} spi_bus_context_t;

static const spi_wiring_t wiring[HAL_SPI_PLATFORM_COUNT] =
{
    [HAL_SPI_PLATFORM_STORAGE] = {
        STORAGE_SPI, STORAGE_SCK_PIN, STORAGE_MISO_PIN, STORAGE_MOSI_PIN, STORAGE_CS_PIN,
        STORAGE_SPI_AF, GPIO_MODE_TRIGENR_IN_DISABLED
    },
    [HAL_SPI_PLATFORM_NETWORK] = {
        NET_SPI, NET_SCK_PIN, NET_MISO_PIN, NET_MOSI_PIN, NET_CS_PIN,
        NET_SPI_AF, GPIO_MODE_TRIGENR_IN_ENABLED
    }
};

static hal_spi_bus_t buses[HAL_SPI_PLATFORM_COUNT];
static hal_spi_device_t devices[HAL_SPI_PLATFORM_COUNT];
static spi_bus_context_t contexts[HAL_SPI_PLATFORM_COUNT];
static bool platform_ready;

static void cs_delay(void)
{
    __NOP(); __NOP(); __NOP(); __NOP();
    __NOP(); __NOP(); __NOP(); __NOP();
}

static void configure_pins(const spi_wiring_t *pins, bool cs_active_high)
{
    const uint32_t base = GPIO_MODE_OTYPER_PUSHPULL | GPIO_MODE_OSPEEDR_VERYHIGH |
                          GPIO_MODE_PUPDR_FLOATING | GPIO_MODE_IHYSTR_CMOS |
                          GPIO_MODE_SAFESELR_DISABLED | GPIO_MODE_SAFEVALR_LOW;
    const uint32_t alternate = base | GPIO_MODE_MODER_ALTERNATE | pins->af;

    /* Set the inactive output value before enabling the GPIO driver. */
    if(cs_active_high) { gpio_clear_pin(pins->cs); }
    else { gpio_set_pin(pins->cs); }
    gpio_set_pin_mode(pins->cs, base | GPIO_MODE_MODER_OUTPUT | GPIO_MODE_TRIGENR_IN_DISABLED);
    gpio_set_pin_mode(pins->sck, alternate | pins->sck_input);
    gpio_set_pin_mode(pins->miso, alternate | GPIO_MODE_TRIGENR_IN_ENABLED);
    gpio_set_pin_mode(pins->mosi, alternate | GPIO_MODE_TRIGENR_IN_DISABLED);
}

static int bus_configure(hal_spi_bus_t *bus, const hal_spi_config_t *config,
                         uint32_t timeout_ms)
{
    spi_bus_context_t *context = bus->user_data;
    const spi_wiring_t *pins = context->pins;
    uint32_t clock_hz = spi_dev_get_clock(pins->driver);
    uint32_t max_hz = config->max_hz;
    uint32_t br, cr1, cr2;
    const uint32_t limit = (pins->driver == &DRV_SPI1 || pins->driver == &DRV_SPI4)
                         ? CLOCK_SPICLK_MS_SPI1_4_MAX : CLOCK_SPICLK_MS_SPI2_3_MAX;

    if(0U == timeout_ms) { return HAL_SPI_ERROR_TIMEOUT; }
    if(config->role != HAL_SPI_ROLE_MASTER ||
       (config->data_width != 8U && config->data_width != 16U))
    {
        return HAL_SPI_ERROR_NOT_SUPPORTED;
    }
    if((unsigned)config->mode > HAL_SPI_MODE_3 || max_hz == 0U)
    {
        return HAL_SPI_ERROR_INVALID;
    }
    if(clock_hz == 0U) { return HAL_SPI_ERROR_IO; }
    if(max_hz > limit) { max_hz = limit; }
    for(br = 0U; br <= SPI_BAUDRATE_DIV256; ++br)
    {
        if(clock_hz <= ((uint64_t)max_hz << (br + 1U))) { break; }
    }
    if(br > SPI_BAUDRATE_DIV256) { return HAL_SPI_ERROR_NOT_SUPPORTED; }

    /* Software NSS keeps peripheral NSS independent from each GPIO CS. */
    cr1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI | (br << SPI_CR1_BR_Pos);
    if(config->mode == HAL_SPI_MODE_2 || config->mode == HAL_SPI_MODE_3)
    {
        cr1 |= SPI_CR1_CPOL;
    }
    if(config->mode == HAL_SPI_MODE_1 || config->mode == HAL_SPI_MODE_3)
    {
        cr1 |= SPI_CR1_CPHA;
    }
    if(config->lsb_first) { cr1 |= SPI_CR1_LSBFIRST; }
    cr2 = config->data_width == 16U ? (SPI_FRAMESIZE_16 << SPI_CR2_DS_Pos) :
          (SPI_FRAMESIZE_8 << SPI_CR2_DS_Pos) | SPI_CR2_FRXTH;

    configure_pins(pins, config->cs_active_high);
    spi_init(pins->driver);
    spi_dev_clock_enable(pins->driver);
    pins->driver->spi->CR1 = 0U;
    pins->driver->spi->CR2 = cr2;
    pins->driver->spi->CR1 = cr1 | SPI_CR1_SPE;
    context->data_width = config->data_width;
    return HAL_SPI_OK;
}

static uint32_t bus_time_ms(hal_spi_bus_t *bus)
{
    (void)bus;
    return (uint32_t)hal_time_ms();
}

static int wait_status(SPI_TypeDef *spi, uint32_t mask, uint32_t expected,
                        uint32_t start, uint32_t timeout_ms)
{
    /* The scheduler tick can be stopped during boot. Bound a stalled poll too. */
    uint32_t guard = 1000000U;
    for(;;)
    {
        const uint32_t status = spi->SR;
        if(status & (SPI_SR_OVR | SPI_SR_MODF | SPI_SR_FRE))
        {
            return HAL_SPI_ERROR_IO;
        }
        if((status & mask) == expected) { return HAL_SPI_OK; }
        if(--guard == 0U) { return HAL_SPI_ERROR_TIMEOUT; }
        if((guard & 15U) == 0U && (uint32_t)((uint32_t)hal_time_ms() - start) >= timeout_ms)
        {
            return HAL_SPI_ERROR_TIMEOUT;
        }
    }
}

static void stop_and_reset(hal_spi_bus_t *bus)
{
    spi_bus_context_t *context = bus->user_data;
    spi_driver_t *driver = context->pins->driver;
    driver->spi->CR1 &= ~SPI_CR1_SPE;
    if(driver == &DRV_SPI1)      { clock_reset_SPI1(); }
    else if(driver == &DRV_SPI2) { clock_reset_SPI2(); }
    else if(driver == &DRV_SPI3) { clock_reset_SPI3(); }
    else if(driver == &DRV_SPI4) { clock_reset_SPI4(); }
    bus->current_config_valid = false;
}

static int bus_transfer(hal_spi_bus_t *bus, const void *tx, void *rx,
                        size_t length, uint32_t timeout_ms)
{
    spi_bus_context_t *context = bus->user_data;
    SPI_TypeDef *spi = context->pins->driver->spi;
    const bool wide = context->data_width == 16U;
    const size_t count = wide ? length / 2U : length;
    const uint32_t start = (uint32_t)hal_time_ms();
    size_t i;
    int result = HAL_SPI_OK;

    if(timeout_ms == 0U) { return HAL_SPI_ERROR_TIMEOUT; }
    if(spi == NULL || (spi->CR1 & SPI_CR1_SPE) == 0U) { return HAL_SPI_ERROR_STATE; }
    if(wide && (((length & 1U) != 0U) ||
                (tx != NULL && ((uintptr_t)tx & 1U) != 0U) ||
                (rx != NULL && ((uintptr_t)rx & 1U) != 0U)))
    {
        return HAL_SPI_ERROR_INVALID;
    }
    for(i = 0U; i < count; ++i)
    {
        if((i & 15U) == 0U && (uint32_t)((uint32_t)hal_time_ms() - start) >= timeout_ms)
        {
            result = HAL_SPI_ERROR_TIMEOUT;
            goto done;
        }
        result = wait_status(spi, SPI_SR_TXE, SPI_SR_TXE, start, timeout_ms);
        if(result != HAL_SPI_OK) { goto done; }
        if(wide)
        {
            spi->DR = tx != NULL ? ((const uint16_t *)tx)[i] : 0U;
        }
        else
        {
            *(volatile uint8_t *)&spi->DR = tx != NULL ? ((const uint8_t *)tx)[i] : 0U;
        }
        result = wait_status(spi, SPI_SR_RXNE, SPI_SR_RXNE, start, timeout_ms);
        if(result != HAL_SPI_OK) { goto done; }
        if(wide)
        {
            uint16_t data = (uint16_t)spi->DR;
            if(rx != NULL) { ((uint16_t *)rx)[i] = data; }
        }
        else
        {
            uint8_t data = *(volatile uint8_t *)&spi->DR;
            if(rx != NULL) { ((uint8_t *)rx)[i] = data; }
        }
    }
    result = wait_status(spi, SPI_SR_BSY, 0U, start, timeout_ms);
    if((uint32_t)((uint32_t)hal_time_ms() - start) >= timeout_ms)
    {
        result = HAL_SPI_ERROR_TIMEOUT;
    }

done:
    /* Stop hardware while CS is still owned. The HAL releases CS after return. */
    if(result != HAL_SPI_OK) { stop_and_reset(bus); }
    return result;
}

static int device_set_cs(hal_spi_device_t *device, bool asserted)
{
    const gpio_io_t *cs = device->cs_user_data;
    const bool high = asserted == device->config.cs_active_high;
    if(!asserted) { cs_delay(); }
    if(high) { gpio_set_pin(*cs); }
    else { gpio_clear_pin(*cs); }
    cs_delay();
    return HAL_SPI_OK;
}

static int bus_lock(hal_spi_bus_t *bus, uint32_t timeout_ms)
{
    spi_bus_context_t *context = bus->user_data;
    TickType_t ticks;
    BaseType_t scheduler;
    uint64_t converted;

    if(__get_IPSR() != 0U) { return HAL_SPI_ERROR_STATE; }
    scheduler = xTaskGetSchedulerState();
    /* Board init and optional FRAM probing run before there are concurrent tasks. */
    if(scheduler == taskSCHEDULER_NOT_STARTED) { return HAL_SPI_OK; }
    if(scheduler != taskSCHEDULER_RUNNING) { return HAL_SPI_ERROR_STATE; }
    converted = ((uint64_t)timeout_ms * configTICK_RATE_HZ + 999U) / 1000U;
    if(converted >= portMAX_DELAY) { converted = portMAX_DELAY - 1U; }
    ticks = (TickType_t)converted;
    if(xSemaphoreTake(context->mutex, ticks) != pdTRUE)
    {
        return HAL_SPI_ERROR_TIMEOUT;
    }
    context->mutex_taken = true;
    return HAL_SPI_OK;
}

static void bus_unlock(hal_spi_bus_t *bus)
{
    spi_bus_context_t *context = bus->user_data;
    if(context->mutex_taken)
    {
        context->mutex_taken = false;
        (void)xSemaphoreGive(context->mutex);
    }
}

static const hal_spi_ops_t spi_ops =
{
    .configure = bus_configure,
    .transfer = bus_transfer,
    .set_cs = device_set_cs,
    .lock = bus_lock,
    .unlock = bus_unlock,
    .get_time_ms = bus_time_ms
};

int hal_spi_platform_init(void)
{
    static const char *const bus_names[HAL_SPI_PLATFORM_COUNT] = {"spi1", "spi4"};
    static const char *const device_names[HAL_SPI_PLATFORM_COUNT] = {"storage", "network"};
    unsigned i;
    int result;

    if(platform_ready) { return HAL_SPI_OK; }
    /* Called once from board startup, before tasks can publish these objects. */
    if(__get_IPSR() != 0U || xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
    {
        return HAL_SPI_ERROR_STATE;
    }
    for(i = 0U; i < HAL_SPI_PLATFORM_COUNT; ++i)
    {
        contexts[i].pins = &wiring[i];
        if(contexts[i].mutex == NULL)
        {
            contexts[i].mutex = xSemaphoreCreateMutexStatic(&contexts[i].mutex_storage);
        }
        if(contexts[i].mutex == NULL) { return HAL_SPI_ERROR_IO; }
        if(!buses[i].registered)
        {
            result = hal_spi_bus_register(&buses[i], bus_names[i], &spi_ops, &contexts[i]);
            if(result != HAL_SPI_OK) { return result; }
        }
        if(!devices[i].attached)
        {
            result = hal_spi_device_attach(&devices[i], device_names[i], &buses[i],
                                            (void *)&wiring[i].cs);
            if(result != HAL_SPI_OK) { return result; }
        }
    }
    platform_ready = true;
    return HAL_SPI_OK;
}

hal_spi_device_t *hal_spi_platform_device(hal_spi_platform_endpoint_t endpoint)
{
    if(!platform_ready || (unsigned)endpoint >= HAL_SPI_PLATFORM_COUNT) { return NULL; }
    return &devices[endpoint];
}
