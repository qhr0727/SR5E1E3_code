/**
 * @file    bsp_spi_port.c
 * @brief   SR5E1E3 BSP SPI 端口实现
 * @details 时钟、复位和寄存器指针取自 StellarESDK；传输路径直接轮询
 *          SPI 状态寄存器和 SDK DMA Stream 原语，以便提供超时、部分传输计数
 *          和错误清理。职责边界与消息语义参考
 *          RT-Thread SPI core 与 ACM32 BSP，具体实现沿用本板旧
 *          driver_code/spi_config.c 验证过的寄存器序列。
 *          参考代码溯源见主仓 docs/spi-hal-implementation-reference.md。
 */
#include "bsp_spi_port.h"
#include "bsp_board_devices.h"
#include "bsp_board_pinmux.h"

#include <clock.h>
#include <dma.h>
#include <spi.h>
#include <spi_private.h>
#include <FreeRTOS.h>
#include <semphr.h>
#include <task.h>

#include "bsp_spi_dma_config.h"

#include <string.h>

#define BSP_SPI_DMA_IRQ_PRIORITY       configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY
#define BSP_SPI_DMA_MAX_BYTES          544U
#define BSP_SPI_DMA_ALIGNMENT          32U
#define BSP_SPI_DMA_WAIT_FOREVER       UINT32_MAX

enum
{
    BSP_SPI_DMA_EVENT_RX_DONE = 1U << 0,
    BSP_SPI_DMA_EVENT_TX_DONE = 1U << 1,
    BSP_SPI_DMA_EVENT_ERROR   = 1U << 2
};

/* 逻辑设备到控制器和设备级片选的映射。SPI 信号引脚由 pinmux 资源表
 * 按 spi_index 提供，避免网络或存储应用名携带外设信号定义。 */
typedef struct
{
    uint32_t spi_index; /* physical SPI1-4 index, independent of HAL lock ID */
    uint32_t controller;
    spi_driver_t *driver;
    gpio_io_t cs;
} bsp_spi_wiring_t;

typedef struct
{
    bool enabled;
    uint32_t rx_stream_id;
    uint32_t tx_stream_id;
    uint32_t rx_request;
    uint32_t tx_request;
} bsp_spi_dma_wiring_t;

typedef struct
{
    bool initialized;  /* GPIO 和时钟仍归本设备，可释放片选并关闭时钟 */
    bool configured;   /* SPI 寄存器有效，复位后须重新配置 */
    uint8_t data_width;
    bool cs_active_high;
    uint32_t actual_hz;
    StaticSemaphore_t dma_sem_storage;
    SemaphoreHandle_t dma_sem;
    const dma_descriptor_t *dma_rx;
    const dma_descriptor_t *dma_tx;
    volatile uint32_t dma_events;
    bool dma_armed;
    bool dma_faulted;
} bsp_spi_context_t;

static const bsp_spi_wiring_t wiring[BSP_SPI_PORT_DEVICE_COUNT] =
{
    /* 设备 0：存储端点，控制器由 BSP_STORAGE_SPI_INSTANCE 选择。 */
    {
        BSP_STORAGE_SPI_INSTANCE, 0U, BSP_STORAGE_SPI, BSP_STORAGE_CS_PIN
    },
    /* 设备 1：网络端点，控制器由 BSP_NETWORK_SPI_INSTANCE 选择。 */
    {
        BSP_NETWORK_SPI_INSTANCE, 1U, BSP_NETWORK_SPI, BSP_NETWORK_CS_PIN
    }
};

/* Hardware resources are board configuration. Transport code below does not
 * infer DMA capability from the logical device number. */
static const bsp_spi_dma_wiring_t dma_wiring[BSP_SPI_DMA_CONTROLLER_COUNT] =
{
    {
        (BSP_SPI1_DMA_ENABLE != 0U),
        BSP_SPI1_DMA_RX_STREAM_ID, BSP_SPI1_DMA_TX_STREAM_ID,
        BSP_SPI1_DMA_RX_REQUEST, BSP_SPI1_DMA_TX_REQUEST
    },
    {
        (BSP_SPI2_DMA_ENABLE != 0U),
        BSP_SPI2_DMA_RX_STREAM_ID, BSP_SPI2_DMA_TX_STREAM_ID,
        BSP_SPI2_DMA_RX_REQUEST, BSP_SPI2_DMA_TX_REQUEST
    },
    {
        (BSP_SPI3_DMA_ENABLE != 0U),
        BSP_SPI3_DMA_RX_STREAM_ID, BSP_SPI3_DMA_TX_STREAM_ID,
        BSP_SPI3_DMA_RX_REQUEST, BSP_SPI3_DMA_TX_REQUEST
    },
    {
        (BSP_SPI4_DMA_ENABLE != 0U),
        BSP_SPI4_DMA_RX_STREAM_ID, BSP_SPI4_DMA_TX_STREAM_ID,
        BSP_SPI4_DMA_RX_REQUEST, BSP_SPI4_DMA_TX_REQUEST
    }
};

static bsp_spi_context_t contexts[BSP_SPI_PORT_DEVICE_COUNT];

/* 链接器把普通 .bss 放在 SRAM1，DMA 可达。每个控制器各有一对独立的
 * 32-byte 对齐中转区，避免缓存操作影响相邻对象。 */
