/**
 * @file    landtower_hal_spi.c
 * @brief   同步 SPI 硬件抽象层（HAL）实现
 * @details 本文件完成参数检查、控制器互斥、配置切换和消息编排；硬件访问
 *          通过 BSP 提供的 bsp_spi_port.h 端口接口完成，不直接操作寄存器。
 *          事务编排与片选语义参考 RT-Thread SPI core（dev_spi_core.c），
 *          职责边界见 docs/spi-hal-modification-plan.md，参考代码溯源见
 *          docs/spi-hal-implementation-reference.md。
 * @note    控制器锁为 FreeRTOS 递归互斥量：hal_spi_take_bus() 可与内部
 *          传输嵌套，映射到同一控制器的设备共享同一把锁。调度器启动前
 *          按单线程启动上下文处理，不触碰互斥量。
 */
#include "landtower_hal_spi.h"
#include "bsp_spi_port.h"

#include <semphr.h>
#include <task.h>

/* 物理控制器状态。映射到同一控制器的设备句柄共享互斥量与配置缓存。 */
typedef struct
{
    StaticSemaphore_t mutex_storage;
    SemaphoreHandle_t mutex;        /**< 递归互斥量，首次 open 时静态创建 */
    hal_spi_t *applied_device;      /**< 当前已应用配置的设备 */
    hal_spi_t *owner;               /**< 显式占用控制器的逻辑设备 */
    hal_spi_t *selected;            /**< 片选有效或尚未确认释放的设备 */
    uint32_t depth;                 /**< 显式 take_bus 嵌套层数 */
    uint32_t active_devices;        /**< 已初始化的设备数量 */
} hal_spi_controller_t;

/* 一个逻辑设备固定映射到一个控制器，关闭后仍保留静态映射。 */
struct hal_spi
{
    uint32_t port_device;
    hal_spi_controller_t *controller;
    bool opened;
    bool initialized;
    bsp_spi_port_config_t port_config;
    hal_spi_backend_t backend;
    uint16_t dummy_data;
    bool allow_sck_gap;
};

static hal_spi_t spi_devices[HAL_SPI_INSTANCE_COUNT];
static hal_spi_controller_t spi_controllers[BSP_SPI_PORT_CONTROLLER_COUNT];

/* BSP 端口结果码与 HAL 结果码按契约一一对应（见 bsp_spi_port.h）。 */
static hal_spi_result_t hal_spi_map_result(bsp_spi_port_result_t result)
{
    switch (result)
    {
    case BSP_SPI_PORT_OK:                   return HAL_SPI_OK;
    case BSP_SPI_PORT_ERROR_INVALID:        return HAL_SPI_ERROR_INVALID;
    case BSP_SPI_PORT_ERROR_STATE:          return HAL_SPI_ERROR_STATE;
    case BSP_SPI_PORT_ERROR_BUSY:           return HAL_SPI_ERROR_BUSY;
    case BSP_SPI_PORT_ERROR_TIMEOUT:        return HAL_SPI_ERROR_TIMEOUT;
    case BSP_SPI_PORT_ERROR_NOT_SUPPORTED:  return HAL_SPI_ERROR_NOT_SUPPORTED;
    case BSP_SPI_PORT_ERROR_IO:             return HAL_SPI_ERROR_IO;
    default:                                return HAL_SPI_ERROR_IO;
    }
}

/* 公开配置检查。当前支持主机的 8 位和 16 位帧。 */
static hal_spi_result_t hal_spi_validate_config(const hal_spi_config_t *config)
{
    if (((unsigned)config->mode > (unsigned)HAL_SPI_MODE_3) ||
        (config->max_hz == 0U))
    {
        return HAL_SPI_ERROR_INVALID;
    }
    if (config->role != HAL_SPI_ROLE_MASTER)
    {
        return HAL_SPI_ERROR_NOT_SUPPORTED;
    }
    if ((config->data_width != 8U) && (config->data_width != 16U))
    {
        return HAL_SPI_ERROR_NOT_SUPPORTED;
    }
    if ((unsigned)config->backend > (unsigned)HAL_SPI_BACKEND_DMA)
    {
        return HAL_SPI_ERROR_INVALID;
    }
    return HAL_SPI_OK;
}

static void hal_spi_convert_config(const hal_spi_config_t *config,
                                   bsp_spi_port_config_t *port_config)
{
    port_config->mode = (uint8_t)config->mode;
    port_config->master = (config->role == HAL_SPI_ROLE_MASTER);
    port_config->data_width = config->data_width;
    port_config->lsb_first = config->lsb_first;
    port_config->cs_active_high = config->cs_active_high;
    port_config->max_hz = config->max_hz;
}

