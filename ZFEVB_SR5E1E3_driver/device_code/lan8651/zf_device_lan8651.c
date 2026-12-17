/*
 * zf_device_lan8651.c
 *
 * LAN8651 10BASE-T1S MAC-PHY 器件驱动
 * TC6 事务/帧拆块重组/官方默认配置(含 AN1760 校准)全部由 libtc6 承担
 * 本文件只做: 板级 BSP + 硬件复位 + 初始化对接 + 诊断寄存器访问
 */

#include "zf_device_lan8651.h"

#include <string.h>
#include <stdio.h>

#include <config.h>
#include <gpio.h>
#include <exti.h>
#include <osal.h>

#include "spi_protocol.h"
#include "oa_tc6_port.h"

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     EXTI0 中断回调 IRQ 低有效 通知协议层泵服务
//-------------------------------------------------------------------------------------------------------------------
static void lan8651_irq_callback (void)
{
    oa_tc6_irq_notify();
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     SPI 总线操作注入 libtc6 软件 CS + 阻塞全双工
//-------------------------------------------------------------------------------------------------------------------
static void tc6_cs_delay (void)
{
    __NOP(); __NOP(); __NOP(); __NOP();
    __NOP(); __NOP(); __NOP(); __NOP();
}

static int lan8651_spi_xfer (uint8_t *tx, uint8_t *rx, uint16_t len)
{
    gpio_clear_pin(LAN8651_CS_PIN);
    tc6_cs_delay();

    spi_protocol_transfer_8bit_array(LAN8651_SPI, tx, rx, len);

    tc6_cs_delay();
    gpio_set_pin(LAN8651_CS_PIN);
    tc6_cs_delay();
    return 0;
}

static void lan8651_delay_ms (uint32_t ms)
{
    osal_delay_millisec(ms);
}

static bool lan8651_irq_level (void)
{
    return gpio_read_pin(LAN8651_IRQ_PIN) != 0U;
}

static const oa_tc6_spi_ops_t lan8651_spi_ops =
{
    .spi_xfer = lan8651_spi_xfer,
    .delay_ms = lan8651_delay_ms,
    .irq_level = lan8651_irq_level,
};

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     BSP 初始化 引脚复用 / EXTI / SPI  (PG6 原为 LCD_RST 这里改 SPI4_MISO)
//-------------------------------------------------------------------------------------------------------------------
static void lan8651_bsp_init (void)
{
    gpio_set_pin_mode(LAN8651_CS_PIN,  GPIO_MODE_MODER_OUTPUT | GPIO_MODE_OTYPER_PUSHPULL |
                      GPIO_MODE_OSPEEDR_VERYHIGH | GPIO_MODE_PUPDR_FLOATING |
                      GPIO_MODE_IHYSTR_CMOS | GPIO_MODE_TRIGENR_IN_DISABLED |
                      GPIO_MODE_SAFESELR_DISABLED | GPIO_MODE_SAFEVALR_LOW);
    gpio_set_pin(LAN8651_CS_PIN);

    gpio_set_pin_mode(LAN8651_RST_PIN, GPIO_MODE_MODER_OUTPUT | GPIO_MODE_OTYPER_PUSHPULL |
                      GPIO_MODE_OSPEEDR_VERYHIGH | GPIO_MODE_PUPDR_FLOATING |
                      GPIO_MODE_IHYSTR_CMOS | GPIO_MODE_TRIGENR_IN_DISABLED |
                      GPIO_MODE_SAFESELR_DISABLED | GPIO_MODE_SAFEVALR_LOW);
    gpio_set_pin(LAN8651_RST_PIN);

    gpio_set_pin_mode(LAN8651_MISO_PIN, GPIO_MODE_MODER_ALTERNATE | GPIO_MODE_OTYPER_PUSHPULL |
                      GPIO_MODE_OSPEEDR_VERYHIGH | GPIO_MODE_PUPDR_FLOATING |
                      GPIO_MODE_AFR(5U) | GPIO_MODE_IHYSTR_CMOS |
                      GPIO_MODE_TRIGENR_IN_ENABLED | GPIO_MODE_SAFESELR_DISABLED |
                      GPIO_MODE_SAFEVALR_LOW);

    gpio_set_pin_mode(LAN8651_IRQ_PIN, GPIO_MODE_MODER_INPUT | GPIO_MODE_PUPDR_PULLUP |
                      GPIO_MODE_IHYSTR_CMOS | GPIO_MODE_TRIGENR_IN_ENABLED |
                      GPIO_MODE_SAFESELR_DISABLED | GPIO_MODE_SAFEVALR_LOW);

    exti_set_line(EXTI_LINE_0, EXTI_MODE_INTERRUPT, EXTI_TRIGGER_FALLING);      // IRQ 低有效 下降沿
    exti_set_port(EXTI_LINE_0, GPIO_PORT_I);
    exti_set_irq(EXTI_LINE_0, LAN8651_IRQ_PRIORITY, lan8651_irq_callback);

    spi_protocol_init(LAN8651_SPI, SPI_MODE0, LAN8651_SPI_BAUD);                // Mode0 MSB 15MHz
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     LAN8651 初始化 硬件复位 + libtc6 官方序列(软复位/ID/校准/MAC/PLCA/收发)
// 返回参数     0 成功 -1 失败
// 备注信息     需在任务上下文调用 内部使用 osal 延时
//-------------------------------------------------------------------------------------------------------------------
int lan8651_init (const uint8_t mac[6], uint8_t plca_enable, uint8_t node_id, uint8_t node_count)
{
    uint32_t devid = 0;
    int attempt;

    lan8651_bsp_init();

    /* 硬件复位 */
    gpio_clear_pin(LAN8651_RST_PIN);
    osal_delay_millisec(10);
    gpio_set_pin(LAN8651_RST_PIN);
    osal_delay_millisec(100);

    if(0 != oa_tc6_port_init(&lan8651_spi_ops))
    {
        return -1;
    }

    /* 官方初始化同步完成 失败重试 (软复位后芯片就绪需要时间) */
    for(attempt = 1; attempt <= 5; attempt ++)
    {
        if(0 == oa_tc6_regs_init(mac, plca_enable, node_id, node_count))
        {
            break;
        }
        printf("[LAN8651] libtc6 init failed (attempt %d)\r\n", attempt);
        osal_delay_millisec(100);
    }
    if(attempt > 5)
    {
        return -1;
    }

    if(0 == oa_tc6_read_reg(((uint32_t)LAN8651_MMS_MISC << 16) | MISC_DEVID_REG, &devid))
    {
        printf("[LAN8651] DEVID=0x%08lX model=0x%04lX rev=%lu\r\n",
               (unsigned long)devid, (unsigned long)((devid >> 4) & 0xFFFF), (unsigned long)(devid & 0x0F));
    }

    if(plca_enable)
    {
        printf("[LAN8651] init ok (libtc6), PLCA id=%d count=%d\r\n", node_id, node_count);
    }
    else
    {
        printf("[LAN8651] init ok (libtc6), CSMA/CD mode\r\n");
    }
    return 0;
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     帧收发与事件等待 转调协议层
//-------------------------------------------------------------------------------------------------------------------
int lan8651_transmit (const uint8_t *frame, uint16_t len)
{
    return oa_tc6_transmit(frame, len);
}

int lan8651_receive (uint8_t *frame, uint16_t *len)
{
    return oa_tc6_receive(frame, len);
}

int lan8651_wait_event (uint32_t timeout_ms)
{
    return oa_tc6_wait_event(timeout_ms);
}

int lan8651_link_up (void)
{
    uint32_t v = 0;

    oa_tc6_read_reg(PHY_BMSR_REG, &v);                                        // link 位为锁存低 读两次
    if(0 != oa_tc6_read_reg(PHY_BMSR_REG, &v))
    {
        return 0;
    }
    return (v & PHY_BMSR_LINK_STATUS) ? 1 : 0;
}

int lan8651_plca_synced (void)
{
    uint32_t v = 0;

    if(0 != oa_tc6_read_reg(((uint32_t)LAN8651_MMS_PHY_VENDOR << 16) | PLCA_STS_REG, &v))
    {
        return 0;
    }
    return (v & PLCA_STS_PST) ? 1 : 0;
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     诊断寄存器访问 地址编码 (MMS<<16)|addr 与 libtc6 一致
//-------------------------------------------------------------------------------------------------------------------
int lan8651_read_reg (uint8_t mms, uint16_t addr, uint32_t *value)
{
    return oa_tc6_read_reg(((uint32_t)mms << 16) | addr, value);
}

int lan8651_write_reg (uint8_t mms, uint16_t addr, uint32_t value)
{
    return oa_tc6_write_reg(((uint32_t)mms << 16) | addr, value);
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     运行时改 MAC SAB1/SAT1 旋转序(退避用) SAB2/SAT2 正常序(接收过滤)
//-------------------------------------------------------------------------------------------------------------------
int lan8651_set_mac (const uint8_t mac[6])
{
    uint32_t sab1 = mac[2] | (mac[3] << 8) | (mac[4] << 16) | ((uint32_t)mac[5] << 24);
    uint32_t sat1 = mac[0] | (mac[1] << 8);
    uint32_t sab2 = mac[0] | (mac[1] << 8) | (mac[2] << 16) | ((uint32_t)mac[3] << 24);
    uint32_t sat2 = mac[4] | (mac[5] << 8);

    if(0 != oa_tc6_write_reg(0x00010022, sab1))   return -1;
    if(0 != oa_tc6_write_reg(0x00010023, sat1))   return -1;
    if(0 != oa_tc6_write_reg(0x00010024, sab2))   return -1;
    return oa_tc6_write_reg(0x00010025, sat2);
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     运行时切换 PLCA/CSMA 经 tc6-regs 状态机 泵服务使其生效
//-------------------------------------------------------------------------------------------------------------------
int lan8651_set_plca (uint8_t enable, uint8_t node_id, uint8_t node_count)
{
    if(!TC6Regs_SetPlca(oa_tc6_instance(), enable ? true : false, node_id, node_count))
    {
        return -1;
    }
    oa_tc6_service();
    osal_delay_millisec(5);
    oa_tc6_service();
    return 0;
}
