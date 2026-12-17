/*
 * zf_device_spi_fram.c
 *
 * 通用 SPI FRAM 器件驱动 (标准指令集 WREN/READ/WRITE/RDID)
 * 兼容 FM25Vxx / MB85RSxx 等主流 SPI FRAM 换器件只改头文件配置区
 * 总线操作走 SPI 协议层 (spi_protocol) 软件 CS 由本驱动管理
 */

#include "zf_device_spi_fram.h"

#include <string.h>
#include <stdio.h>

#define FRAM_HDR_LEN    (1 + FRAM_ADDR_BYTES)                               // 指令 + 地址

static uint8_t fram_tx_buf[FRAM_HDR_LEN + FRAM_MAX_XFER];
static uint8_t fram_rx_buf[FRAM_HDR_LEN + FRAM_MAX_XFER];

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     片选与 SPI 全双工传输 软件 CS
//-------------------------------------------------------------------------------------------------------------------
static void fram_cs_delay (void)
{
    __NOP(); __NOP(); __NOP(); __NOP();
    __NOP(); __NOP(); __NOP(); __NOP();
}

static int fram_xfer (uint16_t len)
{
    gpio_clear_pin(FRAM_CS_PIN);
    fram_cs_delay();

    spi_protocol_transfer_8bit_array(FRAM_SPI, fram_tx_buf, fram_rx_buf, len);

    fram_cs_delay();
    gpio_set_pin(FRAM_CS_PIN);
    fram_cs_delay();
    return 0;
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
// 函数简介     BSP 初始化 引脚复用 + SPI (PE5/6/7 复用为 SPI1)
//-------------------------------------------------------------------------------------------------------------------
static void fram_bsp_init (void)
{
    gpio_set_pin_mode(FRAM_CS_PIN, GPIO_MODE_MODER_OUTPUT | GPIO_MODE_OTYPER_PUSHPULL |
                      GPIO_MODE_OSPEEDR_VERYHIGH | GPIO_MODE_PUPDR_FLOATING |
                      GPIO_MODE_IHYSTR_CMOS | GPIO_MODE_TRIGENR_IN_DISABLED |
                      GPIO_MODE_SAFESELR_DISABLED | GPIO_MODE_SAFEVALR_LOW);
    gpio_set_pin(FRAM_CS_PIN);

    gpio_set_pin_mode(FRAM_SCK_PIN, GPIO_MODE_MODER_ALTERNATE | GPIO_MODE_OTYPER_PUSHPULL |
                      GPIO_MODE_OSPEEDR_VERYHIGH | GPIO_MODE_PUPDR_FLOATING |
                      GPIO_MODE_AFR(FRAM_SPI_AF) | GPIO_MODE_IHYSTR_CMOS |
                      GPIO_MODE_TRIGENR_IN_DISABLED | GPIO_MODE_SAFESELR_DISABLED |
                      GPIO_MODE_SAFEVALR_LOW);

    gpio_set_pin_mode(FRAM_MOSI_PIN, GPIO_MODE_MODER_ALTERNATE | GPIO_MODE_OTYPER_PUSHPULL |
                      GPIO_MODE_OSPEEDR_VERYHIGH | GPIO_MODE_PUPDR_FLOATING |
                      GPIO_MODE_AFR(FRAM_SPI_AF) | GPIO_MODE_IHYSTR_CMOS |
                      GPIO_MODE_TRIGENR_IN_DISABLED | GPIO_MODE_SAFESELR_DISABLED |
                      GPIO_MODE_SAFEVALR_LOW);

    gpio_set_pin_mode(FRAM_MISO_PIN, GPIO_MODE_MODER_ALTERNATE | GPIO_MODE_OTYPER_PUSHPULL |
                      GPIO_MODE_OSPEEDR_VERYHIGH | GPIO_MODE_PUPDR_FLOATING |
                      GPIO_MODE_AFR(FRAM_SPI_AF) | GPIO_MODE_IHYSTR_CMOS |
                      GPIO_MODE_TRIGENR_IN_ENABLED | GPIO_MODE_SAFESELR_DISABLED |
                      GPIO_MODE_SAFEVALR_LOW);

    spi_protocol_init(FRAM_SPI, SPI_MODE0, FRAM_SPI_BAUD);                    // Mode0 MSB 7.5MHz
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     FRAM 初始化 读 ID 打印 不强制校验厂商 (未接芯片时 ID 为全 FF/00)
//-------------------------------------------------------------------------------------------------------------------
int fram_init (void)
{
    uint8_t id[FRAM_ID_LEN];
    uint32_t i;

    fram_bsp_init();

    if(0 == fram_read_id(id))
    {
        printf("[FRAM] id:");
        for(i = 0; i < FRAM_ID_LEN; i ++)
        {
            printf(" %02X", id[i]);
        }
        printf("  capacity=%luKB\r\n", (unsigned long)(FRAM_CAPACITY / 1024U));
    }
    return 0;
}
