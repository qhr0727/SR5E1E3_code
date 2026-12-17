/*
 * zf_device_lan8651.h
 *
 * LAN8651 10BASE-T1S MAC-PHY 驱动 (OPEN Alliance TC6 SPI 协议)
 * 硬件连接 (ZFEVB-SR5E1E3):
 *   SCK  -> PG5 / SPI4_SCK      MISO -> PG6 / SPI4_MISO
 *   MOSI -> PG7 / SPI4_MOSI     CS   -> PG8 (软件片选 低有效)
 *   RST  -> PI1 (输出 低复位)   IRQ  -> PI0 / EXTI0 (低有效)
 * 参照 weifengdq/embedded 开源实测驱动与 OA TC6 V1.1 规范移植
 */

#ifndef DEVICE_CODE_ZF_DEVICE_LAN8651_H_
#define DEVICE_CODE_ZF_DEVICE_LAN8651_H_

#include "spi_config.h"

#include "FreeRTOS.h"
#include "semphr.h"

/*------------------------------------------------------------------*/
/* 用户配置                                                          */
/*------------------------------------------------------------------*/
#define LAN8651_SPI                 (&DRV_SPI4)                             // 使用的 SPI 实例
#define LAN8651_SPI_BAUD            SPI_BAUD_DIV4                           // SPI 内核时钟 60MHz / 4 = 15MHz

#define LAN8651_CS_PIN              gpio_iopack(GPIO_PORT_G, GPIO_PIN_8)    // 软件片选
#define LAN8651_RST_PIN             gpio_iopack(GPIO_PORT_I, GPIO_PIN_1)    // 硬件复位
#define LAN8651_IRQ_PIN             gpio_iopack(GPIO_PORT_I, GPIO_PIN_0)    // 中断输入 EXTI0
#define LAN8651_MISO_PIN            gpio_iopack(GPIO_PORT_G, GPIO_PIN_6)    // 运行时改复用为 SPI4_MISO
#define LAN8651_IRQ_PRIORITY        IRQ_PRIORITY_6                          // >=4 才允许调用 FromISR API

#define LAN8651_PLCA_ENABLE         0                                       // 0=CSMA/CD 1=PLCA 必须与对端适配器模式一致
                                                                              // 实测适配器默认 Mode=CSMA/CD 故默认 0
                                                                              // 若适配器改 PLCA 协调器(Id=0) 则设 1 或运行时 plca on 1 8
#define LAN8651_PLCA_NODE_ID        1                                       // 本节点 ID 协调器为 0 全网唯一
#define LAN8651_PLCA_NODE_COUNT     8                                       // 网段节点总数 需与协调器一致

#define LAN8651_MAC_ADDR            {0x02, 0x00, 0x00, 0x00, 0x00, 0x01}    // 本地管理 MAC 地址

/*------------------------------------------------------------------*/
/* Memory Map Selector (MMS)                                         */
/*------------------------------------------------------------------*/
#define LAN8651_MMS_OA              0x00                                    // OPEN Alliance 标准寄存器
#define LAN8651_MMS_MAC             0x01                                    // MAC 寄存器
#define LAN8651_MMS_PHY_PCS         0x02                                    // PCS (MMD3)
#define LAN8651_MMS_PHY_PMA         0x03                                    // PMA/PMD (MMD1)
#define LAN8651_MMS_PHY_VENDOR      0x04                                    // 厂商寄存器 / PLCA (MMD31)
#define LAN8651_MMS_MISC            0x0A                                    // 杂项 (DEVID)

/*------------------------------------------------------------------*/
/* OA 寄存器 (MMS=0)                                                 */
/*------------------------------------------------------------------*/
#define OA_ID_REG                   0x0000
#define OA_PHYID_REG                0x0001
#define OA_RESET_REG                0x0003
#define OA_CONFIG0_REG              0x0004
#define OA_STATUS0_REG              0x0008
#define OA_STATUS1_REG              0x0009
#define OA_BUFSTS_REG               0x000B
#define OA_IMASK0_REG               0x000C
#define OA_IMASK1_REG               0x000D

#define OA_CONFIG0_SYNC             (1U << 15)                              // 配置同步标志
#define OA_CONFIG0_RFA_ZARFE        (1U << 12)                              // 接收帧零对齐 (LAN865x 勘误要求)
#define OA_CONFIG0_RFA_CSARFE       (1U << 13)                              // 跨块对齐接收
#define OA_CONFIG0_PROTE            (1U << 5)                               // 保护位
#define OA_CONFIG0_BPS_64           (0x06U << 0)                            // 数据块 payload 64 字节

