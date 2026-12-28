/* 板级应用使用的 LAN8651 网络与片内 Flash 服务。 */
#ifndef DEVICE_CODE_DEVICES_H_
#define DEVICE_CODE_DEVICES_H_

#include <stdint.h>
#include "t1s_protocol.h"

int devices_storage_init(void);

/* 返回网络操作表与静态默认配置。芯片复位及 TC6 初始化在任务内完成。 */
const t1s_ops_t *devices_net(void);
const t1s_config_t *devices_net_config(void);
int devices_plca_diag(uint32_t *ctrl0, uint32_t *ctrl1, uint32_t *status);

/* 片内 Flash 未就绪时容量为 0，读写返回 -1。 */
uint32_t devices_storage_capacity(void);
int devices_storage_read(uint32_t addr, uint8_t *buf, uint32_t len);
int devices_storage_write(uint32_t addr, const uint8_t *buf, uint32_t len);

#endif