/* 向上取整，避免不足一毫秒的 tick 被截断。UINT32_MAX 专用于永久等待。 */
static uint32_t hal_spi_ticks_to_ms(TickType_t ticks)
{
    uint64_t ms;

    if (ticks == portMAX_DELAY) { return UINT32_MAX; }
    ms = ((uint64_t)ticks * 1000U + configTICK_RATE_HZ - 1U) / configTICK_RATE_HZ;
    return (ms >= UINT32_MAX) ? UINT32_MAX - 1U : (uint32_t)ms;
}

static uint32_t hal_spi_remaining_ms(uint32_t start, uint32_t budget)
{
    uint32_t elapsed;

    if (budget == UINT32_MAX) { return UINT32_MAX; }
    elapsed = bsp_spi_port_time_ms() - start;
    return (elapsed >= budget) ? 0U : budget - elapsed;
}

/* 在调用 BSP 前记录可能已选中的设备， GPIO 操作失败也需要尝试撤选。 */
static hal_spi_result_t hal_spi_set_cs(hal_spi_t *spi, bool asserted)
{
    hal_spi_controller_t *ctl = spi->controller;
    hal_spi_result_t result;

    if (asserted) { ctl->selected = spi; }
    result = hal_spi_map_result(bsp_spi_port_set_cs(spi->port_device, asserted));
    if (!asserted && (result == HAL_SPI_OK)) { ctl->selected = NULL; }
    return result;
}

static void hal_spi_unlock(hal_spi_controller_t *ctl)
{
    if (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING)
    {
        (void)xSemaphoreGiveRecursive(ctl->mutex);
    }
}

/* 所有可变状态在控制器锁内读写。调度器启动前只允许单线程访问。 */
static hal_spi_result_t hal_spi_lock(hal_spi_t *spi, TickType_t timeout_ticks)
{
    hal_spi_controller_t *ctl = spi->controller;
    BaseType_t scheduler;

    if (xPortIsInsideInterrupt() != pdFALSE) { return HAL_SPI_ERROR_STATE; }
    scheduler = xTaskGetSchedulerState();
    if (scheduler == taskSCHEDULER_RUNNING)
    {
        if (xSemaphoreTakeRecursive(ctl->mutex, timeout_ticks) != pdTRUE)
        {
            return (timeout_ticks == 0U) ? HAL_SPI_ERROR_BUSY : HAL_SPI_ERROR_TIMEOUT;
        }
    }
    else if (scheduler != taskSCHEDULER_NOT_STARTED)
    {
        return HAL_SPI_ERROR_STATE;
    }

    /* 同一任务的递归互斥量不能区分两个设备。 */
    if ((ctl->owner != NULL) && (ctl->owner != spi))
    {
        hal_spi_unlock(ctl);
        return HAL_SPI_ERROR_STATE;
    }
    /* 上次自动事务撤选失败时，先恢复空闲电平，再允许配置或访问硬件。 */
    if ((ctl->owner == NULL) && (ctl->selected != NULL))
    {
        hal_spi_result_t result = hal_spi_set_cs(ctl->selected, false);
        if (result != HAL_SPI_OK)
        {
            hal_spi_unlock(ctl);
            return result;
        }
    }
    return HAL_SPI_OK;
}

/* 只能由显式占用总线的任务通过同一个设备句柄操作片选和释放总线。 */
static bool hal_spi_owns_bus(const hal_spi_t *spi)
{
    const hal_spi_controller_t *ctl = spi->controller;
    BaseType_t scheduler;

    if (xPortIsInsideInterrupt() != pdFALSE) { return false; }
    scheduler = xTaskGetSchedulerState();
    if (scheduler == taskSCHEDULER_RUNNING)
    {
        if (xSemaphoreGetMutexHolder(ctl->mutex) != xTaskGetCurrentTaskHandle())
        {
            return false;
        }
    }
    else if (scheduler != taskSCHEDULER_NOT_STARTED)
    {
        return false;
    }
    return ctl->owner == spi;
}

