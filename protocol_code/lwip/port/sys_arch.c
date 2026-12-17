/*
 * sys_arch.c
 *
 * lwIP OS 抽象层 FreeRTOS 实现 (参照官方 FreeRTOS port 语义精简)
 * 信号量=计数信号量 互斥=互斥量 邮箱=指针队列 线程=xTaskCreate
 * 节拍 1ms sys_now 直接返回节拍计数
 */

#include "lwip/opt.h"
#include "lwip/sys.h"
#include "lwip/mem.h"

#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "queue.h"

#include <string.h>

#if !NO_SYS

/*------------------------------------------------------------------*/
/* 互斥量                                                            */
/*------------------------------------------------------------------*/
err_t sys_mutex_new (sys_mutex_t *mutex)
{
    *mutex = xSemaphoreCreateMutex();
    return (NULL != *mutex) ? ERR_OK : ERR_MEM;
}

void sys_mutex_lock (sys_mutex_t *mutex)
{
    xSemaphoreTake(*mutex, portMAX_DELAY);
}

void sys_mutex_unlock (sys_mutex_t *mutex)
{
    xSemaphoreGive(*mutex);
}

void sys_mutex_free (sys_mutex_t *mutex)
{
    vSemaphoreDelete(*mutex);
    *mutex = NULL;
}

int sys_mutex_valid (sys_mutex_t *mutex)
{
    return (NULL != *mutex);
}

void sys_mutex_set_invalid (sys_mutex_t *mutex)
{
    *mutex = NULL;
}

/*------------------------------------------------------------------*/
/* 信号量                                                            */
/*------------------------------------------------------------------*/
err_t sys_sem_new (sys_sem_t *sem, u8_t count)
{
    *sem = xSemaphoreCreateCounting((UBaseType_t)0xFFFF, (UBaseType_t)count);
    return (NULL != *sem) ? ERR_OK : ERR_MEM;
}

void sys_sem_signal (sys_sem_t *sem)
{
    xSemaphoreGive(*sem);
}

u32_t sys_arch_sem_wait (sys_sem_t *sem, u32_t timeout)
{
    TickType_t start = xTaskGetTickCount();

    if(0 == timeout)
    {
        xSemaphoreTake(*sem, portMAX_DELAY);
    }
    else if(pdTRUE != xSemaphoreTake(*sem, pdMS_TO_TICKS(timeout)))
    {
        return SYS_ARCH_TIMEOUT;
    }
    return (u32_t)((xTaskGetTickCount() - start) * portTICK_PERIOD_MS);
}

void sys_sem_free (sys_sem_t *sem)
{
    vSemaphoreDelete(*sem);
    *sem = NULL;
}

int sys_sem_valid (sys_sem_t *sem)
{
    return (NULL != *sem);
}

void sys_sem_set_invalid (sys_sem_t *sem)
{
    *sem = NULL;
}

/*------------------------------------------------------------------*/
/* 邮箱 (指针队列)                                                   */
/*------------------------------------------------------------------*/
err_t sys_mbox_new (sys_mbox_t *mbox, int size)
{
    *mbox = xQueueCreate((UBaseType_t)size, sizeof(void *));
    return (NULL != *mbox) ? ERR_OK : ERR_MEM;
}

void sys_mbox_free (sys_mbox_t *mbox)
{
    vQueueDelete(*mbox);
    *mbox = NULL;
}

void sys_mbox_post (sys_mbox_t *mbox, void *msg)
{
    xQueueSend(*mbox, &msg, portMAX_DELAY);
}

err_t sys_mbox_trypost (sys_mbox_t *mbox, void *msg)
{
    return (pdTRUE == xQueueSend(*mbox, &msg, 0)) ? ERR_OK : ERR_MEM;
}

err_t sys_mbox_trypost_fromisr (sys_mbox_t *mbox, void *msg)
{
    BaseType_t woken = pdFALSE;
    err_t ret;

    ret = (pdTRUE == xQueueSendFromISR(*mbox, &msg, &woken)) ? ERR_OK : ERR_MEM;
    portYIELD_FROM_ISR(woken);
    return ret;
}

u32_t sys_arch_mbox_fetch (sys_mbox_t *mbox, void **msg, u32_t timeout)
{
    TickType_t start = xTaskGetTickCount();
    void *item = NULL;

    if(0 == timeout)
    {
        xQueueReceive(*mbox, &item, portMAX_DELAY);
    }
    else if(pdTRUE != xQueueReceive(*mbox, &item, pdMS_TO_TICKS(timeout)))
    {
        if(NULL != msg)
        {
            *msg = NULL;
        }
        return SYS_MBOX_EMPTY;
    }
    if(NULL != msg)
    {
        *msg = item;
    }
    return (u32_t)((xTaskGetTickCount() - start) * portTICK_PERIOD_MS);
}

u32_t sys_arch_mbox_tryfetch (sys_mbox_t *mbox, void **msg)
{
    void *item = NULL;

    if(pdTRUE != xQueueReceive(*mbox, &item, 0))
    {
        if(NULL != msg)
        {
            *msg = NULL;
        }
        return SYS_MBOX_EMPTY;
    }
    if(NULL != msg)
    {
        *msg = item;
    }
    return 0;
}

int sys_mbox_valid (sys_mbox_t *mbox)
{
    return (NULL != *mbox);
}

void sys_mbox_set_invalid (sys_mbox_t *mbox)
{
    *mbox = NULL;
}

/*------------------------------------------------------------------*/
/* 线程与时间                                                        */
/*------------------------------------------------------------------*/
sys_thread_t sys_thread_new (const char *name, lwip_thread_fn thread, void *arg,
                             int stacksize, int prio)
{
    TaskHandle_t handle = NULL;

    if(prio >= configMAX_PRIORITIES)
    {
        prio = configMAX_PRIORITIES - 1;
    }
    if(pdPASS != xTaskCreate(thread, name, (uint16_t)stacksize, arg, (UBaseType_t)prio, &handle))
    {
        LWIP_PLATFORM_ASSERT(("sys_thread_new failed"));
    }
    return handle;
}

u32_t sys_now (void)
{
    return (u32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);                 // 1ms 节拍
}

u32_t sys_jiffies (void)
{
    return (u32_t)xTaskGetTickCount();
}

void sys_msleep (u32_t ms)
{
    vTaskDelay(pdMS_TO_TICKS(ms));
}

/*------------------------------------------------------------------*/
/* 平台辅助 (cc.h 声明)                                              */
/*------------------------------------------------------------------*/
void *lwip_port_calloc (size_t count, size_t size)
{
    size_t total = count * size;
    void *p = pvPortMalloc(total);

    if(NULL != p)
    {
        memset(p, 0, total);
    }
    return p;
}

uint32_t lwip_port_rand (void)
{
    static uint32_t state = 0x24092025U;                                      // xorshift32 非安全随机 足够 ISN 用

    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

#endif /* !NO_SYS */

void sys_init (void)
{
    /* FreeRTOS 内核由工程启动流程初始化 此处无额外动作 */
}
