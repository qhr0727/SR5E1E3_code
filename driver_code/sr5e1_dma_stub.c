/*
 * Child-platform DMA boundary for the parent UART/CAN PORT.
 *
 * The SDK DMA driver remains enabled for the existing SPI/TIM services. Its
 * descriptor API owns the SDK vectors, so the parent DMA HAL implementation
 * is intentionally not linked into this image. The SR5E1 Board table assigns
 * no managed UART DMA channels, therefore every public parent DMA operation
 * reports NOT_SUPPORTED instead of aliasing the SDK DMA ownership model.
 */
#include "hal_dma.h"

hal_status_t hal_dma_get_capabilities(uint16_t channel, hal_dma_capabilities_t *caps)
{
    (void)channel;
    (void)caps;
    return HAL_STATUS_NOT_SUPPORTED;
}

hal_status_t hal_dma_init(uint16_t channel, hal_dma_t **handle)
{
    (void)channel;
    (void)handle;
    return HAL_STATUS_NOT_SUPPORTED;
}

hal_status_t hal_dma_deinit(hal_dma_t *handle)
{
    (void)handle;
    return HAL_STATUS_NOT_SUPPORTED;
}

hal_status_t hal_dma_config_channel(hal_dma_t *handle, const hal_dma_config_t *config)
{
    (void)handle;
    (void)config;
    return HAL_STATUS_NOT_SUPPORTED;
}

hal_status_t hal_dma_start(hal_dma_t *handle, const hal_dma_transfer_t *transfer)
{
    (void)handle;
    (void)transfer;
    return HAL_STATUS_NOT_SUPPORTED;
}

hal_status_t hal_dma_block_requests(hal_dma_t *handle)
{
    (void)handle;
    return HAL_STATUS_NOT_SUPPORTED;
}

hal_status_t hal_dma_stop(hal_dma_t *handle)
{
    (void)handle;
    return HAL_STATUS_NOT_SUPPORTED;
}

hal_status_t hal_dma_get_status(const hal_dma_t *handle, hal_dma_status_t *status)
{
    (void)handle;
    (void)status;
    return HAL_STATUS_NOT_SUPPORTED;
}

hal_status_t hal_dma_get_remaining(const hal_dma_t *handle, size_t *remaining)
{
    (void)handle;
    (void)remaining;
    return HAL_STATUS_NOT_SUPPORTED;
}

hal_status_t hal_dma_get_stable_remaining(const hal_dma_t *handle, size_t *remaining)
{
    (void)handle;
    (void)remaining;
    return HAL_STATUS_NOT_SUPPORTED;
}

hal_status_t hal_dma_register_callback(hal_dma_t *handle,
                                       hal_dma_callback_t callback,
                                       void *user_data)
{
    (void)handle;
    (void)callback;
    (void)user_data;
    return HAL_STATUS_NOT_SUPPORTED;
}

hal_status_t hal_dma_unregister_callback(hal_dma_t *handle)
{
    (void)handle;
    return HAL_STATUS_NOT_SUPPORTED;
}