/* 传输或复位使配置失效时，下次使用恢复该设备上一次成功提交的配置。 */
static hal_spi_result_t hal_spi_apply_config(hal_spi_t *spi)
{
    hal_spi_controller_t *ctl = spi->controller;
    hal_spi_result_t result;

    if (ctl->applied_device == spi) { return HAL_SPI_OK; }
    if (ctl->selected != NULL) { return HAL_SPI_ERROR_STATE; }
    result = hal_spi_map_result(bsp_spi_port_configure(spi->port_device, &spi->port_config));
    ctl->applied_device = (result == HAL_SPI_OK) ? spi : NULL;
    return result;
}

/* 用户消息可能复用。先判环并清空本次输出，等锁失败也不会留下旧计数。 */
static bool hal_spi_prepare_chain(hal_spi_message_t *head)
{
    hal_spi_message_t *slow = head;
    hal_spi_message_t *fast = head;

    while ((fast != NULL) && (fast->next != NULL))
    {
        fast->transferred = 0U;
        fast->backend = HAL_SPI_BACKEND_AUTO;
        fast->next->transferred = 0U;
        fast->next->backend = HAL_SPI_BACKEND_AUTO;
        slow = slow->next;
        fast = fast->next->next;
        if (slow == fast) { return false; }
    }
    if (fast != NULL)
    {
        fast->transferred = 0U;
        fast->backend = HAL_SPI_BACKEND_AUTO;
    }
    return true;
}

/* 锁内预检整链。开始传输后才发现后续段不合法，可能已发出写指令。 */
static hal_spi_message_t *hal_spi_invalid_segment(const hal_spi_t *spi,
                                                  hal_spi_message_t *segment)
{
    const hal_spi_controller_t *ctl = spi->controller;
    bool selected = ctl->selected != NULL;

    for (; segment != NULL; segment = segment->next)
    {
        if ((segment->length == 0U) || (segment->cs_take == selected))
        {
            return segment;
        }
        if ((spi->port_config.data_width == 16U) &&
            (((segment->length & 1U) != 0U) ||
             (((uintptr_t)segment->send_buf & 1U) != 0U) ||
             (((uintptr_t)segment->recv_buf & 1U) != 0U)))
        {
            return segment;
        }
        selected = !segment->cs_release;
        if ((segment->next == NULL) && selected && (ctl->owner == NULL))
        {
            return segment;
        }
    }
    return NULL;
}

static bool hal_spi_wire_time_us(size_t length, uint32_t actual_hz, uint64_t *wire_us)
{
    uint64_t numerator;

    if ((actual_hz == 0U) || (wire_us == NULL) ||
        ((uint64_t)length > (UINT64_MAX - (uint64_t)actual_hz + 1U) / 8000000ULL))
    {
        return false;
    }
    numerator = (uint64_t)length * 8000000ULL;
    *wire_us = (numerator + actual_hz - 1U) / actual_hz;
    return true;
}

static hal_spi_result_t hal_spi_prepare_backend(hal_spi_t *spi,
                                                 hal_spi_backend_t policy,
                                                 hal_spi_message_t *segment,
                                                 const bsp_spi_port_capabilities_t *caps,
                                                 uint64_t poll_used_us,
                                                 uint64_t *wire_us)
{
    const bool auto_select = (policy == HAL_SPI_BACKEND_AUTO);
    const bool over_budget = (poll_used_us >= caps->poll_budget_us) ||
                             (*wire_us > ((uint64_t)caps->poll_budget_us - poll_used_us));
    bool prefer_dma = auto_select &&
                      ((segment->length >= caps->dma_min_length) || over_budget);
    bsp_spi_port_backend_t selected;
    bsp_spi_port_result_t port_result;

    /* 首版没有经过验证的无停钟后端。拒绝静默违反从机时钟连续性要求。 */
    if (!spi->allow_sck_gap) { return HAL_SPI_ERROR_NOT_SUPPORTED; }
    if (policy == HAL_SPI_BACKEND_IRQ) { return HAL_SPI_ERROR_NOT_SUPPORTED; }

    if (!auto_select)
    {
        selected = (policy == HAL_SPI_BACKEND_DMA)
                 ? BSP_SPI_PORT_BACKEND_DMA : BSP_SPI_PORT_BACKEND_POLLING;
        port_result = bsp_spi_port_prepare_transfer(spi->port_device, selected,
                                                     segment->length);
        if (port_result != BSP_SPI_PORT_OK) { return hal_spi_map_result(port_result); }
        segment->backend = policy;
        return HAL_SPI_OK;
    }

    if (!prefer_dma)
    {
        if (!caps->polling_supported) { return HAL_SPI_ERROR_NOT_SUPPORTED; }
        port_result = bsp_spi_port_prepare_transfer(
            spi->port_device, BSP_SPI_PORT_BACKEND_POLLING, segment->length);
        if (port_result != BSP_SPI_PORT_OK) { return hal_spi_map_result(port_result); }
        segment->backend = HAL_SPI_BACKEND_POLLING;
        return HAL_SPI_OK;
    }

    if (caps->dma_supported)
    {
        port_result = bsp_spi_port_prepare_transfer(
            spi->port_device, BSP_SPI_PORT_BACKEND_DMA, segment->length);
        if (port_result == BSP_SPI_PORT_OK)
        {
            segment->backend = HAL_SPI_BACKEND_DMA;
            return HAL_SPI_OK;
        }
        if ((port_result != BSP_SPI_PORT_ERROR_BUSY) &&
            (port_result != BSP_SPI_PORT_ERROR_NOT_SUPPORTED) &&
            (port_result != BSP_SPI_PORT_ERROR_STATE))
        {
            return hal_spi_map_result(port_result);
        }
        if (!caps->polling_supported || over_budget)
        {
            return hal_spi_map_result(port_result);
        }
    }
    else if (!caps->polling_supported || over_budget)
    {
        return HAL_SPI_ERROR_NOT_SUPPORTED;
    }

    port_result = bsp_spi_port_prepare_transfer(
        spi->port_device, BSP_SPI_PORT_BACKEND_POLLING, segment->length);
    if (port_result != BSP_SPI_PORT_OK) { return hal_spi_map_result(port_result); }
    segment->backend = HAL_SPI_BACKEND_POLLING;
    return HAL_SPI_OK;
}

