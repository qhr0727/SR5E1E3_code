/*
 * sys_arch.h
 *
 * lwIP OS 抽象类型定义 (FreeRTOS 句柄)
 * 临界区用 FROM_ISR 变体 任务/中断上下文均可用 (CM4F BASEPRI 屏蔽)
 */

#ifndef LWIP_ARCH_SYS_ARCH_H
#define LWIP_ARCH_SYS_ARCH_H

#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "queue.h"

typedef SemaphoreHandle_t sys_sem_t;
typedef SemaphoreHandle_t sys_mutex_t;
typedef QueueHandle_t     sys_mbox_t;
typedef TaskHandle_t      sys_thread_t;
typedef UBaseType_t       sys_prot_t;

#define SYS_ARCH_DECL_PROTECT(lev)  sys_prot_t lev
#define SYS_ARCH_PROTECT(lev)       do { (lev) = taskENTER_CRITICAL_FROM_ISR(); } while (0)
#define SYS_ARCH_UNPROTECT(lev)     do { taskEXIT_CRITICAL_FROM_ISR(lev); } while (0)

#endif /* LWIP_ARCH_SYS_ARCH_H */
