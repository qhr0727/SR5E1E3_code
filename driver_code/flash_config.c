/*
 * flash_config.c
 *
 * SR5E1 片内 Data Flash 后端 实现 flash_storage.h 服务
 * 基于 SDK FLASH 驱动 (C55 SSD) 操作 0x08F00000 64KB 数据区 (4x16KB 块 高地址空间)
 * 递归互斥锁串行化单次调用与复合事务 原始接口与统一存储后端共用此锁
 * 写入经 4 字节对齐暂存缓冲拼整 16 字节编程页 满足 SSD 对齐约束:
 *   dest % 8 == 0 (页地址天然满足)  (source | size) % 4 == 0 (暂存缓冲与页长满足)
 * 所有构建均在启动时解锁数据块 远程破坏性暴露面由 CLI 层限制
 */

#include "flash_storage.h"

#include <string.h>

#include <platform.h>
#include <flash.h>

#include "FreeRTOS.h"
#include "semphr.h"

/*------------------------------------------------------------------*/
/* Data Flash 布局 (与 SDK memory_map.ld dflash 一致)                */
/*------------------------------------------------------------------*/
#define FLASH_DATA_BASE         0x08F00000UL
#define FLASH_DATA_SIZE         0x00010000UL                                // 64KB
#define FLASH_DATA_BLOCKS       4U
#define FLASH_BLOCK_SIZE        0x00004000UL                                // 16KB
#define FLASH_PROGRAM_SIZE      16U                                         // C55 默认 128 位编程单位

static SemaphoreHandle_t flash_mutex;                                       // 递归互斥 单次调用与复合事务共用
static uint8_t flash_ready;
static uint32_t flash_stage[FLASH_PROGRAM_SIZE / 4U];                       // 4 字节对齐暂存 拼整编程页

int flash_storage_init (void)
{
    unsigned long lock;

    if(NULL == flash_mutex)
    {
        flash_mutex = xSemaphoreCreateRecursiveMutex();
        if(NULL == flash_mutex)
        {
            return -1;
        }
    }
    flash_init();
    flash_start(&FLASHD0);
    if(C55_OK != flash_setLock(&FLASHD0, C55_BLOCK_HIGH, 0UL))                // 解锁 4 个数据块
    {
        return -1;
    }
    if(C55_OK != flash_getLock(&FLASHD0, C55_BLOCK_HIGH, &lock))
    {
        return -1;
    }
    if(0UL != (lock & 0x0FUL))                                                // 回验 4 块均已解锁
    {
        return -1;
    }
    flash_ready = 1;
    return 0;
}

int flash_storage_acquire (void)
{
    if(!flash_ready)
    {
        return -1;
    }
    return (pdTRUE == xSemaphoreTakeRecursive(flash_mutex, portMAX_DELAY)) ? 0 : -1;
}

void flash_storage_release (void)
{
    if(flash_ready)
    {
        xSemaphoreGiveRecursive(flash_mutex);
    }
}

int flash_storage_read (uint32_t addr, uint8_t *buf, uint32_t len)
{
    if(!flash_ready || (NULL == buf) || (0U == len))
    {
        return -1;
    }
    if((addr >= FLASH_DATA_SIZE) || (len > (FLASH_DATA_SIZE - addr)))
    {
        return -1;
    }
    if(0 != flash_storage_acquire())
    {
        return -1;
    }
    memcpy(buf, (const void *)(FLASH_DATA_BASE + addr), len);                 // 持锁避免与编程/擦除 RWW 冲突
    flash_storage_release();
    return 0;
}

int flash_storage_write (uint32_t addr, const uint8_t *buf, uint32_t len)
{
    uint32_t page, off, n, i;
    unsigned long rc;
    unsigned long fail_addr, fail_data, fail_src;
    int ret = -1;

    if(!flash_ready || (NULL == buf) || (0U == len))
    {
        return -1;
    }
    if((addr >= FLASH_DATA_SIZE) || (len > (FLASH_DATA_SIZE - addr)))
    {
        return -1;
    }
    if(0 != flash_storage_acquire())
    {
        return -1;
    }
    while(0U != len)
    {
        page = addr & ~(FLASH_PROGRAM_SIZE - 1U);                             // 16 字节页首 天然 8 字节对齐
        off  = addr - page;
        n    = FLASH_PROGRAM_SIZE - off;
        if(n > len)
        {
            n = len;
        }

        memcpy(flash_stage, (const void *)(FLASH_DATA_BASE + page), FLASH_PROGRAM_SIZE);
        for(i = 0; i < FLASH_PROGRAM_SIZE; i ++)                              // 写入范围外须仍为已擦除态
        {
            if(((i < off) || (i >= (off + n))) &&
               (0xFFU != ((const uint8_t *)flash_stage)[i]))
            {
                goto EXIT;
            }
        }
        memcpy((uint8_t *)flash_stage + off, buf, n);

        rc = flash_flashProgram(&FLASHD0, FALSE, FLASH_DATA_BASE + page,
                                FLASH_PROGRAM_SIZE, (unsigned long)flash_stage);
        if(C55_OK != rc)
        {
            goto EXIT;
        }
        rc = flash_programVerify(&FLASHD0, FLASH_DATA_BASE + page, FLASH_PROGRAM_SIZE,
                                 (unsigned long)flash_stage, &fail_addr, &fail_data, &fail_src);
        if(C55_OK != rc)
        {
            goto EXIT;
        }
        addr += n;
        buf  += n;
        len  -= n;
    }
    ret = 0;
EXIT:
    flash_storage_release();
    return ret;
}

int flash_storage_erase_block (uint32_t block)
{
    N256K_BLOCK_SEL sel = {0UL, 0UL};
    unsigned long rc;
    int ret;

    if(!flash_ready || (block >= FLASH_DATA_BLOCKS))
    {
        return -1;
    }
    if(0 != flash_storage_acquire())
    {
        return -1;
    }
    rc = flash_flashErase(&FLASHD0, C55_ERASE_MAIN, 0UL, 0UL, 1UL << block, sel);
    ret = (C55_OK == rc) ? 0 : -1;
    flash_storage_release();
    return ret;
}

uint32_t flash_storage_capacity (void)
{
    return flash_ready ? FLASH_DATA_SIZE : 0U;
}

uint32_t flash_storage_block_size (void)
{
    return FLASH_BLOCK_SIZE;
}

uint32_t flash_storage_program_size (void)
{
    return FLASH_PROGRAM_SIZE;
}