/* 简单收发和两段命令使用自动片选。显式选中设备时，沿用外层的片选周期。
 * 用户传入的消息链则严格按每一段的标志执行，不修改用户的片选标志。 */
static hal_spi_result_t hal_spi_xfer_chain(hal_spi_t *spi, hal_spi_message_t *message,
                                           TickType_t timeout_ticks, bool auto_cs,
                                           uint8_t required_width,
                                           hal_spi_message_t **failed_message,
                                           bool override_backend,
                                           hal_spi_backend_t backend_override)
{
    hal_spi_controller_t *ctl = spi->controller;
    hal_spi_message_t *segment = message;
    const hal_spi_backend_t backend_policy = override_backend
                                           ? backend_override : spi->backend;
    hal_spi_result_t result;
    uint32_t start;
    const uint32_t budget = hal_spi_ticks_to_ms(timeout_ticks);
    bool dma_armed = false;

    if (failed_message != NULL) { *failed_message = message; }
    if (xPortIsInsideInterrupt() != pdFALSE) { return HAL_SPI_ERROR_STATE; }
    start = bsp_spi_port_time_ms();
    result = hal_spi_lock(spi, timeout_ticks);
    if (result != HAL_SPI_OK) { return result; }

    if (!spi->initialized ||
        ((required_width != 0U) && (spi->port_config.data_width != required_width)))
    {
        result = HAL_SPI_ERROR_STATE;
        goto unlock;
    }
    if (auto_cs && (ctl->selected != NULL))
    {
        /* 内部消息只可能是单段或两段。 */
        message->cs_take = false;
        if (message->next != NULL) { message->next->cs_release = false; }
        else { message->cs_release = false; }
    }
    segment = hal_spi_invalid_segment(spi, message);
    if (segment != NULL)
    {
        result = HAL_SPI_ERROR_INVALID;
        goto unlock;
    }

    segment = message;
    if (hal_spi_remaining_ms(start, budget) == 0U)
    {
        result = HAL_SPI_ERROR_TIMEOUT;
        goto fail;
    }
    result = hal_spi_apply_config(spi);
    if (result != HAL_SPI_OK) { goto unlock; }

    {
        bsp_spi_port_capabilities_t capabilities;
        uint64_t poll_used_us = 0U;

        result = hal_spi_map_result(bsp_spi_port_get_capabilities(
            spi->port_device, &capabilities));
        if (result != HAL_SPI_OK) { goto unlock; }
        for (segment = message; segment != NULL; segment = segment->next)
        {
            uint64_t wire_us;

            if (!hal_spi_wire_time_us(segment->length, capabilities.actual_hz, &wire_us))
            {
                result = HAL_SPI_ERROR_INVALID;
                goto unlock;
            }
            result = hal_spi_prepare_backend(spi, backend_policy, segment, &capabilities,
                                             poll_used_us, &wire_us);
            if (result != HAL_SPI_OK) { goto unlock; }
            if ((backend_policy == HAL_SPI_BACKEND_AUTO) &&
                (segment->backend == HAL_SPI_BACKEND_POLLING))
            {
                poll_used_us += wire_us;
            }
        }
    }

    segment = message;
    for (; segment != NULL; segment = segment->next)
    {
        uint32_t remaining = hal_spi_remaining_ms(start, budget);
        if (remaining == 0U)
        {
            result = HAL_SPI_ERROR_TIMEOUT;
            goto fail;
        }
        if (segment->backend == HAL_SPI_BACKEND_DMA)
        {
            result = hal_spi_map_result(bsp_spi_port_arm_transfer(
                spi->port_device, BSP_SPI_PORT_BACKEND_DMA,
                segment->send_buf, segment->recv_buf, segment->length,
                spi->dummy_data));
            if (result != HAL_SPI_OK) { goto fail; }
            dma_armed = true;
            remaining = hal_spi_remaining_ms(start, budget);
            if (remaining == 0U)
            {
                result = HAL_SPI_ERROR_TIMEOUT;
                goto fail;
            }
        }
        if (segment->cs_take)
        {
            result = hal_spi_set_cs(spi, true);
            if (result != HAL_SPI_OK) { goto fail; }
            remaining = hal_spi_remaining_ms(start, budget);
            if (remaining == 0U)
            {
                result = HAL_SPI_ERROR_TIMEOUT;
                goto fail;
            }
        }

        result = hal_spi_map_result(bsp_spi_port_transfer(
            spi->port_device,
            (segment->backend == HAL_SPI_BACKEND_DMA)
                ? BSP_SPI_PORT_BACKEND_DMA : BSP_SPI_PORT_BACKEND_POLLING,
            segment->send_buf, segment->recv_buf, segment->length,
            spi->dummy_data, remaining, &segment->transferred));
        dma_armed = false;
        if (result != HAL_SPI_OK) { goto fail; }
        if (segment->transferred != segment->length)
        {
            result = HAL_SPI_ERROR_IO;
            goto fail;
        }
        if (segment->cs_release)
        {
            result = hal_spi_set_cs(spi, false);
            if (result != HAL_SPI_OK) { goto fail; }
        }
        if (hal_spi_remaining_ms(start, budget) == 0U)
        {
            result = HAL_SPI_ERROR_TIMEOUT;
            goto fail;
        }
    }
    goto unlock;

fail:
    /* 保留原始错误和完成计数。复位后 GPIO 撤选仍可用。 */
    if (dma_armed) { bsp_spi_port_disarm_transfer(spi->port_device); }
    if (ctl->selected != NULL) { (void)hal_spi_set_cs(spi, false); }
    ctl->applied_device = NULL;

unlock:
    if (failed_message != NULL) { *failed_message = segment; }
    hal_spi_unlock(ctl);
    return result;
}

