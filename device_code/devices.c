#include "devices.h"

#include <stddef.h>

#if WITH_FRAM
#include <stdio.h>
#include "fram_storage.h"
#endif

#if WITH_FLASH
#include <stdio.h>
#include "flash_backend.h"
#endif

#if WITH_LAN8651
#include "lan8651.h"
#include "lan8651_t1s.h"
static const t1s_config_t net_config =
{
    .mac             = LAN8651_MAC_ADDR,
    .plca_enable     = LAN8651_PLCA_ENABLE,
    .plca_node_id    = LAN8651_PLCA_NODE_ID,
    .plca_node_count = LAN8651_PLCA_NODE_COUNT
};
#else
static const t1s_config_t net_config = {0};
#endif

void devices_init(void)
{
    /* 网络复位需要任务延时，保留在网络任务中经 t1s_init 执行。 */
#if WITH_FRAM
    if (fram_storage_init() != 0)
    {
        printf("[BOOT] storage init failed\r\n");
    }
#endif
#if WITH_FLASH
    if (flash_backend_init() != 0)
    {
        printf("[BOOT] storage init failed\r\n");
    }
#endif
}

const t1s_ops_t *devices_net(void)
{
#if WITH_LAN8651
    return &lan8651_t1s_ops;
#else
    return NULL;
#endif
}

const t1s_config_t *devices_net_config(void)
{
    return &net_config;
}

int devices_plca_diag(uint32_t *ctrl0, uint32_t *ctrl1, uint32_t *status)
{
#if WITH_LAN8651
    if (ctrl0 && ctrl1 && status &&
        lan8651_read_reg(LAN8651_MMS_PHY_VENDOR, PLCA_CTRL0_REG, ctrl0) == 0 &&
        lan8651_read_reg(LAN8651_MMS_PHY_VENDOR, PLCA_CTRL1_REG, ctrl1) == 0 &&
        lan8651_read_reg(LAN8651_MMS_PHY_VENDOR, PLCA_STS_REG, status) == 0)
    {
        return 0;
    }
#else
    (void)ctrl0;
    (void)ctrl1;
    (void)status;
#endif
    return -1;
}

uint32_t devices_storage_capacity(void)
{
#if WITH_FRAM
    return fram_storage_capacity();
#elif WITH_FLASH
    return flash_backend_capacity();
#else
    return 0U;
#endif
}

int devices_storage_read(uint32_t addr, uint8_t *buf, uint32_t len)
{
#if WITH_FRAM
    return fram_storage_read(addr, buf, len);
#elif WITH_FLASH
    return flash_backend_read(addr, buf, len);
#else
    (void)addr;
    (void)buf;
    (void)len;
    return -1;
#endif
}

int devices_storage_write(uint32_t addr, const uint8_t *buf, uint32_t len)
{
#if WITH_FRAM
    return fram_storage_write(addr, buf, len);
#elif WITH_FLASH
    return flash_backend_write(addr, buf, len);
#else
    (void)addr;
    (void)buf;
    (void)len;
    return -1;
#endif
}
