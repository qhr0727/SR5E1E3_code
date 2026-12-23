/*
 * uart_config.c
 *
 * SR5E1 控制台串口驱动模块 实现 uart_protocol.h 的 UART_PORT_CONSOLE 后端 (UART3)
 * 接收用 SDK INT_BUFF_SYNC 连续环形缓冲 平台在临界区内排空并计算实际字节数
 * 发送为有界轮询 调度器启动前与 ISR 上下文均可用 维持 boot printf 行为
 * 同时承担 _write (printf 重定向) 与 _sbrk (newlib 堆) 并保留 debug_uart_* 兼容层
 *
 * 接收机制说明: SDK 中断服务末尾无条件写回局部 CR1 (uart.c __uart_serve_interrupt)
 * 非缓冲模式收完即清 RXNEIE 回调内重挂载会被写回覆盖 无法连续接收
 * INT_BUFF_SYNC 分支不清 RXNEIE 环形缓冲由 ISR 持续填充 满时丢最旧字节
 * 因此读取不调用 uart_read (其返回值恒为请求长度 不可作实际计数)
 * 改为临界区内直接按 sbrx 读写指针计算可用数并拷贝 UART3 优先级 4 可被临界区屏蔽
 */

#include "uart_protocol.h"
#include "debug_uart.h"

#include <string.h>
#include <stdio.h>
#include <errno.h>

#include <platform.h>
#include <irq.h>
#include <uart.h>
#include <uart_private.h>

#include "FreeRTOS.h"
#include "task.h"

#include "hal_board.h"
#include "common_typedef.h"
#include "bsp_board_pinmux.h"

/*------------------------------------------------------------------*/
/* 控制台后端配置与状态                                              */
/*------------------------------------------------------------------*/
#define CONSOLE_UART                ( &DRV_UART3 )
#define UART_CONSOLE_DEFAULT_BAUD   460800U
#define UART_CONSOLE_RX_RING_SIZE   256U                                    // 2 的幂 SDK 环满丢最旧 有效容量 255

#define UART_TX_LOOPS_PER_BYTE      0x000FFFFFU                             // 每字节迭代下限 沿用旧调试串口超时计数
#define UART_TX_LOOPS_PER_MS        100000U                                 // 整次预算折算系数 保守估计

