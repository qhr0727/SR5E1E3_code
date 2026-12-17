/*
 * zf_device_lan8651.c
 *
 * LAN8651 10BASE-T1S MAC-PHY 驱动 (OPEN Alliance TC6 SPI 协议)
 * 控制事务 12 字节: [头4][写数据4/读dummy4][pad4]  MISO: [dummy4][回声头4][读数据4]
 * 数据事务 68 字节/块: MOSI [头4][payload64]  MISO [payload64][尾4]
 * 参照 weifengdq/embedded 开源实测驱动移植 寄存器序列含 AN1760 校准配置
 */

#include "zf_device_lan8651.h"

#include <string.h>
#include <stdio.h>
#include <exti.h>
#include <osal.h>

lan8651_dev_t lan8651_dev;

static const uint8_t lan8651_mac_default[6] = LAN8651_MAC_ADDR;

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     奇偶校验 TC6 头/尾 bit0 为 bits[31:1] 的奇校验
//-------------------------------------------------------------------------------------------------------------------
static uint32_t tc6_parity (uint32_t v)
{
    v >>= 1;
    v ^= v >> 16;
    v ^= v >> 8;
    v ^= v >> 4;
    v ^= v >> 2;
    v ^= v >> 1;
    return !(v & 1U);
}

static inline uint32_t bswap32 (uint32_t v)
{
    return __builtin_bswap32(v);
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     EXTI0 中断回调 IRQ 低有效 释放信号量通知网络任务
//-------------------------------------------------------------------------------------------------------------------
static void lan8651_irq_callback (void)
{
    BaseType_t woken = pdFALSE;

    if(NULL != lan8651_dev.irq_sem)
    {
        xSemaphoreGiveFromISR(lan8651_dev.irq_sem, &woken);
        portYIELD_FROM_ISR(woken);
    }
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     片选与 SPI 全双工传输 软件 CS
//-------------------------------------------------------------------------------------------------------------------
static void tc6_cs_delay (void)
{
    __NOP(); __NOP(); __NOP(); __NOP();
    __NOP(); __NOP(); __NOP(); __NOP();
}

static int spi_xfer (uint16_t len)
{
    gpio_clear_pin(LAN8651_CS_PIN);
    tc6_cs_delay();

    spi_transfer_8bit_array(LAN8651_SPI, lan8651_dev.tx_buf, lan8651_dev.rx_buf, len);

    tc6_cs_delay();
    gpio_set_pin(LAN8651_CS_PIN);
    tc6_cs_delay();
    return 0;
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     控制事务 单寄存器读/写 带.echo 校验
//-------------------------------------------------------------------------------------------------------------------
static int ctrl_transaction (uint8_t write, uint8_t mms, uint16_t addr, uint32_t *value)
{
    uint32_t hdr = 0;
    uint32_t hdr_be, data_be, echo_be, echo;

    hdr |= CTRL_HDR_AID;                                                        // 单寄存器 禁止地址自增
    hdr |= ((uint32_t)mms & 0x0F) << CTRL_HDR_MMS_SHIFT;
    hdr |= ((uint32_t)addr & 0xFFFF) << CTRL_HDR_ADDR_SHIFT;
    hdr |= (0U) << CTRL_HDR_LEN_SHIFT;                                          // len=0 表示 1 个寄存器
    if(write)
    {
        hdr |= CTRL_HDR_WR;
    }
    hdr |= tc6_parity(hdr);

    memset(lan8651_dev.tx_buf, 0, 12);
    memset(lan8651_dev.rx_buf, 0, 12);

    hdr_be = bswap32(hdr);
    memcpy(&lan8651_dev.tx_buf[0], &hdr_be, 4);
    if(write)
    {
        data_be = bswap32(*value);
        memcpy(&lan8651_dev.tx_buf[4], &data_be, 4);
    }

    if(0 != spi_xfer(12))
    {
        return -1;
    }

    memcpy(&echo_be, &lan8651_dev.rx_buf[4], 4);                                // 回声头
    echo = bswap32(echo_be);
    if((tc6_parity(echo) != (echo & 1U)) || (echo & (1U << 30)))                // 校验错或 HDRB
    {
        lan8651_dev.rx_errors ++;
        return -1;
    }

    if(!write)
    {
        memcpy(&data_be, &lan8651_dev.rx_buf[8], 4);
        *value = bswap32(data_be);
    }
    return 0;
}

int lan8651_read_reg (uint8_t mms, uint16_t addr, uint32_t *value)
{
    return ctrl_transaction(0, mms, addr, value);
}

int lan8651_write_reg (uint8_t mms, uint16_t addr, uint32_t value)
{
    return ctrl_transaction(1, mms, addr, &value);
}

static int set_reg_bits (uint8_t mms, uint16_t addr, uint32_t bits)
{
    uint32_t v = 0;

    if(0 != lan8651_read_reg(mms, addr, &v))
    {
        return -1;
    }
    return lan8651_write_reg(mms, addr, v | bits);
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     构造 TX 数据头
//-------------------------------------------------------------------------------------------------------------------
static uint32_t build_data_header (uint8_t dv, uint8_t sv, uint8_t swo, uint8_t ev, uint8_t ebo, uint8_t norx)
{
    uint32_t h = TX_HDR_DNC;

    if(dv)   h |= TX_HDR_DV;
    if(sv)   h |= TX_HDR_SV;
    if(ev)   h |= TX_HDR_EV;
    if(norx) h |= TX_HDR_NORX;
    h |= ((uint32_t)(swo & 0x0F)) << TX_HDR_SWO_SHIFT;
    h |= ((uint32_t)(ebo & 0x3F)) << TX_HDR_EBO_SHIFT;
    h |= tc6_parity(h);
    return h;
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     发送一帧以太网帧 (不含 FCS) 按 64 字节拆块
//-------------------------------------------------------------------------------------------------------------------
int lan8651_transmit (const uint8_t *frame, uint16_t len)
{
    uint16_t chunks, i;

    if((0 == len) || (len > LAN8651_MAX_FRAME_SIZE))
    {
        return -1;
    }
    chunks = (len + LAN8651_DATA_BLOCK_SIZE - 1) / LAN8651_DATA_BLOCK_SIZE;

    for(i = 0; i < chunks; i ++)
    {
        uint8_t is_first = (0 == i);
        uint8_t is_last  = (i == (chunks - 1));
        uint16_t offset = i * LAN8651_DATA_BLOCK_SIZE;
        uint16_t copy_len = is_last ? (len - offset) : LAN8651_DATA_BLOCK_SIZE;
        uint8_t ebo = is_last ? (uint8_t)((len - 1) % LAN8651_DATA_BLOCK_SIZE) : 0;
        uint32_t hdr = build_data_header(1, is_first, 0, is_last, ebo, 1);      // 发送块 NORX=1 不关心接收
        uint32_t hdr_be = bswap32(hdr);
        uint32_t ftr_be, ftr;

        memcpy(&lan8651_dev.tx_buf[0], &hdr_be, 4);
        memset(&lan8651_dev.tx_buf[4], 0, LAN8651_DATA_BLOCK_SIZE);
        memcpy(&lan8651_dev.tx_buf[4], frame + offset, copy_len);
        memset(lan8651_dev.rx_buf, 0, LAN8651_TX_BLOCK_SIZE);

        if(0 != spi_xfer(LAN8651_TX_BLOCK_SIZE))
        {
            return -1;
        }

        memcpy(&ftr_be, &lan8651_dev.rx_buf[LAN8651_DATA_BLOCK_SIZE], 4);
        ftr = bswap32(ftr_be);
        if(ftr & (RX_FTR_HDRB | RX_FTR_FD))                                     // 头错或帧被丢弃
        {
            lan8651_dev.rx_errors ++;
            return -1;
        }
    }
    lan8651_dev.tx_frames ++;
    return 0;
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     接收一帧 空块时钟出 RX 数据 支持同块双帧与跨块重组
//-------------------------------------------------------------------------------------------------------------------
int lan8651_receive (uint8_t *frame, uint16_t *len)
{
    /* 等到 EV 才交帧。空块可能出现在同一帧的两个有效块之间。 */
    uint16_t assembled = lan8651_dev.rx_frame_len;
    uint16_t budget = (LAN8651_MAX_FRAME_SIZE / LAN8651_DATA_BLOCK_SIZE) + 2U;

    *len = 0;
    lan8651_dev.rx_frame_len = 0;                                               // 出错时丢弃本帧，等待新的 SV

    while(budget --)
    {
        uint32_t hdr = build_data_header(0, 0, 0, 0, 0, 0);                     // 空块 DV=0 NORX=0
        uint32_t hdr_be = bswap32(hdr);
        uint32_t ftr_be, ftr;
        uint8_t dv, sv, ev, swo, sbo, ebo, two_frames, rba;
        uint16_t copy_offset, copy_len;

        memset(lan8651_dev.tx_buf, 0, LAN8651_TX_BLOCK_SIZE);
        memcpy(&lan8651_dev.tx_buf[0], &hdr_be, 4);
        memset(lan8651_dev.rx_buf, 0, LAN8651_TX_BLOCK_SIZE);

        if(0 != spi_xfer(LAN8651_TX_BLOCK_SIZE))
        {
            return -1;
        }

        memcpy(&ftr_be, &lan8651_dev.rx_buf[LAN8651_DATA_BLOCK_SIZE], 4);
        ftr = bswap32(ftr_be);
        if(tc6_parity(ftr) != (ftr & 1U))                                       // 尾校验错
        {
            lan8651_dev.rx_errors ++;
            return -1;
        }
        if(ftr & (RX_FTR_HDRB | RX_FTR_FD))
        {
            lan8651_dev.rx_errors ++;
            return -1;
        }

        dv = !!(ftr & RX_FTR_DV);
        sv = !!(ftr & RX_FTR_SV);
        ev = !!(ftr & RX_FTR_EV);
        rba = (uint8_t)((ftr & RX_FTR_RBA_MASK) >> RX_FTR_RBA_SHIFT);
        swo = (uint8_t)((ftr & RX_FTR_SWO_MASK) >> RX_FTR_SWO_SHIFT);
        sbo = sv ? (uint8_t)(swo * 4U) : 0U;
        ebo = ev ? (uint8_t)(((ftr & RX_FTR_EBO_MASK) >> RX_FTR_EBO_SHIFT) + 1U) : LAN8651_DATA_BLOCK_SIZE;
        two_frames = sv && ev && (ebo <= sbo);                                  // 前一帧的尾和后一帧的头在同一块

        if(!dv)
        {
            if(rba != 0)
            {
                continue;                                                       // 还有数据但本块无效 继续读
            }
            break;                                                              // 暂时无数据，保留未完成帧
        }

        if(sv && !two_frames && (assembled != 0))
        {
            lan8651_dev.rx_errors ++;                                           // 上一帧缺尾，从新帧起点恢复
            assembled = 0;
        }
        if((0 == assembled) && !sv)
        {
            continue;                                                           // 丢弃没有帧头的续块
        }
        if(two_frames && (0 == assembled))
        {
            assembled = (uint16_t)(LAN8651_DATA_BLOCK_SIZE - sbo);
            memcpy(lan8651_dev.rx_frame, &lan8651_dev.rx_buf[sbo], assembled);
            continue;
        }

        copy_offset = two_frames ? 0U : sbo;
        copy_len = (uint16_t)(ebo - copy_offset);
        if((assembled + copy_len) > LAN8651_MAX_FRAME_SIZE)
        {
            lan8651_dev.rx_errors ++;
            return -1;
        }
        memcpy(lan8651_dev.rx_frame + assembled, &lan8651_dev.rx_buf[copy_offset], copy_len);
        assembled += copy_len;

        if(ev)
        {
            memcpy(frame, lan8651_dev.rx_frame, assembled);
            *len = assembled;
            lan8651_dev.rx_frames ++;
            if(two_frames)
            {
                lan8651_dev.rx_frame_len = (uint16_t)(LAN8651_DATA_BLOCK_SIZE - sbo);
                memcpy(lan8651_dev.rx_frame, &lan8651_dev.rx_buf[sbo], lan8651_dev.rx_frame_len);
            }
            return 0;
        }
    }

    lan8651_dev.rx_frame_len = assembled;
    return -1;
}

uint8_t lan8651_rx_available (void)
{
    uint32_t bufsts = 0;

    if(0 != lan8651_read_reg(LAN8651_MMS_OA, OA_BUFSTS_REG, &bufsts))
    {
        return 0;
    }
    return (uint8_t)((bufsts & OA_BUFSTS_RBA_MASK) >> OA_BUFSTS_RBA_SHIFT);
}

int lan8651_wait_event (uint32_t timeout_ms)
{
    if(NULL == lan8651_dev.irq_sem)
    {
        return -1;
    }
    return (pdTRUE == xSemaphoreTake(lan8651_dev.irq_sem, pdMS_TO_TICKS(timeout_ms))) ? 0 : -1;
}

int lan8651_link_up (void)
{
    uint32_t v = 0;

    lan8651_read_reg(LAN8651_MMS_OA, PHY_BMSR_REG, &v);                         // link 位为锁存低 读两次
    if(0 != lan8651_read_reg(LAN8651_MMS_OA, PHY_BMSR_REG, &v))
    {
        return 0;
    }
    return (v & PHY_BMSR_LINK_STATUS) ? 1 : 0;
}

int lan8651_plca_synced (void)
{
    uint32_t v = 0;

    if(0 != lan8651_read_reg(LAN8651_MMS_PHY_VENDOR, PLCA_STS_REG, &v))
    {
        return 0;
    }
    return (v & PLCA_STS_PST) ? 1 : 0;
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     AN1760 间接读 (厂商寄存器 0x00D8/0x00DA/0x00D9)
//-------------------------------------------------------------------------------------------------------------------
static int indirect_read (uint8_t addr, uint8_t mask, uint8_t *val)
{
    uint32_t rv = 0;

    if(0 != lan8651_write_reg(LAN8651_MMS_PHY_VENDOR, 0x00D8, addr))   return -1;
    if(0 != lan8651_write_reg(LAN8651_MMS_PHY_VENDOR, 0x00DA, 0x02))   return -1;
    if(0 != lan8651_read_reg (LAN8651_MMS_PHY_VENDOR, 0x00D9, &rv))    return -1;
    *val = (uint8_t)(rv & mask);
    return 0;
}

static int read_reg16 (uint8_t mms, uint16_t addr, uint16_t *value)
{
    uint32_t raw = 0;

    if(0 != lan8651_read_reg(mms, addr, &raw))
    {
        return -1;
    }
    *value = (uint16_t)(raw & 0xFFFFU);
    return 0;
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     PLCA 配置 节点 ID / 总数 / TO 定时器 / 突发定时器
//-------------------------------------------------------------------------------------------------------------------
static int configure_plca (void)
{
#if LAN8651_PLCA_ENABLE
    uint32_t ctrl1 = ((uint32_t)LAN8651_PLCA_NODE_COUNT << PLCA_CTRL1_NCNT_SHIFT) |
                     ((uint32_t)LAN8651_PLCA_NODE_ID & PLCA_CTRL1_ID_MASK);

    if(0 != lan8651_write_reg(LAN8651_MMS_PHY_VENDOR, COL_DET_CTRL0_REG, COL_DET_CTRL0_PLCA))  return -1;
    if(0 != lan8651_write_reg(LAN8651_MMS_PHY_VENDOR, PLCA_TOTMR_REG, PLCA_TOTMR_DEFAULT))     return -1;
    if(0 != lan8651_write_reg(LAN8651_MMS_PHY_VENDOR, PLCA_BURST_REG, PLCA_BURST_DEFAULT))     return -1;
    if(0 != lan8651_write_reg(LAN8651_MMS_PHY_VENDOR, PLCA_CTRL1_REG, ctrl1))                  return -1;
    return lan8651_write_reg(LAN8651_MMS_PHY_VENDOR, PLCA_CTRL0_REG, PLCA_CTRL0_EN);
#else
    return lan8651_write_reg(LAN8651_MMS_PHY_VENDOR, PLCA_CTRL0_REG, 0);                       // 回退 CSMA/CD
#endif
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     AN1760 厂商默认配置 (含校准偏移计算) 寄存器表与实测驱动一致
//-------------------------------------------------------------------------------------------------------------------
static int default_config (void)
{
    uint8_t value1, value2;
    int8_t offset1, offset2;
    uint16_t value3, value4, value5, value6, value7;
    uint16_t cfgparam1, cfgparam2, cfgparam3, cfgparam4, cfgparam5;
    uint32_t i;

    if(0 != indirect_read(0x04, 0x1F, &value1))   return -1;
    offset1 = (value1 & 0x10) ? (int8_t)(value1 - 0x20) : (int8_t)value1;
    if(0 != indirect_read(0x08, 0x1F, &value2))   return -1;
    offset2 = (value2 & 0x10) ? (int8_t)(value2 - 0x20) : (int8_t)value2;

    if(0 != read_reg16(LAN8651_MMS_PHY_VENDOR, 0x0084, &value3))   return -1;
    if(0 != read_reg16(LAN8651_MMS_PHY_VENDOR, 0x008A, &value4))   return -1;
    if(0 != read_reg16(LAN8651_MMS_PHY_VENDOR, 0x00AD, &value5))   return -1;
    if(0 != read_reg16(LAN8651_MMS_PHY_VENDOR, 0x00AE, &value6))   return -1;
    if(0 != read_reg16(LAN8651_MMS_PHY_VENDOR, 0x00AF, &value7))   return -1;

    cfgparam1 = (uint16_t)((value3 & 0x000FU) |
                ((((uint16_t)(9 + offset1)) & 0x003FU) << 10) |
                ((((uint16_t)(14 + offset1)) & 0x003FU) << 4));
    cfgparam2 = (uint16_t)((value4 & 0x03FFU) |
                ((((uint16_t)(40 + offset2)) & 0x003FU) << 10));
    cfgparam3 = (uint16_t)((value5 & 0xC0C0U) |
                ((((uint16_t)(5 + offset1)) & 0x003FU) << 8) |
                (((uint16_t)(9 + offset1)) & 0x003FU));
    cfgparam4 = (uint16_t)((value6 & 0xC0C0U) |
                ((((uint16_t)(9 + offset1)) & 0x003FU) << 8) |
                (((uint16_t)(14 + offset1)) & 0x003FU));
    cfgparam5 = (uint16_t)((value7 & 0xC0C0U) |
                ((((uint16_t)(17 + offset1)) & 0x003FU) << 8) |
                (((uint16_t)(22 + offset1)) & 0x003FU));

    static const struct { uint8_t mms; uint16_t addr; uint32_t val; } cfg[] =
    {
        {0x4, 0x0091, 0x9660},
        {0x4, 0x0081, 0x00C0},
        {0x1, 0x0077, 0x0028},
        {0x4, 0x0043, 0x00FF},
        {0x4, 0x0044, 0xFFFF},
        {0x4, 0x0045, 0x0000},
        {0x4, 0x0053, 0x00FF},
        {0x4, 0x0054, 0xFFFF},
        {0x4, 0x0055, 0x0000},
        {0x4, 0x0040, 0x0002},
        {0x4, 0x0050, 0x0002},
        {0x4, 0x00D0, 0x5F21},
        {0x4, 0x0084, 0},      /* cfgparam1 运行时填 */
        {0x4, 0x008A, 0},      /* cfgparam2 运行时填 */
        {0x4, 0x00E9, 0x9E50},
        {0x4, 0x00F5, 0x1CF8},
        {0x4, 0x00F4, 0xC020},
        {0x4, 0x00F8, 0x9B00},
        {0x4, 0x00F9, 0x4E53},
        {0x4, 0x00AD, 0},      /* cfgparam3 运行时填 */
        {0x4, 0x00AE, 0},      /* cfgparam4 运行时填 */
        {0x4, 0x00AF, 0},      /* cfgparam5 运行时填 */
        {0x4, 0x00B0, 0x0103},
        {0x4, 0x00B1, 0x0910},
        {0x4, 0x00B2, 0x1D26},
        {0x4, 0x00B3, 0x002A},
        {0x4, 0x00B4, 0x0103},
        {0x4, 0x00B5, 0x070D},
        {0x4, 0x00B6, 0x1720},
        {0x4, 0x00B7, 0x0027},
        {0x4, 0x00B8, 0x0509},
        {0x4, 0x00B9, 0x0E13},
        {0x4, 0x00BA, 0x1C25},
        {0x4, 0x00BB, 0x002B},
    };

    for(i = 0; i < (sizeof(cfg) / sizeof(cfg[0])); i ++)
    {
        uint32_t val = cfg[i].val;
        switch(cfg[i].addr)
        {
            case 0x0084: val = cfgparam1; break;
            case 0x008A: val = cfgparam2; break;
            case 0x00AD: val = cfgparam3; break;
            case 0x00AE: val = cfgparam4; break;
            case 0x00AF: val = cfgparam5; break;
            default: break;
        }
        if(0 != lan8651_write_reg(cfg[i].mms, cfg[i].addr, val))
        {
            return -1;
        }
    }
    return 0;
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     设置 MAC 地址 SAB1/SAT1 旋转序(退避用) SAB2/SAT2 正常序(接收过滤)
//-------------------------------------------------------------------------------------------------------------------
static int lan8651_set_mac (const uint8_t mac[6])
{
    uint32_t sab1 = mac[2] | (mac[3] << 8) | (mac[4] << 16) | ((uint32_t)mac[5] << 24);
    uint32_t sat1 = mac[0] | (mac[1] << 8);
    uint32_t sab2 = mac[0] | (mac[1] << 8) | (mac[2] << 16) | ((uint32_t)mac[3] << 24);
    uint32_t sat2 = mac[4] | (mac[5] << 8);

    memcpy(lan8651_dev.mac_addr, mac, 6);
    if(0 != lan8651_write_reg(LAN8651_MMS_MAC, MAC_SAB1_REG, sab1))   return -1;
    if(0 != lan8651_write_reg(LAN8651_MMS_MAC, MAC_SAT1_REG, sat1))   return -1;
    if(0 != lan8651_write_reg(LAN8651_MMS_MAC, MAC_SAB2_REG, sab2))   return -1;
    return lan8651_write_reg(LAN8651_MMS_MAC, MAC_SAT2_REG, sat2);
}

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

    spi_config_init(LAN8651_SPI, SPI_MODE0, LAN8651_SPI_BAUD);                  // Mode0 MSB 15MHz
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     LAN8651 初始化 硬件复位-软复位-AN1760-PLCA-MAC-启动
// 返回参数     0 成功 -1 失败
// 备注信息     需在任务上下文调用 内部使用 osal 延时
//-------------------------------------------------------------------------------------------------------------------
int lan8651_init (void)
{
    uint32_t v = 0;
    uint32_t devid = 0;
    int i;

    memset(&lan8651_dev, 0, sizeof(lan8651_dev));
    lan8651_dev.irq_sem = xSemaphoreCreateBinary();
    if(NULL == lan8651_dev.irq_sem)
    {
        return -1;
    }

    lan8651_bsp_init();

    /* 硬件复位 */
    gpio_clear_pin(LAN8651_RST_PIN);
    osal_delay_millisec(10);
    gpio_set_pin(LAN8651_RST_PIN);
    osal_delay_millisec(50);

    /* 软件复位 */
    if(0 != lan8651_write_reg(LAN8651_MMS_OA, OA_RESET_REG, 0x01))
    {
        printf("[LAN8651] sw reset write failed\r\n");
        return -1;
    }
    for(i = 0; i < 20; i ++)
    {
        osal_delay_millisec(10);
        v = 0;
        lan8651_read_reg(LAN8651_MMS_OA, OA_RESET_REG, &v);
        if(0 == (v & 0x01))
        {
            break;
        }
    }
    for(i = 0; i < 20; i ++)                                                    // 等待 RESETC 并写清
    {
        osal_delay_millisec(10);
        v = 0;
        lan8651_read_reg(LAN8651_MMS_OA, OA_STATUS0_REG, &v);
        if(v & OA_STATUS0_RESETC)
        {
            lan8651_write_reg(LAN8651_MMS_OA, OA_STATUS0_REG, v);
            break;
        }
    }
    osal_delay_millisec(100);

    /* 芯片 ID 校验 */
    for(i = 0; i < 3; i ++)
    {
        if(0 == lan8651_read_reg(LAN8651_MMS_MISC, MISC_DEVID_REG, &devid))
        {
            break;
        }
        osal_delay_millisec(2);
    }
    printf("[LAN8651] DEVID=0x%08lX model=0x%04lX rev=%lu\r\n",
           (unsigned long)devid, (unsigned long)((devid >> 4) & 0xFFFF), (unsigned long)(devid & 0x0F));
    if((0 != devid) && (0x8650 != ((devid >> 4) & 0xFFFF)) && (0x8651 != ((devid >> 4) & 0xFFFF)))
    {
        printf("[LAN8651] unexpected model, continue\r\n");
    }

    /* AN1760 默认配置 + PLCA */
    if(0 != default_config())
    {
        printf("[LAN8651] AN1760 config failed\r\n");
        return -1;
    }
    if(0 != configure_plca())
    {
        printf("[LAN8651] PLCA config failed\r\n");
        return -1;
    }

    /* MAC 配置: 多播哈希 + 去 FCS + 半双工接收 */
    if(0 != set_reg_bits(LAN8651_MMS_MAC, MAC_NCFGR_REG,
                         MAC_NCFGR_MTIHEN | MAC_NCFGR_RFCS | MAC_NCFGR_EFRHD))
    {
        return -1;
    }

    /* OA CONFIG0: 同步 + 接收零对齐 + 64B 块 */
    if(0 != lan8651_write_reg(LAN8651_MMS_OA, OA_CONFIG0_REG,
                              OA_CONFIG0_SYNC | OA_CONFIG0_RFA_ZARFE | OA_CONFIG0_BPS_64))
    {
        return -1;
    }

    /* MAC 地址 + 启动收发 */
    if(0 != lan8651_set_mac(lan8651_mac_default))
    {
        return -1;
    }
    if(0 != set_reg_bits(LAN8651_MMS_MAC, MAC_NCR_REG, MAC_NCR_TXEN | MAC_NCR_RXEN))
    {
        return -1;
    }
    lan8651_read_reg(LAN8651_MMS_MAC, MAC_NCR_REG, &v);
    if((v & (MAC_NCR_TXEN | MAC_NCR_RXEN)) != (MAC_NCR_TXEN | MAC_NCR_RXEN))
    {
        if(0 != lan8651_write_reg(LAN8651_MMS_MAC, MAC_NCR_REG, MAC_NCR_TXEN | MAC_NCR_RXEN))
        {
            return -1;
        }
    }

#if LAN8651_PLCA_ENABLE
    printf("[LAN8651] init ok, PLCA id=%d count=%d\r\n", LAN8651_PLCA_NODE_ID, LAN8651_PLCA_NODE_COUNT);
#else
    printf("[LAN8651] init ok, CSMA/CD mode\r\n");
#endif
    return 0;
}