/*
 * uart_config.c
 *
 * SR5E1 console adapter. The protocol API remains stable while the parent
 * UART Driver owns the UART3 HAL handle, RX lifecycle, and TX queue.
 */
#include "uart_protocol.h"
#include "uart.h"
#include "uart_hw.h"
#include "hal_uart.h"
#include "FreeRTOS.h"
#include "task.h"
#include "hal_board.h"

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define CONSOLE_CHANNEL       1U
#define CONSOLE_BAUDRATE      460800U
#define CONSOLE_RX_RING_SIZE  256U
#define CONSOLE_RX_TASK_WORDS 512U
#define CONSOLE_TX_BLOCKS     8U
#define CONSOLE_TX_TASK_WORDS 512U

UART_RX_DEFINE(s_console_rx, UART_RX_DMA_BUFFER_SIZE, CONSOLE_RX_TASK_WORDS);
UART_TX_DEFINE(s_console_tx, CONSOLE_TX_BLOCKS, CONSOLE_TX_TASK_WORDS);

static uint8_t s_console_ring[CONSOLE_RX_RING_SIZE];
static size_t s_console_head;
static size_t s_console_tail;
static bool s_console_ready;

static void ConsolePush(const uint8_t *data, size_t count)
{
    taskENTER_CRITICAL();
    for (size_t i = 0U; i < count; ++i)
    {
        const size_t next = (s_console_head + 1U) % CONSOLE_RX_RING_SIZE;
        if (next == s_console_tail)
        {
            s_console_tail = (s_console_tail + 1U) % CONSOLE_RX_RING_SIZE;
        }
        s_console_ring[s_console_head] = data[i];
        s_console_head = next;
    }
    taskEXIT_CRITICAL();
}

static void ConsoleParse(void *context, const uint8_t *data, size_t size)
{
    (void)context;
    ConsolePush(data, size);
}

static void ConsoleRxTask(void *argument)
{
    (void)argument;
    for (;;)
    {
        UartRx_Process(CONSOLE_CHANNEL, ConsoleParse, NULL);
    }
}

static uint32_t ConsoleDrain(uint8_t *data, uint32_t size)
{
    uint32_t count = 0U;
    taskENTER_CRITICAL();
    while ((count < size) && (s_console_tail != s_console_head))
    {
        data[count++] = s_console_ring[s_console_tail];
        s_console_tail = (s_console_tail + 1U) % CONSOLE_RX_RING_SIZE;
    }
    taskEXIT_CRITICAL();
    return count;
}

static int ConsoleWriteBeforeScheduler(const uint8_t *data, uint32_t size,
                                       uint32_t timeout_ms)
{
    UartBinding *binding = UartHw_Find(CONSOLE_CHANNEL);
    if ((binding == NULL) || (binding->hardware.uart == NULL))
    {
        return -1;
    }
    size_t sent = 0U;
    const uint64_t timeout_us64 = (uint64_t)timeout_ms * 1000ULL;
    const uint32_t timeout_us = (timeout_us64 > UINT32_MAX) ? UINT32_MAX :
                                (uint32_t)timeout_us64;
    const hal_status_t status = hal_uart_send_sync(binding->hardware.uart, data, size,
                                                   &sent, timeout_us);
    return (status == HAL_STATUS_OK) && (sent == size) ? 0 : -1;
}

int uart_protocol_init(uart_port_t port, uint32_t baudrate)
{
    if (port != UART_PORT_CONSOLE)
    {
        return -1;
    }
    if (s_console_ready)
    {
        taskENTER_CRITICAL();
        s_console_head = 0U;
        s_console_tail = 0U;
        taskEXIT_CRITICAL();
        return 0;
    }
    if ((baudrate != 0U) && (baudrate != CONSOLE_BAUDRATE))
    {
        return -1;
    }
    if (!Uart_InitHardware(CONSOLE_CHANNEL))
    {
        return -1;
    }

    const UartRx_Config rx_config = {
        .channel = CONSOLE_CHANNEL,
        .taskName = "Sr5Rx",
        .priority = 3U,
        .taskEntry = ConsoleRxTask,
        .taskArgument = NULL
    };
    if (!UartRx_Init(&s_console_rx, &rx_config))
    {
        return -1;
    }
    const UartTx_Config tx_config = {
        .channel = CONSOLE_CHANNEL,
        .taskName = "Sr5Tx",
        .priority = 2U,
        .transferTimeout = 0U
    };
    if (!UartTx_Init(&s_console_tx, &tx_config) || !UartRx_Start(CONSOLE_CHANNEL))
    {
        return -1;
    }
    s_console_ready = true;
    return 0;
}

int uart_protocol_write(uart_port_t port, const uint8_t *data, uint32_t size,
                        uint32_t timeout_ms)
{
    if ((port != UART_PORT_CONSOLE) || !s_console_ready ||
        ((size != 0U) && (data == NULL)))
    {
        return -1;
    }
    if (size == 0U)
    {
        return 0;
    }
    if (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING)
    {
        return ConsoleWriteBeforeScheduler(data, size, timeout_ms);
    }
    const TickType_t timeout = (timeout_ms == 0U) ? 0U : pdMS_TO_TICKS(timeout_ms);
    return UartTx_Submit(CONSOLE_CHANNEL, data, size, timeout) ? 0 : -1;
}

uint32_t uart_protocol_read(uart_port_t port, uint8_t *data, uint32_t size,
                            uint32_t timeout_ms)
{
    if ((port != UART_PORT_CONSOLE) || !s_console_ready || (data == NULL) || (size == 0U))
    {
        return 0U;
    }
    uint32_t count = ConsoleDrain(data, size);
    if ((count >= size) || (timeout_ms == 0U) ||
        (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING))
    {
        return count;
    }
    const TickType_t wait = pdMS_TO_TICKS(timeout_ms);
    TickType_t elapsed = 0U;
    while ((count < size) && (elapsed < wait))
    {
        vTaskDelay(1U);
        ++elapsed;
        count += ConsoleDrain(data + count, size - count);
    }
    return count;
}

int _write(int fd, uint8_t *data, int size)
{
    (void)fd;
    if (size <= 0)
    {
        return 0;
    }
    return (uart_protocol_write(UART_PORT_CONSOLE, data, (uint32_t)size, 0U) == 0) ?
           size : -1;
}

#if !defined(__ICCARM__)
void *_sbrk(intptr_t increment)
{
    extern uint8_t __heap_base__;
    extern uint8_t __heap_end__;
    static uint8_t *heap_base = &__heap_base__;
    uint8_t *previous = heap_base;
    if ((increment > 0) && ((heap_base + increment) > &__heap_end__))
    {
        errno = ENOMEM;
        return (void *)-1;
    }
    heap_base += increment;
    return previous;
}
#endif
