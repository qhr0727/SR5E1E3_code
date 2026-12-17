/*
 * zf_device_spi_fram.h
 *
 * 通用 SPI FRAM 器件驱动 (标准指令集 兼容 FM25Vxx / MB85RSxx 等主流器件)
 * 基于 SPI 协议层 (spi_protocol) 做器件二次封装 片选由本驱动管理
 * 默认硬件连接 (ZFEVB-SR5E1E3 SPI1 空闲引脚 按实际硬件修改配置区):
 *   SCK  -> PE7 / SPI1_SCK      MISO -> PE6 / SPI1_MISO
 *   MOSI -> PE5 / SPI1_MOSI     CS   -> PE8 (软件片选 低有效)
 * FRAM 无页写限制 任意长度一次事务 写入即完成无需忙等待
 * 注意: 驱动内部使用静态缓冲 非线程安全 多任务访问请用同目录 fram_storage 接口
 */

#ifndef DEVICE_CODE_FRAM_ZF_DEVICE_SPI_FRAM_H_
#define DEVICE_CODE_FRAM_ZF_DEVICE_SPI_FRAM_H_

#include "spi_protocol.h"

/*------------------------------------------------------------------*/
/* 用户配置 按实际硬件修改                                            */
/*------------------------------------------------------------------*/
#define FRAM_SPI                    (&DRV_SPI1)                             // SPI2/4 已被编码器/LCD+LAN8651 占用
#define FRAM_SPI_BAUD               SPI_BAUD_DIV8                           // SPI 内核时钟 60MHz / 8 = 7.5MHz

#define FRAM_CS_PIN                 gpio_iopack(GPIO_PORT_E, GPIO_PIN_8)    // 软件片选
#define FRAM_SCK_PIN                gpio_iopack(GPIO_PORT_E, GPIO_PIN_7)    // SPI1_SCK  AF5
#define FRAM_MISO_PIN               gpio_iopack(GPIO_PORT_E, GPIO_PIN_6)    // SPI1_MISO AF5
#define FRAM_MOSI_PIN               gpio_iopack(GPIO_PORT_E, GPIO_PIN_5)    // SPI1_MOSI AF5
#define FRAM_SPI_AF                 5U                                      // SPI1 引脚复用号

#define FRAM_CAPACITY               (32U * 1024U)                           // 器件容量字节 如 FM25V02=32KB
#define FRAM_ADDR_BYTES             2                                       // 地址字节数 >64KB 器件改 3

/*------------------------------------------------------------------*/
/* 标准指令集                                                        */
/*------------------------------------------------------------------*/
#define FRAM_CMD_WREN               0x06                                    // 写使能
#define FRAM_CMD_WRDI               0x04                                    // 写禁止
#define FRAM_CMD_RDSR               0x05                                    // 读状态寄存器
#define FRAM_CMD_WRSR               0x01                                    // 写状态寄存器
#define FRAM_CMD_READ               0x03                                    // 读数据
#define FRAM_CMD_WRITE              0x02                                    // 写数据
#define FRAM_CMD_RDID               0x9F                                    // 读器件 ID

#define FRAM_MAX_XFER               256                                     // 单次事务最大数据长 超出自动分块
#define FRAM_ID_LEN                 8                                       // RDID 读取字节数

/*------------------------------------------------------------------*/
/* API 返回值统一 0 成功 -1 失败                                      */
/*------------------------------------------------------------------*/
int      fram_init      (void);                                             // BSP + SPI 初始化 读 ID 打印
int      fram_read      (uint32_t addr, uint8_t *buf, uint32_t len);        // 读 len 字节到 buf
int      fram_write     (uint32_t addr, const uint8_t *buf, uint32_t len);  // 写 len 字节 自动 WREN
int      fram_read_id   (uint8_t id[FRAM_ID_LEN]);                          // 读器件 ID
uint32_t fram_capacity  (void);                                             // 配置的器件容量

#endif /* DEVICE_CODE_FRAM_ZF_DEVICE_SPI_FRAM_H_ */