static uint8_t spi_dma_tx[BSP_SPI_PORT_DEVICE_COUNT][BSP_SPI_DMA_MAX_BYTES]
    __attribute__((aligned(BSP_SPI_DMA_ALIGNMENT)));
static uint8_t spi_dma_rx[BSP_SPI_PORT_DEVICE_COUNT][BSP_SPI_DMA_MAX_BYTES]
    __attribute__((aligned(BSP_SPI_DMA_ALIGNMENT)));

static void bsp_spi_dma_rx_callback(void *arg, uint32_t status);
static void bsp_spi_dma_tx_callback(void *arg, uint32_t status);

/* 片选建立/保持时间，沿用旧驱动的 NOP 延时。 */
static void bsp_spi_cs_delay(void)
{
    __NOP(); __NOP(); __NOP(); __NOP();
    __NOP(); __NOP(); __NOP(); __NOP();
}

/* 引脚复用配置。先写片选无效电平再切换 GPIO 模式，避免毛刺选中器件。 */
static void bsp_spi_configure_pins(const bsp_board_spi_pin_group_t *signals,
                                   gpio_io_t cs, bool cs_active_high)
{
    const uint32_t base = GPIO_MODE_OTYPER_PUSHPULL | GPIO_MODE_OSPEEDR_VERYHIGH |
                          GPIO_MODE_PUPDR_FLOATING | GPIO_MODE_IHYSTR_CMOS |
                          GPIO_MODE_SAFESELR_DISABLED | GPIO_MODE_SAFEVALR_LOW;
    const uint32_t alternate = base | GPIO_MODE_MODER_ALTERNATE | signals->af;

    if (cs_active_high) { gpio_clear_pin(cs); }
    else { gpio_set_pin(cs); }
    gpio_set_pin_mode(cs, base | GPIO_MODE_MODER_OUTPUT | GPIO_MODE_TRIGENR_IN_DISABLED);
    gpio_set_pin_mode(signals->sck, alternate | signals->sck_input);
    gpio_set_pin_mode(signals->miso, alternate | GPIO_MODE_TRIGENR_IN_ENABLED);
    gpio_set_pin_mode(signals->mosi, alternate | GPIO_MODE_TRIGENR_IN_DISABLED);
}

/* SPI 控制器使用独立的控制器锁。仅保护 RCC 读改写，保存并恢复原中断
 * 屏蔽状态，调度器启动前也可调用。 */
static void bsp_spi_set_clock(spi_driver_t *driver, bool enable)
{
    const uint32_t primask = __get_PRIMASK();

    __disable_irq();
    if (enable) { spi_dev_clock_enable(driver); }
    else { spi_dev_clock_disable(driver); }
    __set_PRIMASK(primask);
}

/* 停止并复位控制器。出错路径在片选仍有效时调用，防止释放片选后继续出时钟。 */
static void bsp_spi_stop_and_reset(uint32_t device)
{
    spi_driver_t *driver = wiring[device].driver;
    uint32_t primask;

    driver->spi->CR1 &= ~SPI_CR1_SPE;
    primask = __get_PRIMASK();
    __disable_irq();
    if (driver == &DRV_SPI1)      { clock_reset_SPI1(); }
    else if (driver == &DRV_SPI2) { clock_reset_SPI2(); }
    else if (driver == &DRV_SPI3) { clock_reset_SPI3(); }
    else if (driver == &DRV_SPI4) { clock_reset_SPI4(); }
    __set_PRIMASK(primask);
    contexts[device].configured = false;
}

/* 只维护 BSP 私有的整缓存行中转缓冲，不对应用缓冲执行失效操作。 */
static void bsp_spi_cache_clean(const void *buffer, size_t length)
{
#if (__DCACHE_PRESENT == 1U)
    uintptr_t address = (uintptr_t)buffer & ~((uintptr_t)BSP_SPI_DMA_ALIGNMENT - 1U);
    const uintptr_t end = ((uintptr_t)buffer + length + BSP_SPI_DMA_ALIGNMENT - 1U) &
                          ~((uintptr_t)BSP_SPI_DMA_ALIGNMENT - 1U);

    for (; address < end; address += BSP_SPI_DMA_ALIGNMENT)
    {
        SCB->DCCMVAC = (uint32_t)address;
    }
    __DSB();
    __ISB();
#else
    (void)buffer;
    (void)length;
#endif
}

static void bsp_spi_cache_clean_invalidate(void *buffer, size_t length)
{
#if (__DCACHE_PRESENT == 1U)
    uintptr_t address = (uintptr_t)buffer & ~((uintptr_t)BSP_SPI_DMA_ALIGNMENT - 1U);
    const uintptr_t end = ((uintptr_t)buffer + length + BSP_SPI_DMA_ALIGNMENT - 1U) &
                          ~((uintptr_t)BSP_SPI_DMA_ALIGNMENT - 1U);

    for (; address < end; address += BSP_SPI_DMA_ALIGNMENT)
    {
        SCB->DCCIMVAC = (uint32_t)address;
    }
    __DSB();
    __ISB();
#else
    (void)buffer;
    (void)length;
#endif
}