static uint8_t console_rx_ring[UART_CONSOLE_RX_RING_SIZE];                  // 平台静态接收环 交由 SDK ISR 填充
static uint8_t console_ready;

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     波特率映射 SDK 仅接受标准枚举值
// 返回参数     对应枚举 0 表示不支持
//-------------------------------------------------------------------------------------------------------------------
static uart_baud_t console_baud_map (uint32_t rate)
{
    static const struct
    {
        uint32_t    rate;
        uart_baud_t code;
    } table[] =
    {
        {110U,    UART_BAUDRATE_110},    {300U,    UART_BAUDRATE_300},
        {600U,    UART_BAUDRATE_600},    {1200U,   UART_BAUDRATE_1200},
        {2400U,   UART_BAUDRATE_2400},   {4800U,   UART_BAUDRATE_4800},
        {9600U,   UART_BAUDRATE_9600},   {14400U,  UART_BAUDRATE_14400},
        {19200U,  UART_BAUDRATE_19200},  {38400U,  UART_BAUDRATE_38400},
        {57600U,  UART_BAUDRATE_57600},  {115200U, UART_BAUDRATE_115200},
        {230400U, UART_BAUDRATE_230400}, {460800U, UART_BAUDRATE_460800},
        {921600U, UART_BAUDRATE_921600}
    };
    uint32_t i;

    for(i = 0; i < (sizeof(table) / sizeof(table[0])); i ++)
    {
        if(table[i].rate == rate)
        {
            return table[i].code;
        }
    }
    return (uart_baud_t)0;
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     临界区内排空接收环 返回实际拷贝字节数
// 备注信息     UART3 优先级 4 临界区可屏蔽其中断 指针推进与 ISR 互斥
//              不调用 uart_read 其返回值恒为请求长度 不可信
//-------------------------------------------------------------------------------------------------------------------
static uint32_t console_drain (uint8_t *buf, uint32_t len)
{
    uart_driver_t *udp = CONSOLE_UART;
    uint8_t *rd, *wr, *end, *base;
    uint32_t avail, n = 0;

    taskENTER_CRITICAL();
    rd   = udp->sbrx_rd_ptr;
    wr   = udp->sbrx_wr_ptr;
    end  = udp->sbrx_end_ptr;
    base = udp->sbrx_buf;
    avail = (wr >= rd) ? (uint32_t)(wr - rd)
                       : (uint32_t)(end - rd) + (uint32_t)(wr - base);
    if(len < avail)
    {
        avail = len;
    }
    while(n < avail)
    {
        buf[n ++] = *rd ++;
        if(rd == end)
        {
            rd = base;
        }
    }
    udp->sbrx_rd_ptr = rd;
    taskEXIT_CRITICAL();
    return n;
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     有界轮询发送 返回实际发送字节数
// 备注信息     timeout_ms 为整次预算 实际迭代预算取 max(每字节下限*len, timeout 折算)
//              纯迭代计数不依赖系统节拍 调度器启动前与 ISR 上下文均可用
//-------------------------------------------------------------------------------------------------------------------
static uint32_t console_tx (const uint8_t *buf, uint32_t len, uint32_t timeout_ms)
{
    uart_driver_t *udp = CONSOLE_UART;
    uint32_t budget = len * UART_TX_LOOPS_PER_BYTE;
    uint32_t sent = 0;
    uint32_t whole;

    if(0U != timeout_ms)
    {
        whole = timeout_ms * UART_TX_LOOPS_PER_MS;
        if(whole > budget)
        {
            budget = whole;
        }
    }
    while(sent < len)
    {
        udp->uart->TDR = buf[sent];
        while(!(udp->uart->ISR & UART_ISR_TC))
        {
            if(0U == budget)
            {
                return sent;
            }
            budget --;
        }
        udp->uart->ICR = UART_ICR_TCCF;
        sent ++;
    }
    return sent;
}

/*------------------------------------------------------------------*/
/* 协议层接口实现                                                    */
/*------------------------------------------------------------------*/
int uart_protocol_init (uart_port_t port, uint32_t baudrate)
{
    uart_driver_t *udp = CONSOLE_UART;
    uart_baud_t baud;

    if(!bsp_board_uart_instance_enabled(0U))
    {
        (void)port;
        (void)baudrate;
        return -1;
    }
    bsp_board_enable_uart3_pins();

    if(UART_PORT_CONSOLE != port)
    {
        return -1;
    }
    if(0U == baudrate)
    {
        baudrate = UART_CONSOLE_DEFAULT_BAUD;
    }
    baud = console_baud_map(baudrate);
    if((uart_baud_t)0 == baud)
    {
        return -1;
    }

    uart_init(udp);
    uart_set_rx_drv_mode(udp, UART_RX_DRV_MODE_INT_BUFF_SYNC);                // ISR 连续填充环形缓冲
    uart_set_tx_drv_mode(udp, UART_TX_DRV_MODE_INT_SYNC);                     // 发送实际走轮询 模式仅保持一致
    uart_set_sbrx_buf(udp, console_rx_ring, sizeof(console_rx_ring));
    uart_set_baud(udp, baud);
    uart_set_presc(udp, UART_PRESCALER_DIV1);
    uart_set_parity(udp, UART_PARITY_NONE);
    uart_set_over(udp, UART_OVERSAMPLING_16);
    uart_set_sbit(udp, UART_STOPBIT_1);
    uart_set_prio(udp, IRQ_PRIORITY_4);                                       // >=4 临界区可屏蔽 与 CAN 同级
    uart_start(udp);                                                          // 初始化环指针并使能中断

    udp->uart->CR1 |= UART_CR1_RXNEIE_RXFNEIE;                                // 缓冲模式需手动开一次接收中断 此后 ISR 不再关闭
    console_ready = 1;
    return 0;
}

int uart_protocol_write (uart_port_t port, const uint8_t *buf, uint32_t len, uint32_t timeout_ms)
{
    if((UART_PORT_CONSOLE != port) || !console_ready || ((0U != len) && (NULL == buf)))
    {
        return -1;
    }
    return (console_tx(buf, len, timeout_ms) == len) ? 0 : -1;
}

uint32_t uart_protocol_read (uart_port_t port, uint8_t *buf, uint32_t len, uint32_t timeout_ms)
{
    uint32_t got;
    uint64_t deadline;

    if((UART_PORT_CONSOLE != port) || !console_ready || (NULL == buf) || (0U == len))
    {
        return 0;
    }
    got = console_drain(buf, len);
    if((0U == timeout_ms) || (got >= len))
    {
        return got;
    }
    deadline = hal_time_ms() + timeout_ms;                                    // 带超时读取要求调度器已运行
    while(got < len)
    {
        if(hal_time_ms() >= deadline)
        {
            break;
        }
        vTaskDelay(1);
        got += console_drain(buf + got, len - got);
    }
    return got;
}

/*------------------------------------------------------------------*/
/* newlib 钩子                                                       */
/*------------------------------------------------------------------*/
int _write (int fd, uint8_t *buf, int size)
{
    uint32_t sent;

    (void)fd;
    if(size <= 0)
    {
        return 0;
    }
    sent = console_tx((const uint8_t *)buf, (uint32_t)size, 0U);
    return (sent == (uint32_t)size) ? size : -1;                              // 0/-1 状态转 newlib 字节数语义
}

#if !defined(__ICCARM__)
/**
 * @brief   Increment location of program break.
 * @details This function allows to increase the program break. The result is
 *          to allocate memory to the process.
 *
 * @param[in] increment     number of bytes to increment
 * @return                  previuos program break.
 *
 * @special
 */
void *_sbrk (intptr_t increment)
{
    /*
     * Using external symbols:
     *   __heap_base__ : is placed at the beginning of the heap chunk
     *   __heap_end__  : is placed at the end of available heap chunk
     *
     * For definition of __heap_base__ and __heap_end__,
     * see linker script file.
     *
     * Limitation:
     *   multiple heap chunks not handled
     *   re-entrance (multi-threading) not handled
     */
    extern uint8_t __heap_base__;
    extern uint8_t __heap_end__;

    static uint8_t *heap_base = &__heap_base__;
    uint8_t *prev_head_base;

    prev_head_base = heap_base;
    if ((heap_base + increment) > (uint8_t*) &__heap_end__) {
        /* not enough memory, set errno and return -1 */
        errno = ENOMEM;
        return (void *) -1;
    }

    /* enough memory, increment heap base */
    heap_base += increment;

    /* return prior head base */
    return prev_head_base;
}
#endif

/*------------------------------------------------------------------*/
/* debug_uart 兼容层 新代码请直接用 uart_protocol.h                  */
/*------------------------------------------------------------------*/
void debug_uart_init (void)
{
    uart_protocol_init(UART_PORT_CONSOLE, 0U);
}

void debug_uart_write_string (const char *string)
{
    if(NULL != string)
    {
        console_tx((const uint8_t *)string, (uint32_t)strlen(string), 0U);
    }
}

uint32 debug_uart_write_buffer (const uint8 *buffer, uint32 len)
{
    if(NULL == buffer)
    {
        return len;
    }
    return len - console_tx(buffer, len, 0U);                                 // 保留旧语义 返回剩余未发送字节数
}

uint32 debug_uart_read_buffer (uint8 *buff, uint32 len)
{
    return uart_protocol_read(UART_PORT_CONSOLE, buff, len, 0U);
}
