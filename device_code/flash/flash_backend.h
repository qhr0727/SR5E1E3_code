/*
 * flash_backend.h
 *
 * devices_storage_* 的内部 Flash 后端 (仅 WITH_FLASH=1 编译)
 * 基于 flash_storage 服务自动管理读-改-擦-写 应用侧按字节地址读写 语义与 FRAM 一致
 * 定位为低频配置/状态存储: 16KB 擦除粒度带来写放大与掉电风险窗口
 */

#ifndef DEVICE_CODE_FLASH_FLASH_BACKEND_H_
#define DEVICE_CODE_FLASH_FLASH_BACKEND_H_

#include <stdint.h>

int      flash_backend_init     (void);                                       // 0 成功 -1 服务未就绪
uint32_t flash_backend_capacity (void);                                       // 未就绪返回 0
int      flash_backend_read     (uint32_t addr, uint8_t *buf, uint32_t len);
int      flash_backend_write    (uint32_t addr, const uint8_t *buf, uint32_t len);

#endif /* DEVICE_CODE_FLASH_FLASH_BACKEND_H_ */
