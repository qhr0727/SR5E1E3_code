#include "devices.h"

#include "flash_storage.h"
#include "flash_backend.h"
#include "lan8651.h"
#include "lan8651_t1s.h"

static const t1s_config_t net_config =
{
    .mac             = LAN8651_MAC_ADDR,
    .plca_enable     = LAN8651_PLCA_ENABLE,
    .plca_node_id    = LAN8651_PLCA_NODE_ID,
    .plca_node_count = LAN8651_PLCA_NODE_COUNT
};

int devices_storage_init(void)
{
    if (flash_storage_init() != 0) { return -1; }
    return flash_backend_init();
}

const t1s_ops_t *devices_net(void)
{
    return &lan8651_t1s_ops;
}

const t1s_config_t *devices_net_config(void)
{
    return &net_config;
}

int devices_plca_diag(uint32_t *ctrl0, uint32_t *ctrl1, uint32_t *status)
{
    if (ctrl0 && ctrl1 && status &&
        lan8651_read_reg(LAN8651_MMS_PHY_VENDOR, PLCA_CTRL0_REG, ctrl0) == 0 &&
        lan8651_read_reg(LAN8651_MMS_PHY_VENDOR, PLCA_CTRL1_REG, ctrl1) == 0 &&
        lan8651_read_reg(LAN8651_MMS_PHY_VENDOR, PLCA_STS_REG, status) == 0)
    {
        return 0;
    }
    return -1;
}

uint32_t devices_storage_capacity(void)
{
    return flash_backend_capacity();
}

int devices_storage_read(uint32_t addr, uint8_t *buf, uint32_t len)
{
    return flash_backend_read(addr, buf, len);
}

int devices_storage_write(uint32_t addr, const uint8_t *buf, uint32_t len)
{
    return flash_backend_write(addr, buf, len);
}
