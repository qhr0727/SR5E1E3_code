/*
 * cc.h
 *
 * lwIP GCC/Cortex-M7 编译器抽象 (arm-none-eabi-gcc newlib)
 */

#ifndef LWIP_ARCH_CC_H
#define LWIP_ARCH_CC_H

#include <stdio.h>
#include <stdint.h>

#include "FreeRTOS.h"                                                       // pvPortMalloc/vPortFree 声明

/* 诊断输出走调试串口 printf */
#define LWIP_PLATFORM_DIAG(x)       do { printf x; } while (0)

/* 断言: 打印后停机 不关中断 (与工程 TC6_ASSERT 风格一致) */
#define LWIP_PLATFORM_ASSERT(x)     do { \
    printf("[lwIP] assert %s:%d: %s\r\n", __FILE__, __LINE__, x); \
    for (;;) {} \
} while (0)

/* errno 用 newlib 标准头 */
#define LWIP_ERRNO_STDINCLUDE       1

/* 随机数 (TCP 初始序列号等) 由 sys_arch.c 提供 xorshift 实现 */
uint32_t lwip_port_rand(void);
#define LWIP_RAND()                 lwip_port_rand()

/* calloc 转 FreeRTOS 堆 (lwIP MEM_LIBC_MALLOC 需要) */
void *lwip_port_calloc(size_t count, size_t size);

#endif /* LWIP_ARCH_CC_H */
