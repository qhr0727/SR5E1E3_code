/*
 * spi_fram.h
 *
 * 通用 SPI FRAM 器件驱动 (标准指令集 兼容 FM25Vxx / MB85RSxx 等主流器件)
 * 通过存储 SPI 端点收发整条指令，片选和引脚复用由板级驱动管理。
 * FRAM 无页写限制 任意长度一次事务 写入即完成无需忙等待
 * 注意: 驱动内部使用静态缓冲 非线程安全 多任务访问请用同目录 fram_storage 接口
 */

#ifndef DEVICE_CODE_FRAM_SPI_FRAM_H_
#define DEVICE_CODE_FRAM_SPI_FRAM_H_

#include <stdint.h>

/*------------------------------------------------------------------*/
/* 用户配置 按实际硬件修改                                            */
/*------------------------------------------------------------------*/
#define FRAM_SPI_MAX_HZ             7500000U
#define FRAM_SPI_TIMEOUT_MS         20U                                     // 每条指令一次独立事务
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
int      fram_init      (void);                                             // SPI 初始化 读 ID 打印
int      fram_read      (uint32_t addr, uint8_t *buf, uint32_t len);        // 读 len 字节到 buf
int      fram_write     (uint32_t addr, const uint8_t *buf, uint32_t len);  // 写 len 字节 自动 WREN
int      fram_read_id   (uint8_t id[FRAM_ID_LEN]);                          // 读器件 ID
uint32_t fram_capacity  (void);                                             // 配置的器件容量

#endif /* DEVICE_CODE_FRAM_SPI_FRAM_H_ */
