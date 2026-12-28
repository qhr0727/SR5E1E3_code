/** @file motor_exti_config.c  保留原有电机保护入口，沿用板表中的两个上升沿输入。 */
#include "motor_exti_config.h"

#include <stddef.h>
#include "gpio_driver.h"

enum { MOTOR1_BREAK_CHANNEL = 2U, MOTOR2_BREAK_CHANNEL = 3U };

static Gpio_Callback volatile s_motor1;
static Gpio_Callback volatile s_motor2;
static bool s_bound1;
static bool s_bound2;

static void Motor1Break(void)
{
    Gpio_Callback callback = s_motor1;
    if (callback != NULL) { callback(); }
}

static void Motor2Break(void)
{
    Gpio_Callback callback = s_motor2;
    if (callback != NULL) { callback(); }
}

void motor_exti_set_callback(void (*callback1)(void), void (*callback2)(void))
{
    s_motor1 = callback1;
    s_motor2 = callback2;
}

static void SetInterrupt(uint16_t channel, bool enabled)
{
    if (enabled) { (void)Gpio_EnableInterrupt(channel); }
    else { (void)Gpio_DisableInterrupt(channel); }
}

void motor_exti_interrupt_mode(uint8_t state)
{
    if (s_bound1) { SetInterrupt(MOTOR1_BREAK_CHANNEL, state != 0U); }
    if (s_bound2) { SetInterrupt(MOTOR2_BREAK_CHANNEL, state != 0U); }
}

void motor_exti_init(void)
{
    /* 两路独立绑定。只恢复本模块已取得的通道，占用冲突时不操作其他模块的中断。 */
    if (s_bound1) { SetInterrupt(MOTOR1_BREAK_CHANNEL, true); }
    else { s_bound1 = Gpio_InitHardware(MOTOR1_BREAK_CHANNEL, Motor1Break) == GPIO_OK; }
    if (s_bound2) { SetInterrupt(MOTOR2_BREAK_CHANNEL, true); }
    else { s_bound2 = Gpio_InitHardware(MOTOR2_BREAK_CHANNEL, Motor2Break) == GPIO_OK; }
}