hal_spi_result_t hal_spi_open(hal_spi_instance_t instance, hal_spi_t **spi)
{
    hal_spi_t *device;
    hal_spi_controller_t *ctl;
    bsp_spi_port_device_info_t info;
    hal_spi_result_t result;

    if ((spi == NULL) || ((unsigned)instance >= (unsigned)HAL_SPI_INSTANCE_COUNT))
    {
        return HAL_SPI_ERROR_INVALID;
    }
    if (xPortIsInsideInterrupt() != pdFALSE) { return HAL_SPI_ERROR_STATE; }
    if ((uint32_t)instance >= BSP_SPI_PORT_DEVICE_COUNT) { return HAL_SPI_ERROR_NOT_SUPPORTED; }
    result = hal_spi_map_result(bsp_spi_port_device_info((uint32_t)instance, &info));
    if (result != HAL_SPI_OK) { return result; }
    if (info.controller >= BSP_SPI_PORT_CONTROLLER_COUNT) { return HAL_SPI_ERROR_NOT_SUPPORTED; }

    device = &spi_devices[instance];
    ctl = &spi_controllers[info.controller];
    taskENTER_CRITICAL();
    if (ctl->mutex == NULL)
    {
        ctl->mutex = xSemaphoreCreateRecursiveMutexStatic(&ctl->mutex_storage);
    }
    if (device->controller == NULL)
    {
        device->controller = ctl;
        device->port_device = (uint32_t)instance;
    }
    taskEXIT_CRITICAL();
    if (ctl->mutex == NULL) { return HAL_SPI_ERROR_IO; }

    result = hal_spi_lock(device, portMAX_DELAY);
    if (result != HAL_SPI_OK) { return result; }
    device->opened = true;
    *spi = device;
    hal_spi_unlock(ctl);
    return HAL_SPI_OK;
}

