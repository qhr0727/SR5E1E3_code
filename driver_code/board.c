/* ZFEVB-SR5E1E3 板级服务。所有 SDK 对象、引脚、中断和复位操作留在平台端。 */
#include "hal_board.h"

#include <stdio.h>
#include <test_env.h>
#include <osal.h>
#include <clock.h>
#include "bsp_board_devices.h"
#include "uart_protocol.h"
#include "system_init.h"
#include "can_config.h"
#include "sr5e1_internal.h"

void hal_board_init(void)
{
    osal_sys_unlock();
    test_env_init((TestInit_t)(TEST_INIT_CLOCK | TEST_INIT_GPIO | TEST_INIT_BOARD |
                               TEST_INIT_IRQ | TEST_INIT_OSAL));
    /* Bind the clock tree after SDK startup and before any parent HAL access. */
    if (!SR5E1_PortInit(CLOCK_UART3CLK, CLOCK_FDCANCLK, CLOCK_TIMCLK2))
    {
        return;
    }
    uart_protocol_init(UART_PORT_CONSOLE, 0U);
    system_rgb_pwm_init();
}

const canp_ops_t *hal_can(void)
{
    return &canp_can1_ops;
}

void hal_led_set(hal_led_t led, uint8_t brightness)
{
    static const system_led_channle_enum channels[] =
    {
        [HAL_LED_RED]   = SYSTEM_LED_RED,
        [HAL_LED_GREEN] = SYSTEM_LED_GREEN,
        [HAL_LED_BLUE]  = SYSTEM_LED_BLUE
    };
    if ((unsigned)led < sizeof(channels) / sizeof(channels[0]))
    {
        system_rgb_control(channels[led], brightness);
    }
}

uint32_t hal_console_read(uint8_t *buf, uint32_t len)
{
    return uart_protocol_read(UART_PORT_CONSOLE, buf, len, 0U);
}

void hal_board_info(char *buf, size_t size)
{
    /* 复位标志只读，保留故障现场。 */
    snprintf(buf, size, "SR5E1E3\r\nRCC FESR=0x%08lX DESR=0x%08lX\r\n",
             (unsigned long)RCC->FESR, (unsigned long)RCC->DESR);
}

void hal_reset(void)
{
    /* SR5E1_MCTK MCI_Reset_Motor 使用的功能复位请求值，避免看门狗锁存 FCCU 故障。 */
    __DSB();
    RCC->FSWRR = 0xF41B84D1UL;
    __DSB();
}

uint64_t hal_time_ms(void)
{
    /* 当前 1 kHz 配置直接返回节拍，避免 SPI 轮询中进行 64 位除法。 */
#if configTICK_RATE_HZ == 1000
    return osal_get_tick();
#else
    return osal_get_tick() * 1000ULL / configTICK_RATE_HZ;
#endif
}

void hal_delay_ms(uint32_t ms)
{
    osal_delay_millisec(ms);
}

int hal_net_io_init(void (*on_irq)(void))
{
    if (on_irq == NULL)
    {
        return -1;
    }

    gpio_set_pin_mode(BSP_NETWORK_RESET_PIN, GPIO_MODE_MODER_OUTPUT | GPIO_MODE_OTYPER_PUSHPULL |
                      GPIO_MODE_OSPEEDR_VERYHIGH | GPIO_MODE_PUPDR_FLOATING |
                      GPIO_MODE_IHYSTR_CMOS | GPIO_MODE_TRIGENR_IN_DISABLED |
                      GPIO_MODE_SAFESELR_DISABLED | GPIO_MODE_SAFEVALR_LOW);
    hal_net_reset(false);

    gpio_set_pin_mode(BSP_NETWORK_IRQ_PIN, GPIO_MODE_MODER_INPUT | GPIO_MODE_PUPDR_PULLUP |
                      GPIO_MODE_IHYSTR_CMOS | GPIO_MODE_TRIGENR_IN_ENABLED |
                      GPIO_MODE_SAFESELR_DISABLED | GPIO_MODE_SAFEVALR_LOW);
    exti_set_line(BSP_NETWORK_IRQ_LINE, EXTI_MODE_INTERRUPT, EXTI_TRIGGER_FALLING);
    exti_set_port(BSP_NETWORK_IRQ_LINE, BSP_NETWORK_IRQ_PORT);
    exti_set_irq(BSP_NETWORK_IRQ_LINE, BSP_NETWORK_IRQ_PRIORITY, on_irq);
    return 0;
}

void hal_net_reset(bool asserted)
{
    if (asserted)
    {
        gpio_clear_pin(BSP_NETWORK_RESET_PIN);
    }
    else
    {
        gpio_set_pin(BSP_NETWORK_RESET_PIN);
    }
}

bool hal_net_irq_level(void)
{
    return gpio_read_pin(BSP_NETWORK_IRQ_PIN) != 0U;
}
