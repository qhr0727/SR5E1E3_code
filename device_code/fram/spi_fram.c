/*
 * spi_fram.c
 *
 * 通用 SPI FRAM 器件驱动 (标准指令集 WREN/READ/WRITE/RDID)
 * 兼容 FM25Vxx / MB85RSxx 等主流 SPI FRAM 换器件只改头文件配置区
 * 通过公共 SPI HAL 提交命令和数据，HAL 管理总线锁与片选
 */

#include "spi_fram.h"
#include "hal_board.h"
#include "landtower_hal_spi.h"

#include <stdio.h>

#define FRAM_HDR_LEN    (1 + FRAM_ADDR_BYTES)                               // 指令 + 地址

static hal_spi_device_t *fram_spi;

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     每次传输仅使用一次片选，写使能和写数据分开提交
//-------------------------------------------------------------------------------------------------------------------
// 函数简介     地址按 MSB 先行填入命令头
//-------------------------------------------------------------------------------------------------------------------
static void fram_put_addr (uint8_t header[FRAM_HDR_LEN], uint32_t addr)
{
    uint32_t i;

    for(i = 0; i < FRAM_ADDR_BYTES; i ++)
    {
        header[1 + i] = (uint8_t)(addr >> (8 * (FRAM_ADDR_BYTES - 1 - i)));
    }
}

static int fram_cmd_only (uint8_t cmd)
{
    return hal_spi_send(fram_spi, &cmd, sizeof(cmd), FRAM_SPI_TIMEOUT_MS);
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     读器件 ID 不同厂商长度不同 统一读 FRAM_ID_LEN 字节
//-------------------------------------------------------------------------------------------------------------------
int fram_read_id (uint8_t id[FRAM_ID_LEN])
{
    const uint8_t cmd = FRAM_CMD_RDID;
    if(NULL == id)
    {
        return -1;
    }
    if(0 != hal_spi_send_then_recv(fram_spi, &cmd, sizeof(cmd), id,
                                   FRAM_ID_LEN, FRAM_SPI_TIMEOUT_MS))
    {
        return -1;
    }
    return 0;
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     读数据 超 FRAM_MAX_XFER 自动分块 FRAM 无页限制
//-------------------------------------------------------------------------------------------------------------------
int fram_read (uint32_t addr, uint8_t *buf, uint32_t len)
{
    uint32_t n;
    uint8_t header[FRAM_HDR_LEN];

    if((NULL == buf) || (0 == len) || (addr > FRAM_CAPACITY) || (len > (FRAM_CAPACITY - addr)))
    {
        return -1;
    }
    while(len)
    {
        n = (len > FRAM_MAX_XFER) ? FRAM_MAX_XFER : len;
        header[0] = FRAM_CMD_READ;
        fram_put_addr(header, addr);
        if(0 != hal_spi_send_then_recv(fram_spi, header, sizeof(header), buf,
                                       n, FRAM_SPI_TIMEOUT_MS))
        {
            return -1;
        }
        addr += n;
        buf  += n;
        len  -= n;
    }
    return 0;
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     写数据 每块前置 WREN (WRITE 完成后器件自动清 WEL)
//-------------------------------------------------------------------------------------------------------------------
int fram_write (uint32_t addr, const uint8_t *buf, uint32_t len)
{
    uint32_t n;
    uint8_t header[FRAM_HDR_LEN];

    if((NULL == buf) || (0 == len) || (addr > FRAM_CAPACITY) || (len > (FRAM_CAPACITY - addr)))
    {
        return -1;
    }
    while(len)
    {
        n = (len > FRAM_MAX_XFER) ? FRAM_MAX_XFER : len;
        if(0 != fram_cmd_only(FRAM_CMD_WREN))
        {
            return -1;
        }
        header[0] = FRAM_CMD_WRITE;
        fram_put_addr(header, addr);
        if(0 != hal_spi_send_then_send(fram_spi, header, sizeof(header), buf,
                                       n, FRAM_SPI_TIMEOUT_MS))
        {
            return -1;
        }
        addr += n;
        buf  += n;
        len  -= n;
    }
    return 0;
}

uint32_t fram_capacity (void)
{
    return FRAM_CAPACITY;
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     FRAM 初始化 读 ID 打印 不强制校验厂商 (未接芯片时 ID 为全 FF/00)
//-------------------------------------------------------------------------------------------------------------------
int fram_init (void)
{
    uint8_t id[FRAM_ID_LEN];
    uint32_t i;
    const hal_spi_config_t spi_config =
    {
        .mode = HAL_SPI_MODE_0,
        .role = HAL_SPI_ROLE_MASTER,
        .data_width = 8,
        .max_hz = FRAM_SPI_MAX_HZ
    };

    fram_spi = hal_spi_platform_device(HAL_SPI_PLATFORM_STORAGE);

    if((0 != hal_spi_configure(fram_spi, &spi_config, FRAM_SPI_TIMEOUT_MS)) ||
       (0 != fram_read_id(id)))
    {
        return -1;
    }

    printf("[FRAM] id:");
    for(i = 0; i < FRAM_ID_LEN; i ++)
    {
        printf(" %02X", id[i]);
    }
    printf("  capacity=%luKB\r\n", (unsigned long)(FRAM_CAPACITY / 1024U));
    return 0;
}