static void bsp_spi_cache_invalidate(void *buffer, size_t length)
{
#if (__DCACHE_PRESENT == 1U)
    uintptr_t address = (uintptr_t)buffer & ~((uintptr_t)BSP_SPI_DMA_ALIGNMENT - 1U);
    const uintptr_t end = ((uintptr_t)buffer + length + BSP_SPI_DMA_ALIGNMENT - 1U) &
                          ~((uintptr_t)BSP_SPI_DMA_ALIGNMENT - 1U);

    for (; address < end; address += BSP_SPI_DMA_ALIGNMENT)
    {
        SCB->DCIMVAC = (uint32_t)address;
    }
    __DSB();
    __ISB();
#else
    (void)buffer;
    (void)length;
#endif
}

static void bsp_spi_dma_rx_callback(void *arg, uint32_t status)
{
    bsp_spi_context_t *context = (bsp_spi_context_t *)arg;
    BaseType_t higher_priority_task_woken = pdFALSE;

    if ((status & DMA_STS_TCIF) != 0U) { context->dma_events |= BSP_SPI_DMA_EVENT_RX_DONE; }
    if ((status & (DMA_STS_FEIF | DMA_STS_DMEIF | DMA_STS_TEIF)) != 0U)
    {
        context->dma_events |= BSP_SPI_DMA_EVENT_ERROR;
    }
    if (context->dma_sem != NULL)
    {
        (void)xSemaphoreGiveFromISR(context->dma_sem, &higher_priority_task_woken);
        portYIELD_FROM_ISR(higher_priority_task_woken);
    }
}

static void bsp_spi_dma_tx_callback(void *arg, uint32_t status)
{
    bsp_spi_context_t *context = (bsp_spi_context_t *)arg;
    BaseType_t higher_priority_task_woken = pdFALSE;

    if ((status & DMA_STS_TCIF) != 0U) { context->dma_events |= BSP_SPI_DMA_EVENT_TX_DONE; }
    if ((status & (DMA_STS_FEIF | DMA_STS_DMEIF | DMA_STS_TEIF)) != 0U)
    {
        context->dma_events |= BSP_SPI_DMA_EVENT_ERROR;
    }
    if (context->dma_sem != NULL)
    {
        (void)xSemaphoreGiveFromISR(context->dma_sem, &higher_priority_task_woken);
        portYIELD_FROM_ISR(higher_priority_task_woken);
    }
}

static bool bsp_spi_dma_mapping_is_valid(uint32_t device)
{
    uint32_t controller, first, second;

    if (device >= BSP_SPI_PORT_DEVICE_COUNT) { return false; }
    controller = wiring[device].spi_index;
    if (controller >= BSP_SPI_DMA_CONTROLLER_COUNT) { return false; }
    if (!dma_wiring[controller].enabled) { return false; }

    for (first = 0U; first < BSP_SPI_DMA_CONTROLLER_COUNT; ++first)
    {
        const bsp_spi_dma_wiring_t *mapping = &dma_wiring[first];
        if (mapping->enabled &&
            ((mapping->rx_stream_id >= DMA_NUM_STREAMS) ||
             (mapping->tx_stream_id >= DMA_NUM_STREAMS) ||
             (mapping->rx_stream_id == mapping->tx_stream_id) ||
             (mapping->rx_request > 127U) || (mapping->tx_request > 127U)))
        {
            return false;
        }
    }

    for (first = 0U; first < BSP_SPI_DMA_CONTROLLER_COUNT; ++first)
    {
        const bsp_spi_dma_wiring_t *left = &dma_wiring[first];
        if (!left->enabled) { continue; }
        for (second = first + 1U; second < BSP_SPI_DMA_CONTROLLER_COUNT; ++second)
        {
            const bsp_spi_dma_wiring_t *right = &dma_wiring[second];
            if (right->enabled &&
                ((left->rx_stream_id == right->rx_stream_id) ||
                 (left->rx_stream_id == right->tx_stream_id) ||
                 (left->tx_stream_id == right->rx_stream_id) ||
                 (left->tx_stream_id == right->tx_stream_id)))
            {
                return false;
            }
        }
    }
    return true;
}

/* SDK 的全局分配器没有跨调用锁。成对申请时回滚第一条失败分配。 */
static bsp_spi_port_result_t bsp_spi_reserve_dma(uint32_t device)
{
    bsp_spi_context_t *context = &contexts[device];
    const bsp_spi_dma_wiring_t *mapping = &dma_wiring[wiring[device].spi_index];

    if (context->dma_faulted) { return BSP_SPI_PORT_ERROR_STATE; }
    if ((context->dma_rx != NULL) && (context->dma_tx != NULL)) { return BSP_SPI_PORT_OK; }
    if (context->dma_sem == NULL) { return BSP_SPI_PORT_ERROR_STATE; }
    if (!bsp_spi_dma_mapping_is_valid(device)) { return BSP_SPI_PORT_ERROR_INVALID; }

    taskENTER_CRITICAL();
    context->dma_rx = dma_stream_take(mapping->rx_stream_id,
                                      BSP_SPI_DMA_IRQ_PRIORITY,
                                      bsp_spi_dma_rx_callback, context);
    if (context->dma_rx != NULL)
    {
        context->dma_tx = dma_stream_take(mapping->tx_stream_id,
                                          BSP_SPI_DMA_IRQ_PRIORITY,
                                          bsp_spi_dma_tx_callback, context);
        if (context->dma_tx == NULL)
        {
            dma_stream_free(context->dma_rx);
            context->dma_rx = NULL;
        }
    }
    taskEXIT_CRITICAL();

    return ((context->dma_rx != NULL) && (context->dma_tx != NULL))
         ? BSP_SPI_PORT_OK : BSP_SPI_PORT_ERROR_BUSY;
}

