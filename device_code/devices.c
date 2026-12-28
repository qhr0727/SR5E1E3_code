#include "devices.h"

#include "flash_storage.h"
#include "flash_backend.h"

int devices_storage_init(void)
{
    if (flash_storage_init() != 0) { return -1; }
    return flash_backend_init();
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
