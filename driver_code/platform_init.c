#include "hal_platform.h"

#include <stddef.h>
#include <clock.h>
#include <osal.h>
#include <platform.h>
#include <test_env.h>
#include "sr5e1_internal.h"

hal_status_t hal_platform_init(void)
{
    osal_sys_unlock();
    test_env_init((TestInit_t)(TEST_INIT_CLOCK | TEST_INIT_GPIO | TEST_INIT_BOARD |
                               TEST_INIT_IRQ | TEST_INIT_OSAL));

    if (!SR5E1_PortInit(CLOCK_UART3CLK, CLOCK_FDCANCLK, CLOCK_TIMCLK2) ||
        !SR5E1_SpiBindClock(CLOCK_SPI4CLK))
    {
        return HAL_STATUS_ERROR;
    }
    return HAL_STATUS_OK;
}

hal_status_t hal_platform_get_reset_flags(hal_platform_reset_flags_t *flags)
{
    if (flags == NULL)
    {
        return HAL_STATUS_INVALID_PARAM;
    }
    flags->functional = RCC->FESR;
    flags->destructive = RCC->DESR;
    return HAL_STATUS_OK;
}

hal_status_t hal_platform_reset(void)
{
    /* 沿用 SR5E1 的功能复位请求，避免通过看门狗复位时锁存 FCCU 故障。 */
    __DSB();
    RCC->FSWRR = 0xF41B84D1UL;
    __DSB();
    return HAL_STATUS_OK;
}