static bool bsp_spi_dma_error(uint32_t status)
{
    return ((status & (SPI_SR_OVR | SPI_SR_MODF | SPI_SR_FRE)) != 0U);
}

static bsp_spi_port_result_t bsp_spi_dma_stop(uint32_t device)
{
    bsp_spi_context_t *context = &contexts[device];
    SPI_TypeDef *spi = wiring[device].driver->spi;
    uint32_t polls = 0U;

    spi->CR2 &= ~(SPI_CR2_TXDMAEN | SPI_CR2_RXDMAEN);
    if (context->dma_rx != NULL) { dma_stream_disable(context->dma_rx); }
    if (context->dma_tx != NULL) { dma_stream_disable(context->dma_tx); }
    while (((context->dma_rx != NULL) && dma_stream_is_enabled(context->dma_rx)) ||
           ((context->dma_tx != NULL) && dma_stream_is_enabled(context->dma_tx)))
    {
        if (++polls >= 1000000U)
        {
            context->dma_faulted = true;
            return BSP_SPI_PORT_ERROR_IO;
        }
    }
    if (context->dma_rx != NULL) { dma_stream_clear_interrupts(context->dma_rx); }
    if (context->dma_tx != NULL) { dma_stream_clear_interrupts(context->dma_tx); }
    return BSP_SPI_PORT_OK;
}

/* 轮询等待状态位，同时检查硬件错误标志。
 * 调度器启动前系统节拍不走，用迭代保护计数兜底，避免启动阶段死等。 */
static bsp_spi_port_result_t bsp_spi_wait_status(SPI_TypeDef *spi, uint32_t mask,
                                                 uint32_t expected, uint32_t start,
                                                 uint32_t timeout_ms)
{
    uint32_t polls = 0U;

    for (;;)
    {
        const uint32_t status = spi->SR;

        if ((status & (SPI_SR_OVR | SPI_SR_MODF | SPI_SR_FRE)) != 0U)
        {
            return BSP_SPI_PORT_ERROR_IO;
        }
        if ((status & mask) == expected) { return BSP_SPI_PORT_OK; }
        /* 只在长时间无进展时查询调度器，运行中按调用者的时间预算等待。 */
        if (++polls == 1000000U)
        {
            if (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING)
            {
                return BSP_SPI_PORT_ERROR_TIMEOUT;
            }
            polls = 0U;
        }
        if (((polls & 15U) == 0U) && (timeout_ms != UINT32_MAX) &&
            ((uint32_t)(bsp_spi_port_time_ms() - start) >= timeout_ms))
        {
            return BSP_SPI_PORT_ERROR_TIMEOUT;
        }
    }
}

bsp_spi_port_result_t bsp_spi_port_device_info(uint32_t device,
                                               bsp_spi_port_device_info_t *info)
{
    if ((device >= BSP_SPI_PORT_DEVICE_COUNT) || (info == NULL))
    {
        return BSP_SPI_PORT_ERROR_INVALID;
    }
    info->controller = wiring[device].controller;
    return BSP_SPI_PORT_OK;
}

bsp_spi_port_result_t bsp_spi_port_configure(uint32_t device,
                                             const bsp_spi_port_config_t *config)
{
    const bsp_spi_wiring_t *pins;
    spi_driver_t *driver;
    uint32_t clock_hz, max_hz, limit, br, cr1, cr2;

    if ((device >= BSP_SPI_PORT_DEVICE_COUNT) || (config == NULL))
    {
        return BSP_SPI_PORT_ERROR_INVALID;
    }
    if (!config->master ||
        ((config->data_width != 8U) && (config->data_width != 16U)))
    {
        return BSP_SPI_PORT_ERROR_NOT_SUPPORTED;
    }
    if ((config->mode > 3U) || (config->max_hz == 0U))
    {
        return BSP_SPI_PORT_ERROR_INVALID;
    }

    pins = &wiring[device];
    driver = pins->driver;
    if (!bsp_board_spi_instance_enabled(pins->spi_index))
    {
        return BSP_SPI_PORT_ERROR_NOT_SUPPORTED;
    }
    if (dma_wiring[pins->spi_index].enabled && (contexts[device].dma_sem == NULL))
    {
        contexts[device].dma_sem = xSemaphoreCreateBinaryStatic(
            &contexts[device].dma_sem_storage);
        if (contexts[device].dma_sem == NULL) { return BSP_SPI_PORT_ERROR_IO; }
    }
    clock_hz = spi_dev_get_clock(driver);
    if (clock_hz == 0U) { return BSP_SPI_PORT_ERROR_IO; }

    /* 主机模式 SCK 上限：SPI1/SPI4 与 SPI2/SPI3 不同，见 clock.h。 */
    limit = ((driver == &DRV_SPI1) || (driver == &DRV_SPI4))
          ? CLOCK_SPICLK_MS_SPI1_4_MAX : CLOCK_SPICLK_MS_SPI2_3_MAX;
    max_hz = (config->max_hz > limit) ? limit : config->max_hz;

    /* 在二次幂分频中选择满足上限的最快一档：fPCLK / 2^(br+1) <= max_hz。 */
    for (br = 0U; br <= (uint32_t)SPI_BAUDRATE_DIV256; ++br)
    {
        if ((uint64_t)clock_hz <= ((uint64_t)max_hz << (br + 1U))) { break; }
    }
    if (br > (uint32_t)SPI_BAUDRATE_DIV256) { return BSP_SPI_PORT_ERROR_NOT_SUPPORTED; }

    /* 软件 NSS，外设 NSS 与每个 GPIO 片选解耦。 */
    cr1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI | (br << SPI_CR1_BR_Pos);
    if ((config->mode == 2U) || (config->mode == 3U)) { cr1 |= SPI_CR1_CPOL; }
    if ((config->mode == 1U) || (config->mode == 3U)) { cr1 |= SPI_CR1_CPHA; }
    if (config->lsb_first) { cr1 |= SPI_CR1_LSBFIRST; }

    cr2 = (config->data_width == 16U)
        ? ((uint32_t)SPI_FRAMESIZE_16 << SPI_CR2_DS_Pos)
        : (((uint32_t)SPI_FRAMESIZE_8 << SPI_CR2_DS_Pos) | SPI_CR2_FRXTH);

    bsp_spi_configure_pins(&bsp_board_spi_pin_groups[pins->spi_index],
                           pins->cs, config->cs_active_high);
    /* spi_init 只建立寄存器指针并复位 SDK 参数；时钟与寄存器由本函数编程。 */
    spi_init(driver);
    bsp_spi_set_clock(driver, true);
    driver->spi->CR1 = 0U;             /* 先停 SPE，允许修改 DS 等位段 */
    driver->spi->CR2 = cr2;
    driver->spi->CR1 = cr1 | SPI_CR1_SPE;

    contexts[device].data_width = config->data_width;
    contexts[device].cs_active_high = config->cs_active_high;
    contexts[device].actual_hz = clock_hz >> (br + 1U);
    contexts[device].initialized = true;
    contexts[device].configured = true;
    return BSP_SPI_PORT_OK;
}

