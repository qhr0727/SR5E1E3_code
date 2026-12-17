/*
 * lan8651.h
 *
 * LAN8651 10BASE-T1S MAC-PHY 器件驱动
 * 数据和控制事务由本目录下的 Microchip libtc6 处理。
 * 网络 SPI 端点、复位和中断信号由板级驱动提供。
 */

#ifndef DEVICE_CODE_LAN8651_LAN8651_H_
#define DEVICE_CODE_LAN8651_LAN8651_H_

#include <stdint.h>

/*------------------------------------------------------------------*/
/* 用户配置 (板级默认值 调用处经 t1s_config_t 传入实际参数)           */
/*------------------------------------------------------------------*/
#define LAN8651_SPI_MAX_HZ          15000000U
#define LAN8651_SPI_TIMEOUT_MS      20U                                     // 每次 TC6 总线事务

#define LAN8651_PLCA_ENABLE         0                                       // 0=CSMA/CD 1=PLCA 必须与对端适配器模式一致
                                                                              // 实测适配器默认 Mode=CSMA/CD 故默认 0
                                                                              // 若适配器改 PLCA 协调器(Id=0) 则设 1 或运行时 plca on 1 8
#define LAN8651_PLCA_NODE_ID        1                                       // 本节点 ID 协调器为 0 全网唯一
#define LAN8651_PLCA_NODE_COUNT     8                                       // 网段节点总数 需与协调器一致

#define LAN8651_MAC_ADDR            {0x02, 0x00, 0x00, 0x00, 0x00, 0x01}    // 本地管理 MAC 地址

/*------------------------------------------------------------------*/
/* 寄存器定义 供 CLI 诊断回读 (地址编码 (MMS<<16)|addr)               */
/*------------------------------------------------------------------*/
#define LAN8651_MMS_OA              0x00                                    // OPEN Alliance 标准寄存器
#define LAN8651_MMS_MAC             0x01                                    // MAC 寄存器
#define LAN8651_MMS_PHY_VENDOR      0x04                                    // 厂商寄存器 / PLCA (MMD31)
#define LAN8651_MMS_MISC            0x0A                                    // 杂项 (DEVID)

#define OA_STATUS0_REG              0x0008
#define OA_STATUS1_REG              0x0009
#define OA_BUFSTS_REG               0x000B

#define OA_PHY_REG_OFFSET           0xFF00                                  // PHY C22 间接访问基址
#define PHY_BMSR_REG                (OA_PHY_REG_OFFSET | 0x0001U)
#define PHY_BMSR_LINK_STATUS        0x0004U

#define PLCA_CTRL0_REG              0xCA01
#define PLCA_CTRL1_REG              0xCA02
#define PLCA_STS_REG                0xCA03
#define PLCA_STS_PST                0x8000U                                 // PLCA 状态 (收到 beacon)

#define MISC_DEVID_REG              0x0094

/*------------------------------------------------------------------*/
/* API 返回值统一 0 成功 -1 失败                                      */
/*------------------------------------------------------------------*/
int lan8651_init        (const uint8_t mac[6], uint8_t plca_enable,
                         uint8_t node_id, uint8_t node_count);              // BSP + 硬复位 + libtc6 官方初始化
int lan8651_transmit    (const uint8_t *frame, uint16_t len);               // 发送一帧 (不含 FCS)
int lan8651_receive     (uint8_t *frame, uint16_t *len);                    // 接收一帧 0 成功 -1 无帧
int lan8651_wait_event  (uint32_t timeout_ms);                              // 等待 IRQ 并泵协议服务
int lan8651_link_up     (void);                                             // PHY 链路状态 1 up
int lan8651_plca_synced (void);                                             // PLCA 是否收到 beacon 1 是
int lan8651_read_reg    (uint8_t mms, uint16_t addr, uint32_t *value);      // 同步寄存器读 (诊断用)
int lan8651_write_reg   (uint8_t mms, uint16_t addr, uint32_t value);       // 同步寄存器写 (诊断用)
int lan8651_set_mac     (const uint8_t mac[6]);                             // 运行时改 MAC 地址
int lan8651_set_plca    (uint8_t enable, uint8_t node_id, uint8_t node_count); // 运行时切换 PLCA/CSMA

#endif /* DEVICE_CODE_LAN8651_LAN8651_H_ */
