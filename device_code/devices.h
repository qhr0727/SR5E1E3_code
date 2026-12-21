/* 应用使用的器件服务接口。具体型号和可选功能在 devices.c 和 devices.mk 中选择。 */
#ifndef DEVICE_CODE_DEVICES_H_
#define DEVICE_CODE_DEVICES_H_

#include <stdint.h>
#include "t1s_protocol.h"

void devices_init(void);

/* 禁用网卡时后端为 NULL。配置对象在所有构建中均有效。 */
const t1s_ops_t *devices_net(void);
const t1s_config_t *devices_net_config(void);
int devices_plca_diag(uint32_t *ctrl0, uint32_t *ctrl1, uint32_t *status);

/* 存储后端为 FRAM 或内部 Flash (构建开关二选一) 未启用或未就绪时容量为 0，读写返回 -1。 */
uint32_t devices_storage_capacity(void);
int devices_storage_read(uint32_t addr, uint8_t *buf, uint32_t len);
int devices_storage_write(uint32_t addr, const uint8_t *buf, uint32_t len);

#endif