bsp_spi_port_result_t bsp_spi_port_get_capabilities(
    uint32_t device, bsp_spi_port_capabilities_t *capabilities)
{
    if ((device >= BSP_SPI_PORT_DEVICE_COUNT) || (capabilities == NULL))
    {
        return BSP_SPI_PORT_ERROR_INVALID;
    }
    if (!contexts[device].configured) { return BSP_SPI_PORT_ERROR_STATE; }

    capabilities->actual_hz = contexts[device].actual_hz;
    capabilities->dma_min_length = 32U;
    capabilities->poll_budget_us = 20U;
    capabilities->dma_max_length = dma_wiring[wiring[device].spi_index].enabled
                                 ? BSP_SPI_DMA_MAX_BYTES : 0U;
    capabilities->polling_supported = true;
    /* DMA mapping is configured for physical SPI1-4. Only controllers exposed
     * through this board's logical device table can report usable capability. */
    capabilities->dma_supported = dma_wiring[wiring[device].spi_index].enabled &&
                                  (contexts[device].data_width == 8U) &&
                                  bsp_spi_dma_mapping_is_valid(device);
    return BSP_SPI_PORT_OK;
}

bsp_spi_port_result_t bsp_spi_port_prepare_transfer(
    uint32_t device, bsp_spi_port_backend_t backend, size_t length)
{
    bsp_spi_port_capabilities_t capabilities;
    bsp_spi_port_result_t result;

    result = bsp_spi_port_get_capabilities(device, &capabilities);
    if (result != BSP_SPI_PORT_OK) { return result; }
    if (length == 0U) { return BSP_SPI_PORT_ERROR_INVALID; }
    if (backend == BSP_SPI_PORT_BACKEND_POLLING) { return BSP_SPI_PORT_OK; }
    if (backend != BSP_SPI_PORT_BACKEND_DMA) { return BSP_SPI_PORT_ERROR_NOT_SUPPORTED; }
    if (!capabilities.dma_supported || (length > capabilities.dma_max_length))
    {
        return BSP_SPI_PORT_ERROR_NOT_SUPPORTED;
    }
    return bsp_spi_reserve_dma(device);
}

static uint16_t bsp_spi_read_frame(SPI_TypeDef *spi, bool wide)
{
    if (wide) { return *(volatile uint16_t *)&spi->DR; }
    return *(volatile uint8_t *)&spi->DR;
}

static void bsp_spi_write_frame(SPI_TypeDef *spi, bool wide, uint16_t value)
{
    if (wide) { *(volatile uint16_t *)&spi->DR = value; }
    else { *(volatile uint8_t *)&spi->DR = (uint8_t)value; }
}