#define OA_STATUS0_RESETC           (1U << 6)                               // 复位完成

#define OA_BUFSTS_TXC_MASK          0x0000FF00U                             // 发送信用
#define OA_BUFSTS_TXC_SHIFT         8
#define OA_BUFSTS_RBA_MASK          0x000000FFU                             // 待读接收块数
#define OA_BUFSTS_RBA_SHIFT         0

#define OA_PHY_REG_OFFSET           0xFF00                                  // PHY C22 间接访问基址
#define PHY_BMCR_REG                (OA_PHY_REG_OFFSET | 0x0000U)
#define PHY_BMSR_REG                (OA_PHY_REG_OFFSET | 0x0001U)
#define PHY_ID1_REG                 (OA_PHY_REG_OFFSET | 0x0002U)
#define PHY_ID2_REG                 (OA_PHY_REG_OFFSET | 0x0003U)

#define PHY_BMCR_RESET              0x8000U
#define PHY_BMSR_LINK_STATUS        0x0004U

/*------------------------------------------------------------------*/
/* MAC 寄存器 (MMS=1)                                                */
/*------------------------------------------------------------------*/
#define MAC_NCR_REG                 0x0000                                  // 网络控制
#define MAC_NCFGR_REG               0x0001                                  // 网络配置
#define MAC_NSR_REG                 0x0002                                  // 网络状态
#define MAC_TSR_REG                 0x0005                                  // 发送状态
#define MAC_RSR_REG                 0x0008                                  // 接收状态
#define MAC_HRB_REG                 0x0020                                  // 哈希底
#define MAC_HRT_REG                 0x0021                                  // 哈希顶
#define MAC_SAB1_REG                0x0022                                  // 地址 1 底 (旋转序 用于退避)
#define MAC_SAT1_REG                0x0023                                  // 地址 1 顶
#define MAC_SAB2_REG                0x0024                                  // 地址 2 底 (用于接收过滤)
#define MAC_SAT2_REG                0x0025                                  // 地址 2 顶
#define MAC_TISUBN_REG              0x0077                                  // TSU 定时器增量

#define MAC_NCR_TXEN                (1U << 3)
#define MAC_NCR_RXEN                (1U << 2)

#define MAC_NCFGR_MTIHEN            (1U << 6)                               // 多播哈希使能
#define MAC_NCFGR_MAXFS             (1U << 8)                               // 最大帧长
#define MAC_NCFGR_RFCS              (1U << 17)                              // 接收去除 FCS
#define MAC_NCFGR_CAF               (1U << 4)                               // 混杂模式
#define MAC_NCFGR_EFRHD             (1U << 25)                              // 半双工下接收帧 (T1S 必需)

/*------------------------------------------------------------------*/
/* PLCA 寄存器 (MMS=4)                                               */
/*------------------------------------------------------------------*/
#define PLCA_CTRL0_REG              0xCA01
#define PLCA_CTRL1_REG              0xCA02
#define PLCA_STS_REG                0xCA03
#define PLCA_TOTMR_REG              0xCA04
#define PLCA_BURST_REG              0xCA05
#define COL_DET_CTRL0_REG           0x0087

#define PLCA_CTRL0_EN               0x8000U
#define PLCA_CTRL1_NCNT_SHIFT       8U
#define PLCA_CTRL1_ID_MASK          0x00FFU
#define PLCA_STS_PST                0x8000U                                 // PLCA 状态 (收到 beacon)
#define COL_DET_CTRL0_PLCA          0x0083U

#define PLCA_TOTMR_DEFAULT          0x0020U                                 // TO 定时器 与协调器一致
#define PLCA_BURST_DEFAULT          0x0080U                                 // 突发定时器

/*------------------------------------------------------------------*/
/* MISC 寄存器 (MMS=0xA)                                             */
/*------------------------------------------------------------------*/
#define MISC_DEVID_REG              0x0094

/*------------------------------------------------------------------*/
/* TC6 数据块常量                                                    */
/*------------------------------------------------------------------*/
#define LAN8651_DATA_BLOCK_SIZE     64
#define LAN8651_HEADER_SIZE         4
#define LAN8651_FOOTER_SIZE         4
#define LAN8651_TX_BLOCK_SIZE       (LAN8651_HEADER_SIZE + LAN8651_DATA_BLOCK_SIZE)
#define LAN8651_CTRL_DUMMY_OFFSET   4
#define LAN8651_MAX_FRAME_SIZE      1536

