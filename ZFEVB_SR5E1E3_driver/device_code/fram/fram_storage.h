/*
 * fram_storage.h
 *
 * FRAM 存储二次封装 (器件模块内 基于 zf_device_spi_fram)
 * 在器件驱动之上提供多任务安全的读写接口 内部互斥锁串行化访问
 * APP 读写非易失存储面向本接口 换 FRAM 器件只改本文件夹内的驱动与配置
 */

#ifndef DEVICE_CODE_FRAM_FRAM_STORAGE_H_
#define DEVICE_CODE_FRAM_FRAM_STORAGE_H_

#include <stdint.h>

/*------------------------------------------------------------------*/
/* 对外 API 返回值统一 0 成功 -1 失败 (未初始化也返回 -1)             */
/*------------------------------------------------------------------*/
int      fram_storage_init     (void);
int      fram_storage_read     (uint32_t addr, uint8_t *buf, uint32_t len);
int      fram_storage_write    (uint32_t addr, const uint8_t *buf, uint32_t len);
uint32_t fram_storage_capacity (void);                                      // 未初始化返回 0

#endif /* DEVICE_CODE_FRAM_FRAM_STORAGE_H_ */