static bsp_spi_port_result_t bsp_spi_transfer_polling(uint32_t device,
                                                       const void *send_buf,
                                                       void *recv_buf,
                                                       size_t length,
                                                       uint16_t dummy_data,
                                                       uint32_t timeout_ms,
                                                       size_t *transferred)
{
    SPI_TypeDef *spi;
    bool wide;
    size_t count, tx_count = 0U, rx_count = 0U;
    size_t polls = 0U;
    size_t loops = 0U;
    size_t window;
    uint32_t start;
    bsp_spi_port_result_t result = BSP_SPI_PORT_OK;

    if ((device >= BSP_SPI_PORT_DEVICE_COUNT) || (transferred == NULL) || (length == 0U))
    {
        return BSP_SPI_PORT_ERROR_INVALID;
    }
    *transferred = 0U;
    if (!contexts[device].configured) { return BSP_SPI_PORT_ERROR_STATE; }
    if (timeout_ms == 0U) { return BSP_SPI_PORT_ERROR_TIMEOUT; }

    spi = wiring[device].driver->spi;
    if ((spi->CR1 & SPI_CR1_SPE) == 0U) { return BSP_SPI_PORT_ERROR_STATE; }
    if (contexts[device].data_width == 16U)
    {
        if (((length & 1U) != 0U) ||
            ((send_buf != NULL) && (((uintptr_t)send_buf & 1U) != 0U)) ||
            ((recv_buf != NULL) && (((uintptr_t)recv_buf & 1U) != 0U)))
        {
            return BSP_SPI_PORT_ERROR_INVALID;
        }
    }
    wide = contexts[device].data_width == 16U;
    window = wide ? 2U : 3U;
    count = wide ? length / 2U : length;
    start = (timeout_ms == UINT32_MAX) ? 0U : bsp_spi_port_time_ms();

    while (rx_count < count)
    {
        const uint32_t status = spi->SR;
        bool progressed = false;

        if (((++loops & 15U) == 0U) && (timeout_ms != UINT32_MAX) &&
            ((uint32_t)(bsp_spi_port_time_ms() - start) >= timeout_ms))
        {
            result = BSP_SPI_PORT_ERROR_TIMEOUT;
            goto done;
        }
        if (bsp_spi_dma_error(status))
        {
            result = BSP_SPI_PORT_ERROR_IO;
            goto done;
        }
        if ((status & SPI_SR_RXNE) != 0U)
        {
            const uint16_t value = bsp_spi_read_frame(spi, wide);
            if (recv_buf != NULL)
            {
                if (wide) { ((uint16_t *)recv_buf)[rx_count] = value; }
                else { ((uint8_t *)recv_buf)[rx_count] = (uint8_t)value; }
            }
            ++rx_count;
            *transferred = wide ? rx_count * 2U : rx_count;
            progressed = true;
        }
        if ((tx_count < count) && ((tx_count - rx_count) < window) &&
            ((status & SPI_SR_TXE) != 0U))
        {
            uint16_t value = dummy_data;
            if (send_buf != NULL)
            {
                value = wide ? ((const uint16_t *)send_buf)[tx_count]
                             : ((const uint8_t *)send_buf)[tx_count];
            }
            bsp_spi_write_frame(spi, wide, value);
            ++tx_count;
            progressed = true;
        }
        if (progressed) { polls = 0U; }
        else if (++polls >= 1000000U)
        {
            if (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING)
            {
                result = BSP_SPI_PORT_ERROR_TIMEOUT;
                goto done;
            }
            polls = 0U;
        }
    }

    result = bsp_spi_wait_status(spi, SPI_SR_BSY, 0U, start, timeout_ms);
    if ((result == BSP_SPI_PORT_OK) &&
        ((spi->SR & (SPI_SR_FTLVL | SPI_SR_FRLVL)) != 0U))
    {
        result = BSP_SPI_PORT_ERROR_IO;
    }
    if ((result == BSP_SPI_PORT_OK) && (timeout_ms != UINT32_MAX) &&
        ((uint32_t)(bsp_spi_port_time_ms() - start) >= timeout_ms))
    {
        result = BSP_SPI_PORT_ERROR_TIMEOUT;
    }
done:
    if (result != BSP_SPI_PORT_OK) { bsp_spi_stop_and_reset(device); }
    return result;
}

static uint32_t bsp_spi_ms_to_ticks(uint32_t timeout_ms)
{
    uint64_t ticks;
    if (timeout_ms == UINT32_MAX) { return portMAX_DELAY; }
    ticks = ((uint64_t)timeout_ms * configTICK_RATE_HZ + 999U) / 1000U;
    if (ticks == 0U) { ticks = 1U; }
    return (ticks >= portMAX_DELAY) ? (portMAX_DELAY - 1U) : (uint32_t)ticks;
}

static bsp_spi_port_result_t bsp_spi_dma_configure_streams(uint32_t device,
                                                            size_t length,
                                                            size_t frames)
{
    bsp_spi_context_t *context = &contexts[device];
    SPI_TypeDef *spi = wiring[device].driver->spi;
    const bsp_spi_dma_wiring_t *mapping = &dma_wiring[wiring[device].spi_index];
    const uint32_t common = DMA_CCR_TCIE | DMA_CCR_TEIE | DMA_CCR_DMEIE |
                            DMA_CCR_PL_VALUE(DMA_PRIORITY_HIGH) |
                            DMA_CCR_PSIZE_BYTE | DMA_CCR_MSIZE_BYTE |
                            DMA_CCR_MINC;

    if ((context->dma_rx == NULL) || (context->dma_tx == NULL) || context->dma_faulted)
    {
        return BSP_SPI_PORT_ERROR_STATE;
    }
    if ((length > BSP_SPI_DMA_MAX_BYTES) || (frames == 0U) || (frames > 0xFFFFU))
    {
        return BSP_SPI_PORT_ERROR_NOT_SUPPORTED;
    }
    dma_stream_disable(context->dma_rx);
    dma_stream_disable(context->dma_tx);
    dma_stream_set_trigger(context->dma_rx, mapping->rx_request);
    dma_stream_set_trigger(context->dma_tx, mapping->tx_request);
    dma_stream_set_peripheral(context->dma_rx, (uint32_t)(uintptr_t)&spi->DR);
    dma_stream_set_peripheral(context->dma_tx, (uint32_t)(uintptr_t)&spi->DR);
    dma_stream_set_memory(context->dma_rx,
                          (uint32_t)(uintptr_t)spi_dma_rx[device]);
    dma_stream_set_memory(context->dma_tx,
                          (uint32_t)(uintptr_t)spi_dma_tx[device]);
    dma_stream_set_count(context->dma_rx, (uint32_t)frames);
    dma_stream_set_count(context->dma_tx, (uint32_t)frames);
    context->dma_rx->dmast->SxFCR = DMA_FCR_DMDIS_FIFO_DISABLE;
    context->dma_tx->dmast->SxFCR = DMA_FCR_DMDIS_FIFO_DISABLE;
    dma_stream_set_transfer_mode(context->dma_rx, common | DMA_CCR_DIR_P2M);
    dma_stream_set_transfer_mode(context->dma_tx, common | DMA_CCR_DIR_M2P);
    dma_stream_clear_interrupts(context->dma_rx);
    dma_stream_clear_interrupts(context->dma_tx);
    return BSP_SPI_PORT_OK;
}