/*------------------------------------------------------------------*/
/* TX 数据头 / RX 数据尾 / 控制头 位域                                */
/*------------------------------------------------------------------*/
#define TX_HDR_DNC                  (1U << 31)
#define TX_HDR_SEQ                  (1U << 30)
#define TX_HDR_NORX                 (1U << 29)
#define TX_HDR_DV                   (1U << 21)
#define TX_HDR_SV                   (1U << 20)
#define TX_HDR_SWO_SHIFT            16
#define TX_HDR_EV                   (1U << 14)
#define TX_HDR_EBO_SHIFT            8
#define TX_HDR_EBO_MASK             (0x3FU << TX_HDR_EBO_SHIFT)

#define RX_FTR_EXST                 (1U << 31)
#define RX_FTR_HDRB                 (1U << 30)
#define RX_FTR_SYNC                 (1U << 29)
#define RX_FTR_RBA_SHIFT            24
#define RX_FTR_RBA_MASK             (0x1FU << RX_FTR_RBA_SHIFT)
#define RX_FTR_DV                   (1U << 21)
#define RX_FTR_SV                   (1U << 20)
#define RX_FTR_SWO_SHIFT            16
#define RX_FTR_SWO_MASK             (0x0FU << RX_FTR_SWO_SHIFT)
#define RX_FTR_FD                   (1U << 15)
#define RX_FTR_EV                   (1U << 14)
#define RX_FTR_EBO_SHIFT            8
#define RX_FTR_EBO_MASK             (0x3FU << RX_FTR_EBO_SHIFT)
#define RX_FTR_TXC_SHIFT            1
#define RX_FTR_TXC_MASK             (0x1FU << RX_FTR_TXC_SHIFT)

#define CTRL_HDR_WR                 (1U << 29)
#define CTRL_HDR_AID                (1U << 28)                              // 单寄存器访问禁止地址自增
#define CTRL_HDR_MMS_SHIFT          24
#define CTRL_HDR_ADDR_SHIFT         8
#define CTRL_HDR_LEN_SHIFT          1

/*------------------------------------------------------------------*/
/* 驱动状态                                                          */
/*------------------------------------------------------------------*/
typedef struct
{
    uint8_t             mac_addr[6];
    SemaphoreHandle_t   irq_sem;                                            // IRQ _EXTI 释放的二值信号量
    uint8_t             tx_buf[LAN8651_TX_BLOCK_SIZE + LAN8651_CTRL_DUMMY_OFFSET];
    uint8_t             rx_buf[LAN8651_TX_BLOCK_SIZE + LAN8651_CTRL_DUMMY_OFFSET];
    uint8_t             rx_frame[LAN8651_MAX_FRAME_SIZE];                   // 帧重组缓冲
    uint16_t            rx_frame_len;                                      // 等待帧尾的已接收字节数
    uint32_t            tx_frames;                                          // 统计计数
    uint32_t            rx_frames;
    uint32_t            rx_errors;
} lan8651_dev_t;

extern lan8651_dev_t lan8651_dev;

/*------------------------------------------------------------------*/
/* API                                                               */
/*------------------------------------------------------------------*/
int  lan8651_init          (void);                                          // 复位 + AN1760 配置 + PLCA + MAC 启动 0 成功
int  lan8651_transmit      (const uint8_t *frame, uint16_t len);            // 发送一帧 (不含 FCS) 0 成功
int  lan8651_receive       (uint8_t *frame, uint16_t *len);                 // 接收一帧 0 成功 -1 无帧
uint8_t lan8651_rx_available (void);                                        // BUFSTS 中待读块数
int  lan8651_wait_event    (uint32_t timeout_ms);                           // 等待 IRQ 信号量 0 等到
int  lan8651_link_up       (void);                                          // PHY 链路状态 1 up
int  lan8651_plca_synced   (void);                                          // PLCA 是否收到 beacon 1 是
int  lan8651_read_reg      (uint8_t mms, uint16_t addr, uint32_t *value);   // 控制事务读寄存器
int  lan8651_write_reg     (uint8_t mms, uint16_t addr, uint32_t value);    // 控制事务写寄存器

#endif /* DEVICE_CODE_ZF_DEVICE_LAN8651_H_ */