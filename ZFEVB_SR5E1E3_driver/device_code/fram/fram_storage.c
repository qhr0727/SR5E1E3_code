/*
 * fram_storage.c
 *
 * FRAM 存储二次封装 互斥锁保证多任务并发访问安全
 * FRAM 无页限制 任意长度一次事务 底层分块由器件驱动完成
 */

#include "fram_storage.h"

#include "FreeRTOS.h"
#include "semphr.h"

#include "zf_device_spi_fram.h"

static SemaphoreHandle_t fram_mutex;                                        // 多任务访问互斥
static uint8_t fram_ready;

int fram_storage_init (void)
{
    if(NULL == fram_mutex)
    {
        fram_mutex = xSemaphoreCreateMutex();
        if(NULL == fram_mutex)
        {
            return -1;
        }
    }
    if(0 != fram_init())
    {
        return -1;
    }
    fram_ready = 1;
    return 0;
}

int fram_storage_read (uint32_t addr, uint8_t *buf, uint32_t len)
{
    int ret;

    if(!fram_ready)
    {
        return -1;
    }
    if(pdTRUE != xSemaphoreTake(fram_mutex, portMAX_DELAY))
    {
        return -1;
    }
    ret = fram_read(addr, buf, len);
    xSemaphoreGive(fram_mutex);
    return ret;
}

int fram_storage_write (uint32_t addr, const uint8_t *buf, uint32_t len)
{
    int ret;

    if(!fram_ready)
    {
        return -1;
    }
    if(pdTRUE != xSemaphoreTake(fram_mutex, portMAX_DELAY))
    {
        return -1;
    }
    ret = fram_write(addr, buf, len);
    xSemaphoreGive(fram_mutex);
    return ret;
}

uint32_t fram_storage_capacity (void)
{
    return fram_ready ? fram_capacity() : 0;
}