void bsp_spi_port_disarm_transfer(uint32_t device)
{
    bsp_spi_context_t *context;
    if (device >= BSP_SPI_PORT_DEVICE_COUNT) { return; }
    context = &contexts[device];
    if ((context->dma_rx == NULL) || (context->dma_tx == NULL)) { return; }
    (void)bsp_spi_dma_stop(device);
    context->dma_events = 0U;
    context->dma_armed = false;
}

bsp_spi_port_result_t bsp_spi_port_arm_transfer(
    uint32_t device, bsp_spi_port_backend_t backend, const void *send_buf,
    void *recv_buf, size_t length, uint16_t dummy_data)
{
    bsp_spi_context_t *context;
    bsp_spi_port_result_t result;
    (void)recv_buf;

    if (device >= BSP_SPI_PORT_DEVICE_COUNT) { return BSP_SPI_PORT_ERROR_INVALID; }
    if (backend == BSP_SPI_PORT_BACKEND_POLLING) { return BSP_SPI_PORT_OK; }
    if (backend != BSP_SPI_PORT_BACKEND_DMA) { return BSP_SPI_PORT_ERROR_NOT_SUPPORTED; }
    context = &contexts[device];
    if (!dma_wiring[wiring[device].spi_index].enabled || !context->configured ||
        (context->data_width != 8U) ||
        (length == 0U) || (length > BSP_SPI_DMA_MAX_BYTES))
    {
        return BSP_SPI_PORT_ERROR_NOT_SUPPORTED;
    }
    if ((wiring[device].driver->spi->SR &
         (SPI_SR_BSY | SPI_SR_FTLVL | SPI_SR_FRLVL |
          SPI_SR_OVR | SPI_SR_MODF | SPI_SR_FRE)) != 0U)
    {
        return BSP_SPI_PORT_ERROR_IO;
    }
    result = bsp_spi_reserve_dma(device);
    if (result != BSP_SPI_PORT_OK) { return result; }

    if (send_buf != NULL) { memcpy(spi_dma_tx[device], send_buf, length); }
    else { memset(spi_dma_tx[device], (uint8_t)dummy_data, length); }
    memset(spi_dma_rx[device], 0, length);
    bsp_spi_cache_clean(spi_dma_tx[device], length);
    bsp_spi_cache_clean_invalidate(spi_dma_rx[device], length);
    result = bsp_spi_dma_configure_streams(device, length, length);
    if (result != BSP_SPI_PORT_OK) { return result; }
    while (xSemaphoreTake(context->dma_sem, 0U) == pdTRUE) { }
    context->dma_events = 0U;
    dma_stream_enable(context->dma_rx);
    wiring[device].driver->spi->CR2 |= SPI_CR2_RXDMAEN;
    context->dma_armed = true;
    return BSP_SPI_PORT_OK;
}

