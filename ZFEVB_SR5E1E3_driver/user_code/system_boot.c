/*
 * system_boot.c
 *
 * 暖复位安全启动补丁: 覆盖 crt0 的弱符号 __early_init (在 main/clock_init 之前执行)
 * SR5E1 的 SYSRESETREQ 等软复位不复位 RCC/PLL 暖复位后 PLL 仍在运行
 * clock_init 重入重写分频寄存器会失锁并死等 LOCK 标志 导致整机挂死
 * 这里在时钟初始化前先把系统时钟切回 IRCOSC 并关闭 PLL 使任何复位源都从干净状态启动
 */

#include <platform.h>
#include <clock.h>

#define BOOT_WAIT_LOOPS   1000000U                                              // 有界等待 防止新增挂死点

void __early_init (void)
{
    volatile uint32_t i;

    /* 等 IRCOSC 就绪 (上电/暖复位默认时钟源) */
    for(i = 0; (i < BOOT_WAIT_LOOPS) && (0U == (RCC->CR & RCC_CR_IRCOSCRDY)); i ++)
    {
    }

    /* 系统时钟切回 IRCOSC 避免关 PLL 时内核失钟 */
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW_Msk) | CLOCK_SW_IRCOSC;
    for(i = 0; (i < BOOT_WAIT_LOOPS) &&
               ((RCC->CFGR & RCC_CFGR_SWS_Msk) != (CLOCK_SW_IRCOSC << 3)); i ++)
    {
    }
    if((RCC->CFGR & RCC_CFGR_SWS_Msk) != (CLOCK_SW_IRCOSC << 3))
    {
        return;                                                                 // 切换未确认 不动 PLL 交由 clock_init 处理
    }

    /* 关闭 PLL0/PLL1 并等失锁 使 clock_init 从 PLL 关闭状态重新配置 */
    RCC->CR &= ~(RCC_CR_PLL0ON | RCC_CR_PLL1ON);
    for(i = 0; (i < BOOT_WAIT_LOOPS) &&
               (0U != (RCC->CR & (RCC_CR_PLL0LOCK | RCC_CR_PLL1LOCK))); i ++)
    {
    }
}