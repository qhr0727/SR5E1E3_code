/*
 * flash_backend.c
 *
 * 统一存储接口的 Flash 后端 按 16KB 块读-改-擦-写
 * 事务锁由 flash_storage 提供 (递归) acquire/release 覆盖整个序列
 * 与原始 flash CLI/API 共用此锁 无法插入 RMW 中间造成损坏
 * 静态 16KB 块缓冲仅 WITH_FLASH=1 时占用 .bss 擦写期间掉电可能丢失整块数据
 * 定位为低频配置/状态存储 不适合高频记录类写入
 */

#include "flash_backend.h"
#include "flash_storage.h"

#include <string.h>

#define FLASH_BACKEND_BLOCK_SIZE    16384U                                    // 须与 flash_storage_block_size() 一致

static uint32_t block_buf[FLASH_BACKEND_BLOCK_SIZE / 4U];                     // 4 字节对齐整块暂存
static uint8_t backend_ready;

int flash_backend_init (void)
{
    if(0U == flash_storage_capacity())
    {
        return -1;
    }
    if(FLASH_BACKEND_BLOCK_SIZE != flash_storage_block_size())
    {
        return -1;
    }
    backend_ready = 1;
    return 0;
}

uint32_t flash_backend_capacity (void)
{
    return backend_ready ? flash_storage_capacity() : 0U;
}

int flash_backend_read (uint32_t addr, uint8_t *buf, uint32_t len)
{
    int ret;

    if(!backend_ready)
    {
        return -1;
    }
    if(0 != flash_storage_acquire())                                          // 读也持事务锁 避免读到 RMW 中间态
    {
        return -1;
    }
    ret = flash_storage_read(addr, buf, len);
    flash_storage_release();
    return ret;
}

int flash_backend_write (uint32_t addr, const uint8_t *buf, uint32_t len)
{
    uint32_t block, block_base, off, n;
    int ret = -1;

    if(!backend_ready || (NULL == buf) || (0U == len))
    {
        return -1;
    }
    if(0 != flash_storage_acquire())                                          // 事务锁覆盖整段读-改-擦-写
    {
        return -1;
    }
    while(0U != len)
    {
        block      = addr / FLASH_BACKEND_BLOCK_SIZE;
        block_base = block * FLASH_BACKEND_BLOCK_SIZE;
        off        = addr - block_base;
        n          = FLASH_BACKEND_BLOCK_SIZE - off;
        if(n > len)
        {
            n = len;
        }

        /* 读整块 -> 修改目标区间 -> 擦除 -> 整块回写 (擦除后全 FF 页合并自然通过) */
        if(0 != flash_storage_read(block_base, (uint8_t *)block_buf, FLASH_BACKEND_BLOCK_SIZE))
        {
            break;
        }
        memcpy((uint8_t *)block_buf + off, buf, n);
        if(0 != flash_storage_erase_block(block))
        {
            break;
        }
        if(0 != flash_storage_write(block_base, (const uint8_t *)block_buf, FLASH_BACKEND_BLOCK_SIZE))
        {
            break;
        }
        addr += n;
        buf  += n;
        len  -= n;
    }
    if(0U == len)
    {
        ret = 0;
    }
    flash_storage_release();
    return ret;
}
