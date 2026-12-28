/* 板级应用使用的片内 Flash 服务。 */
#ifndef DEVICE_CODE_DEVICES_H_
#define DEVICE_CODE_DEVICES_H_

#include <stdint.h>

int devices_storage_init(void);

/* 片内 Flash 未就绪时容量为 0，读写返回 -1。 */
uint32_t devices_storage_capacity(void);
int devices_storage_read(uint32_t addr, uint8_t *buf, uint32_t len);
int devices_storage_write(uint32_t addr, const uint8_t *buf, uint32_t len);

#endif
