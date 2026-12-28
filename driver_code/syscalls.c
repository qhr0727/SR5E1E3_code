/** @file syscalls.c  SR5E1E3 的 C 库输出与堆边界。 */
#include <errno.h>
#include <stddef.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"
#include "uart_channels.h"

/* 复用应用已绑定的 HOST 发送队列。禁止从中断、调度前或调度暂停时访问队列。 */
int _write(int fd, const void *buffer, int size)
{
    (void)fd;
    if (size == 0) { return 0; }
    if (xPortIsInsideInterrupt() != pdFALSE) { return -1; }
    if ((buffer == NULL) || (size < 0))
    {
        errno = EINVAL;
        return -1;
    }
    if (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING)
    {
        errno = EAGAIN;
        return -1;
    }

    const uint8_t *data = buffer;
    int sent = 0;
    while (sent < size)
    {
        size_t count = (size_t)(size - sent);
        if (count > UART_TX_BLOCK_CAPACITY) { count = UART_TX_BLOCK_CAPACITY; }
        if (!UartTx_Submit(APP_UART_HOST, data + sent, count, 0U))
        {
            if (sent != 0) { return sent; }
            errno = EAGAIN;
            return -1;
        }
        sent += (int)count;
    }
    return sent;
}

/* 链接脚本为 C 库预留的区间，独立于 FreeRTOS heap_4。 */
void *_sbrk(intptr_t increment)
{
    extern uint8_t __heap_base__;
    extern uint8_t __heap_end__;
    static uint8_t *current = &__heap_base__;
    const uintptr_t previous = (uintptr_t)current;
    const uintptr_t next = previous + (uintptr_t)increment;
    if ((next < (uintptr_t)&__heap_base__) || (next > (uintptr_t)&__heap_end__) ||
        ((increment > 0) && (next < previous)) || ((increment < 0) && (next > previous)))
    {
        errno = ENOMEM;
        return (void *)-1;
    }
    current = (uint8_t *)next;
    return (void *)previous;
}