static bsp_spi_port_result_t bsp_spi_transfer_dma(uint32_t device, void *recv_buf,
                                                   size_t length, uint32_t timeout_ms,
                                                   size_t *transferred)
{
    bsp_spi_context_t *context = &contexts[device];
    SPI_TypeDef *spi = wiring[device].driver->spi;
    const uint32_t start = (timeout_ms == UINT32_MAX) ? 0U : bsp_spi_port_time_ms();
    size_t received = 0U;
    bsp_spi_port_result_t result = BSP_SPI_PORT_OK;

    if (!context->dma_armed) { return BSP_SPI_PORT_ERROR_STATE; }
    if (timeout_ms == 0U) { result = BSP_SPI_PORT_ERROR_TIMEOUT; goto cleanup; }
    dma_stream_enable(context->dma_tx);
    spi->CR2 |= SPI_CR2_TXDMAEN;
    while ((context->dma_events & (BSP_SPI_DMA_EVENT_RX_DONE | BSP_SPI_DMA_EVENT_TX_DONE)) !=
           (BSP_SPI_DMA_EVENT_RX_DONE | BSP_SPI_DMA_EVENT_TX_DONE))
    {
        uint32_t remaining;
        const uint32_t events = context->dma_events;
        if ((events & BSP_SPI_DMA_EVENT_ERROR) != 0U)
        {
            result = BSP_SPI_PORT_ERROR_IO;
            break;
        }
        if (timeout_ms == UINT32_MAX) { remaining = UINT32_MAX; }
        else
        {
            const uint32_t elapsed = bsp_spi_port_time_ms() - start;
            if (elapsed >= timeout_ms)
            {
                result = BSP_SPI_PORT_ERROR_TIMEOUT;
                break;
            }
            remaining = timeout_ms - elapsed;
        }
        if (xSemaphoreTake(context->dma_sem, bsp_spi_ms_to_ticks(remaining)) != pdTRUE)
        {
            if (timeout_ms != UINT32_MAX) { result = BSP_SPI_PORT_ERROR_TIMEOUT; break; }
        }
        if (bsp_spi_dma_error(spi->SR)) { result = BSP_SPI_PORT_ERROR_IO; break; }
    }

    {
        const size_t remaining_frames = dma_stream_get_count(context->dma_rx);
        received = (remaining_frames <= length) ? (length - remaining_frames) : 0U;
    }
    if (result == BSP_SPI_PORT_OK)
    {
        result = bsp_spi_wait_status(spi, SPI_SR_BSY, 0U, start, timeout_ms);
        if ((result == BSP_SPI_PORT_OK) &&
            ((spi->SR & (SPI_SR_FTLVL | SPI_SR_FRLVL)) != 0U))
        {
            result = BSP_SPI_PORT_ERROR_IO;
        }
    }
cleanup:
    if (bsp_spi_dma_stop(device) != BSP_SPI_PORT_OK)
    {
        result = BSP_SPI_PORT_ERROR_IO;
        received = 0U;
    }
    context->dma_armed = false;
    if (received > length) { received = length; }
    bsp_spi_cache_invalidate(spi_dma_rx[device], received);
    if ((recv_buf != NULL) && (received != 0U))
    {
        memcpy(recv_buf, spi_dma_rx[device], received);
    }
    *transferred = received;
    return result;
}

bsp_spi_port_result_t bsp_spi_port_transfer(uint32_t device,
                                            bsp_spi_port_backend_t backend,
                                            const void *send_buf, void *recv_buf,
                                            size_t length, uint16_t dummy_data,
                                            uint32_t timeout_ms, size_t *transferred)
{
    bsp_spi_port_result_t result;
    if ((device >= BSP_SPI_PORT_DEVICE_COUNT) || (transferred == NULL) || (length == 0U))
    {
        return BSP_SPI_PORT_ERROR_INVALID;
    }
    *transferred = 0U;
    if (backend == BSP_SPI_PORT_BACKEND_POLLING)
    {
        return bsp_spi_transfer_polling(device, send_buf, recv_buf, length,
                                        dummy_data, timeout_ms, transferred);
    }
    if (backend != BSP_SPI_PORT_BACKEND_DMA) { return BSP_SPI_PORT_ERROR_NOT_SUPPORTED; }
    if ((length == 0U) || (length > BSP_SPI_DMA_MAX_BYTES))
    {
        return BSP_SPI_PORT_ERROR_INVALID;
    }
    result = bsp_spi_transfer_dma(device, recv_buf, length, timeout_ms, transferred);
    if (result != BSP_SPI_PORT_OK) { bsp_spi_stop_and_reset(device); }
    return result;
}

bsp_spi_port_result_t bsp_spi_port_set_cs(uint32_t device, bool asserted)
{
    const bsp_spi_context_t *context;
    bool high;

    if (device >= BSP_SPI_PORT_DEVICE_COUNT) { return BSP_SPI_PORT_ERROR_INVALID; }
    context = &contexts[device];
    if (!context->initialized || (asserted && !context->configured))
    {
        return BSP_SPI_PORT_ERROR_STATE;
    }

    high = (asserted == context->cs_active_high);
    if (!asserted) { bsp_spi_cs_delay(); }
    if (high) { gpio_set_pin(wiring[device].cs); }
    else { gpio_clear_pin(wiring[device].cs); }
    bsp_spi_cs_delay();
    return BSP_SPI_PORT_OK;
}

bsp_spi_port_result_t bsp_spi_port_deinit(uint32_t device)
{
    bsp_spi_context_t *context;

    if (device >= BSP_SPI_PORT_DEVICE_COUNT) { return BSP_SPI_PORT_ERROR_INVALID; }
    context = &contexts[device];
    if (!context->initialized) { return BSP_SPI_PORT_ERROR_STATE; }

    if ((context->dma_rx != NULL) && (context->dma_tx != NULL))
    {
        if (bsp_spi_dma_stop(device) != BSP_SPI_PORT_OK)
        {
            return BSP_SPI_PORT_ERROR_IO;
        }
        dma_stream_free(context->dma_rx);
        dma_stream_free(context->dma_tx);
        context->dma_rx = NULL;
        context->dma_tx = NULL;
        context->dma_faulted = false;
    }
    if (context->configured) { bsp_spi_stop_and_reset(device); }
    (void)bsp_spi_port_set_cs(device, false);
    bsp_spi_set_clock(wiring[device].driver, false);
    context->initialized = false;
    return BSP_SPI_PORT_OK;
}

uint32_t bsp_spi_port_time_ms(void)
{
    /* 与 board.c 的 hal_time_ms 相同折算；1 kHz 节拍直接取计数避免除法。 */
#if configTICK_RATE_HZ == 1000
    return (uint32_t)xTaskGetTickCount();
#else
    return (uint32_t)(((uint64_t)xTaskGetTickCount() * 1000ULL) / configTICK_RATE_HZ);
#endif
}
