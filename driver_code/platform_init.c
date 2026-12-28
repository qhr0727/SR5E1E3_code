#include "hal_platform.h"

#include <clock.h>
#include <osal.h>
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
