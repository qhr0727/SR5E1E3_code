/*
 * spi_fram.c
 *
 * 通用 SPI FRAM 器件驱动 (标准指令集 WREN/READ/WRITE/RDID)
 * 兼容 FM25Vxx / MB85RSxx 等主流 SPI FRAM 换器件只改头文件配置区
 * 通过 SPI 协议层提交整条指令，底层管理片选
 */

#include "spi_fram.h"
#include "spi_protocol.h"

#include <string.h>
#include <stdio.h>

#define FRAM_HDR_LEN    (1 + FRAM_ADDR_BYTES)                               // 指令 + 地址

static uint8_t fram_tx_buf[FRAM_HDR_LEN + FRAM_MAX_XFER];
static uint8_t fram_rx_buf[FRAM_HDR_LEN + FRAM_MAX_XFER];

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     每次传输仅使用一次片选，写使能和写数据分开提交
//-------------------------------------------------------------------------------------------------------------------
static int fram_xfer (uint16_t len)
{
    return spi_protocol_transfer(SPI_PORT_STORAGE, fram_tx_buf, fram_rx_buf, len, FRAM_SPI_TIMEOUT_MS);
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     地址按 MSB 先行填入 tx_buf[1..]
//-------------------------------------------------------------------------------------------------------------------
static void fram_put_addr (uint32_t addr)
{
    uint32_t i;

    for(i = 0; i < FRAM_ADDR_BYTES; i ++)
    {
        fram_tx_buf[1 + i] = (uint8_t)(addr >> (8 * (FRAM_ADDR_BYTES - 1 - i)));
    }
}

static int fram_cmd_only (uint8_t cmd)
{
    memset(fram_tx_buf, 0, 1);
    memset(fram_rx_buf, 0, 1);
    fram_tx_buf[0] = cmd;
    return fram_xfer(1);
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     读器件 ID 不同厂商长度不同 统一读 FRAM_ID_LEN 字节
//-------------------------------------------------------------------------------------------------------------------
int fram_read_id (uint8_t id[FRAM_ID_LEN])
{
    if(NULL == id)
    {
        return -1;
    }
    memset(fram_tx_buf, 0, 1 + FRAM_ID_LEN);
    memset(fram_rx_buf, 0, 1 + FRAM_ID_LEN);
    fram_tx_buf[0] = FRAM_CMD_RDID;
    if(0 != fram_xfer(1 + FRAM_ID_LEN))
    {
        return -1;
    }
    memcpy(id, &fram_rx_buf[1], FRAM_ID_LEN);
    return 0;
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     读数据 超 FRAM_MAX_XFER 自动分块 FRAM 无页限制
//-------------------------------------------------------------------------------------------------------------------
int fram_read (uint32_t addr, uint8_t *buf, uint32_t len)
{
    uint32_t n;

    if((NULL == buf) || (0 == len) || (addr > FRAM_CAPACITY) || (len > (FRAM_CAPACITY - addr)))
    {
        return -1;
    }
    while(len)
    {
        n = (len > FRAM_MAX_XFER) ? FRAM_MAX_XFER : len;
        memset(fram_tx_buf, 0, FRAM_HDR_LEN + n);
        memset(fram_rx_buf, 0, FRAM_HDR_LEN + n);
        fram_tx_buf[0] = FRAM_CMD_READ;
        fram_put_addr(addr);
        if(0 != fram_xfer((uint16_t)(FRAM_HDR_LEN + n)))
        {
            return -1;
        }
        memcpy(buf, &fram_rx_buf[FRAM_HDR_LEN], n);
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
        memset(fram_tx_buf, 0, FRAM_HDR_LEN + n);
        memset(fram_rx_buf, 0, FRAM_HDR_LEN + n);
        fram_tx_buf[0] = FRAM_CMD_WRITE;
        fram_put_addr(addr);
        memcpy(&fram_tx_buf[FRAM_HDR_LEN], buf, n);
        if(0 != fram_xfer((uint16_t)(FRAM_HDR_LEN + n)))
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

    if((0 != spi_protocol_init(SPI_PORT_STORAGE, SPI_MODE0, FRAM_SPI_MAX_HZ)) ||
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
