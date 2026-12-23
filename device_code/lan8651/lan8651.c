/*
 * lan8651.c
 *
 * LAN8651 10BASE-T1S MAC-PHY 器件驱动
 * TC6 事务/帧拆块重组/官方默认配置(含 AN1760 校准)全部由 libtc6 承担
 * 通过网络端点完成硬件复位、事件通知、初始化和诊断寄存器访问。
 */

#include "lan8651.h"

#include <stdio.h>

#include "hal_board.h"
#include "landtower_hal_spi.h"
#include "oa_tc6_port.h"

static hal_spi_t *lan8651_spi;

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     向 libtc6 提供同步全双工传输，一次调用对应一次片选
//-------------------------------------------------------------------------------------------------------------------
static int lan8651_spi_xfer (uint8_t *tx, uint8_t *rx, uint16_t len)
{
    size_t transferred;
    return hal_spi_transfer(lan8651_spi, tx, rx, len,
                            pdMS_TO_TICKS(LAN8651_SPI_TIMEOUT_MS), &transferred);
}

static const oa_tc6_spi_ops_t lan8651_spi_ops =
{
    .spi_xfer = lan8651_spi_xfer,
    .delay_ms = hal_delay_ms,
    .irq_level = hal_net_irq_level,
};

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     LAN8651 初始化 硬件复位 + libtc6 官方序列(软复位/ID/校准/MAC/PLCA/收发)
// 返回参数     0 成功 -1 失败
// 备注信息     需在任务上下文调用
//-------------------------------------------------------------------------------------------------------------------
int lan8651_init (const uint8_t mac[6], uint8_t plca_enable, uint8_t node_id, uint8_t node_count)
{
    uint32_t devid = 0;
    int attempt;
    const hal_spi_config_t spi_config =
    {
        .mode = HAL_SPI_MODE_0,
        .role = HAL_SPI_ROLE_MASTER,
        .data_width = 8,
        .max_hz = LAN8651_SPI_MAX_HZ,
        .backend = HAL_SPI_BACKEND_AUTO,
        .dummy_data = 0x00U,
        .allow_sck_gap = true
    };

    if(NULL == mac) { return -1; }
    if(NULL == lan8651_spi)
    {
        hal_spi_t *spi;
        if((HAL_SPI_OK != hal_spi_open(HAL_SPI_PLATFORM_NETWORK, &spi)) ||
           (HAL_SPI_OK != hal_spi_init(spi, &spi_config)))
        {
            return -1;
        }
        lan8651_spi = spi;
    }

    /* 先建好中断信号量再使能 IRQ，回调只通知任务。 */
    if((0 != oa_tc6_port_init(&lan8651_spi_ops)) ||
       (0 != hal_net_io_init(oa_tc6_irq_notify)))
    {
        return -1;
    }

    hal_net_reset(true);
    hal_delay_ms(10U);
    hal_net_reset(false);
    hal_delay_ms(100U);

    /* 官方初始化同步完成 失败重试 (软复位后芯片就绪需要时间) */
    for(attempt = 1; attempt <= 5; attempt ++)
    {
        if(0 == oa_tc6_regs_init(mac, plca_enable, node_id, node_count))
        {
            break;
        }
        printf("[LAN8651] libtc6 init failed (attempt %d)\r\n", attempt);
        hal_delay_ms(100U);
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
    hal_delay_ms(5U);
    oa_tc6_service();
    return 0;
}