/* 仅在 BSP 接受新配置后提交副本，失败时下一次传输恢复旧配置。 */
static hal_spi_result_t hal_spi_set_config(hal_spi_t *spi, const hal_spi_config_t *config,
                                           bool initializing)
{
    hal_spi_controller_t *ctl;
    bsp_spi_port_config_t candidate;
    hal_spi_result_t result;

    if ((spi == NULL) || (config == NULL)) { return HAL_SPI_ERROR_INVALID; }
    result = hal_spi_validate_config(config);
    if (result != HAL_SPI_OK) { return result; }
    ctl = spi->controller;
    result = hal_spi_lock(spi, portMAX_DELAY);
    if (result != HAL_SPI_OK) { return result; }
    if (!spi->opened || (spi->initialized == initializing) || (ctl->selected != NULL))
    {
        result = HAL_SPI_ERROR_STATE;
    }
    else
    {
        hal_spi_convert_config(config, &candidate);
        result = hal_spi_map_result(bsp_spi_port_configure(spi->port_device, &candidate));
        ctl->applied_device = (result == HAL_SPI_OK) ? spi : NULL;
        if (result == HAL_SPI_OK)
        {
            spi->port_config = candidate;
            spi->backend = config->backend;
            spi->dummy_data = config->dummy_data;
            spi->allow_sck_gap = config->allow_sck_gap;
            spi->initialized = true;
            if (initializing) { ++ctl->active_devices; }
        }
    }
    hal_spi_unlock(ctl);
    return result;
}

hal_spi_result_t hal_spi_init(hal_spi_t *spi, const hal_spi_config_t *config)
{
    return hal_spi_set_config(spi, config, true);
}

hal_spi_result_t hal_spi_configure(hal_spi_t *spi, const hal_spi_config_t *config)
{
    return hal_spi_set_config(spi, config, false);
}

static hal_spi_result_t hal_spi_single(hal_spi_t *spi, const void *send_buf, void *recv_buf,
                                       size_t length, TickType_t timeout_ticks,
                                       size_t *transferred, uint8_t required_width)
{
    hal_spi_message_t message = {
        .send_buf = send_buf, .recv_buf = recv_buf, .length = length,
        .cs_take = true, .cs_release = true
    };
    hal_spi_result_t result;

    if (transferred == NULL) { return HAL_SPI_ERROR_INVALID; }
    *transferred = 0U;
    if ((spi == NULL) || (length == 0U)) { return HAL_SPI_ERROR_INVALID; }
    result = hal_spi_xfer_chain(spi, &message, timeout_ticks, true, required_width,
                                NULL, false, HAL_SPI_BACKEND_AUTO);
    *transferred = message.transferred;
    return result;
}

hal_spi_result_t hal_spi_transfer(hal_spi_t *spi,
                                  const void *send_buf,
                                  void *recv_buf,
                                  size_t length,
                                  TickType_t timeout_ticks,
                                  size_t *transferred)
{
    return hal_spi_single(spi, send_buf, recv_buf, length, timeout_ticks, transferred, 0U);
}

hal_spi_result_t hal_spi_send(hal_spi_t *spi,
                              const void *send_buf,
                              size_t length,
                              TickType_t timeout_ticks,
                              size_t *transferred)
{
    if (send_buf == NULL)
    {
        if (transferred != NULL) { *transferred = 0U; }
        return HAL_SPI_ERROR_INVALID;
    }
    return hal_spi_transfer(spi, send_buf, NULL, length, timeout_ticks, transferred);
}

hal_spi_result_t hal_spi_recv(hal_spi_t *spi,
                              void *recv_buf,
                              size_t length,
                              TickType_t timeout_ticks,
                              size_t *transferred)
{
    if (recv_buf == NULL)
    {
        if (transferred != NULL) { *transferred = 0U; }
        return HAL_SPI_ERROR_INVALID;
    }
    return hal_spi_transfer(spi, NULL, recv_buf, length, timeout_ticks, transferred);
}

hal_spi_result_t hal_spi_sendrecv8(hal_spi_t *spi,
                                   uint8_t send_data,
                                   uint8_t *recv_data,
                                   TickType_t timeout_ticks)
{
    size_t transferred;

    if (recv_data == NULL) { return HAL_SPI_ERROR_INVALID; }
    return hal_spi_single(spi, &send_data, recv_data, sizeof(send_data),
                          timeout_ticks, &transferred, 8U);
}

hal_spi_result_t hal_spi_sendrecv16(hal_spi_t *spi,
                                    uint16_t send_data,
                                    uint16_t *recv_data,
                                    TickType_t timeout_ticks)
{
    size_t transferred;

    if (recv_data == NULL) { return HAL_SPI_ERROR_INVALID; }
    /* 原生半字帧，位序由硬件 LSBFIRST 处理。 */
    return hal_spi_single(spi, &send_data, recv_data, sizeof(send_data),
                          timeout_ticks, &transferred, 16U);
}

hal_spi_result_t hal_spi_send_then_recv(hal_spi_t *spi,
                                        const void *send_buf,
                                        size_t send_length,
                                        void *recv_buf,
                                        size_t recv_length,
                                        TickType_t timeout_ticks)
{
    hal_spi_message_t message[2];
    hal_spi_result_t result;

    if ((spi == NULL) || (send_buf == NULL) || (recv_buf == NULL) ||
        (send_length == 0U) || (recv_length == 0U))
    {
        return HAL_SPI_ERROR_INVALID;
    }

    message[0].send_buf = send_buf;
    message[0].recv_buf = NULL;
    message[0].length = send_length;
    message[0].transferred = 0U;
    message[0].next = &message[1];
    message[0].cs_take = true;
    message[0].cs_release = false;

    message[1].send_buf = NULL;
    message[1].recv_buf = recv_buf;
    message[1].length = recv_length;
    message[1].transferred = 0U;
    message[1].next = NULL;
    message[1].cs_take = false;
    message[1].cs_release = true;

    result = hal_spi_xfer_chain(spi, &message[0], timeout_ticks, true, 0U,
                                NULL, false, HAL_SPI_BACKEND_AUTO);
    return result;
}

hal_spi_result_t hal_spi_send_then_send(hal_spi_t *spi,
                                        const void *send_buf1,
                                        size_t send_length1,
                                        const void *send_buf2,
                                        size_t send_length2,
                                        TickType_t timeout_ticks)
{
    hal_spi_message_t message[2];
    hal_spi_result_t result;

    if ((spi == NULL) || (send_buf1 == NULL) || (send_buf2 == NULL) ||
        (send_length1 == 0U) || (send_length2 == 0U))
    {
        return HAL_SPI_ERROR_INVALID;
    }

    message[0].send_buf = send_buf1;
    message[0].recv_buf = NULL;
    message[0].length = send_length1;
    message[0].transferred = 0U;
    message[0].next = &message[1];
    message[0].cs_take = true;
    message[0].cs_release = false;

    message[1].send_buf = send_buf2;
    message[1].recv_buf = NULL;
    message[1].length = send_length2;
    message[1].transferred = 0U;
    message[1].next = NULL;
    message[1].cs_take = false;
    message[1].cs_release = true;

    result = hal_spi_xfer_chain(spi, &message[0], timeout_ticks, true, 0U,
                                NULL, false, HAL_SPI_BACKEND_AUTO);
    return result;
}

hal_spi_result_t hal_spi_transfer_message(hal_spi_t *spi,
                                          hal_spi_message_t *message,
                                          TickType_t timeout_ticks,
                                          hal_spi_message_t **failed_message)
{
    if (failed_message != NULL) { *failed_message = message; }
    if ((spi == NULL) || (message == NULL)) { return HAL_SPI_ERROR_INVALID; }
    if (!hal_spi_prepare_chain(message)) { return HAL_SPI_ERROR_INVALID; }

    return hal_spi_xfer_chain(spi, message, timeout_ticks, false, 0U,
                              failed_message, false, HAL_SPI_BACKEND_AUTO);
}

hal_spi_result_t hal_spi_transfer_message_backend(
    hal_spi_t *spi, hal_spi_message_t *message, hal_spi_backend_t backend,
    TickType_t timeout_ticks, hal_spi_message_t **failed_message)
{
    if ((spi == NULL) || (message == NULL) ||
        ((unsigned)backend > (unsigned)HAL_SPI_BACKEND_DMA))
    {
        if (failed_message != NULL) { *failed_message = message; }
        return HAL_SPI_ERROR_INVALID;
    }
    if (!hal_spi_prepare_chain(message))
    {
        if (failed_message != NULL) { *failed_message = message; }
        return HAL_SPI_ERROR_INVALID;
    }
    return hal_spi_xfer_chain(spi, message, timeout_ticks, false, 0U,
                              failed_message, true, backend);
}

hal_spi_result_t hal_spi_take_bus(hal_spi_t *spi, TickType_t timeout_ticks)
{
    hal_spi_controller_t *ctl;
    hal_spi_result_t result;

    if (spi == NULL) { return HAL_SPI_ERROR_INVALID; }
    ctl = spi->controller;
    result = hal_spi_lock(spi, timeout_ticks);
    if (result != HAL_SPI_OK) { return result; }

    result = spi->initialized ? hal_spi_apply_config(spi) : HAL_SPI_ERROR_STATE;
    if (result != HAL_SPI_OK)
    {
        hal_spi_unlock(ctl);
        return result;
    }
    ctl->owner = spi;
    ++ctl->depth;
    return HAL_SPI_OK;
}

hal_spi_result_t hal_spi_release_bus(hal_spi_t *spi)
{
    hal_spi_controller_t *ctl;
    hal_spi_result_t result;

    if (spi == NULL) { return HAL_SPI_ERROR_INVALID; }
    if (!hal_spi_owns_bus(spi)) { return HAL_SPI_ERROR_STATE; }
    ctl = spi->controller;
    if (ctl->depth == 1U)
    {
        if (ctl->selected != NULL)
        {
            result = hal_spi_set_cs(spi, false);
            if (result != HAL_SPI_OK) { return result; }
        }
        ctl->owner = NULL;
    }
    --ctl->depth;
    hal_spi_unlock(ctl);
    return HAL_SPI_OK;
}

hal_spi_result_t hal_spi_take(hal_spi_t *spi)
{
    hal_spi_result_t result;

    if (spi == NULL) { return HAL_SPI_ERROR_INVALID; }
    if (!hal_spi_owns_bus(spi) || (spi->controller->selected != NULL))
    {
        return HAL_SPI_ERROR_STATE;
    }
    result = hal_spi_apply_config(spi);
    if (result != HAL_SPI_OK) { return result; }
    result = hal_spi_set_cs(spi, true);
    if (result != HAL_SPI_OK) { (void)hal_spi_set_cs(spi, false); }
    return result;
}

hal_spi_result_t hal_spi_release(hal_spi_t *spi)
{
    if (spi == NULL) { return HAL_SPI_ERROR_INVALID; }
    if (!hal_spi_owns_bus(spi) || (spi->controller->selected != spi))
    {
        return HAL_SPI_ERROR_STATE;
    }
    return hal_spi_set_cs(spi, false);
}

/* 用零等待获取锁并在锁内核对状态，避免先查询锁再执行关闭的竞态。 */
static hal_spi_result_t hal_spi_lock_idle(hal_spi_t *spi)
{
    hal_spi_result_t result = hal_spi_lock(spi, 0U);

    if (result == HAL_SPI_ERROR_BUSY) { return HAL_SPI_ERROR_STATE; }
    if (result != HAL_SPI_OK) { return result; }
    if (spi->controller->owner != NULL)
    {
        hal_spi_unlock(spi->controller);
        return HAL_SPI_ERROR_STATE;
    }
    return HAL_SPI_OK;
}

hal_spi_result_t hal_spi_deinit(hal_spi_t *spi)
{
    hal_spi_controller_t *ctl;
    hal_spi_result_t result;

    if (spi == NULL) { return HAL_SPI_ERROR_INVALID; }
    ctl = spi->controller;
    result = hal_spi_lock_idle(spi);
    if (result != HAL_SPI_OK) { return result; }
    if (!spi->initialized)
    {
        result = HAL_SPI_ERROR_STATE;
    }
    else
    {
        if (ctl->active_devices == 1U)
        {
            result = hal_spi_map_result(bsp_spi_port_deinit(spi->port_device));
        }
        if (ctl->applied_device == spi) { ctl->applied_device = NULL; }
        if (result == HAL_SPI_OK)
        {
            --ctl->active_devices;
            spi->initialized = false;
        }
    }
    hal_spi_unlock(ctl);
    return result;
}

hal_spi_result_t hal_spi_close(hal_spi_t *spi)
{
    hal_spi_result_t result;

    if (spi == NULL) { return HAL_SPI_ERROR_INVALID; }
    result = hal_spi_lock_idle(spi);
    if (result != HAL_SPI_OK) { return result; }
    if (!spi->opened || spi->initialized) { result = HAL_SPI_ERROR_STATE; }
    else { spi->opened = false; }
    hal_spi_unlock(spi->controller);
    return result;
}
