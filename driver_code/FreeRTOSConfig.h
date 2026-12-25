/*
 * FreeRTOSConfig.h
 *
 * 工程级 FreeRTOS 内核配置文件
 * SDK 的 FreeRTOS.h 以双引号包含 FreeRTOSConfig.h 会优先命中其同目录下的默认配置
 * 因此本工程通过 Makefile 中 C_OPTS 的 -include 选项强制预包含本文件
 * 利用头文件保护宏使 SDK 默认配置失效 从而接管内核配置
 *
 * 内核版本     FreeRTOS Kernel V10.4.6 (SDK 自带)
 * 移植层       portable/GCC/ARM_CM4F (兼容 Cortex-M7 r1p0 SR5E1E3 无需 r0p1 错误补丁)
 * 内存方案     heap_4.c (动态分配 带碎片合并)
 *
 * 后续扩展内存管理 / 命令行等功能时 在此文件调整内核裁剪选项即可
 */

#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#ifndef __ASSEMBLER__                                                           // 汇编文件不包含 C 声明

#include <stdint.h>                                                             // 本文件被强制预包含 需自行保证 uint32_t 已定义

/*-----------------------------------------------------------
 * 基础配置
 *----------------------------------------------------------*/
#if defined(__GNUC__) || (defined(__ghs__) && !defined(__GHS_ASM__)) || defined(__ICCARM__)
extern uint32_t SystemCoreClock;                                                // 由 SDK clock 模块定义 值等于编译期时钟配置 CLOCK_SYSCLKDIV
#endif

#define configUSE_PREEMPTION                    1                               // 抢占式调度
#define configNUMBER_OF_CORES                   1                               // SR5E1 单核 Core1 PORT
#define configSUPPORT_STATIC_ALLOCATION         1                               // 支持静态创建 (队列/任务 需提供空闲/定时器任务内存回调)
#define configUSE_PORT_OPTIMISED_TASK_SELECTION 1                               // 硬件前导零指令加速任务选择
#define configUSE_QUEUE_SETS                    1                               // 队列集合
#define configUSE_IDLE_HOOK                     0                               // 空闲钩子
#define configUSE_TICK_HOOK                     0                               // 节拍钩子
#define configCPU_CLOCK_HZ                      ( SystemCoreClock )             // 内核时钟频率
#define configTICK_RATE_HZ                      ( 1000 )                        // 系统节拍 1000Hz 即 1ms
#define configMAX_PRIORITIES                    ( 5 )                           // 优先级 0-4 数值越大优先级越高
#define configMINIMAL_STACK_SIZE                ( ( unsigned short ) 512 )      // 空闲任务栈 512 字 = 2KB
#define configTOTAL_HEAP_SIZE                   ( ( size_t ) ( 48 * 1024 ) )    // heap_4 总堆大小 48KB (SRAM1 共 128KB lwIP MEM 走此堆)
#define configMAX_TASK_NAME_LEN                 ( 10 )                          // 任务名最大长度 含结束符
#define configUSE_TRACE_FACILITY                1                               // 可视化跟踪 ps 命令 vTaskList 依赖
#define configUSE_16_BIT_TICKS                  0                               // 32 位节拍计数
#define configIDLE_SHOULD_YIELD                 1                               // 空闲任务让出同优先级任务
#define configUSE_MUTEXES                       1                               // 互斥量
#define configQUEUE_REGISTRY_SIZE               8                               // 队列注册表
#define configCHECK_FOR_STACK_OVERFLOW          2                               // 栈溢出检测 方式 2 需实现 vApplicationStackOverflowHook
#define configUSE_RECURSIVE_MUTEXES             1                               // 递归互斥量
#define configUSE_MALLOC_FAILED_HOOK            0                               // 内存分配失败钩子
#define configUSE_APPLICATION_TASK_TAG          0                               // 任务标签
#define configUSE_COUNTING_SEMAPHORES           1                               // 计数信号量

#define configUSE_TICKLESS_IDLE                 0                               // 低功耗无节拍空闲 暂不启用

/* 运行时统计 */
#define configGENERATE_RUN_TIME_STATS           0
#define configUSE_STATS_FORMATTING_FUNCTIONS    1

/* 协程 不启用 */
#define configUSE_CO_ROUTINES                   0
#define configMAX_CO_ROUTINE_PRIORITIES         ( 2 )

/* 软件定时器 */
#define configUSE_TIMERS                        1                               // 启用软件定时器
#define configTIMER_TASK_PRIORITY               ( configMAX_PRIORITIES - 1 )    // 定时器服务任务优先级 最高
#define configTIMER_QUEUE_LENGTH                5                               // 定时器命令队列长度
#define configTIMER_TASK_STACK_DEPTH            ( configMINIMAL_STACK_SIZE * 2 )// 定时器服务任务栈

/*-----------------------------------------------------------
 * API 裁剪
 *----------------------------------------------------------*/
#define INCLUDE_vTaskPrioritySet                1
#define INCLUDE_uxTaskPriorityGet               1
#define INCLUDE_vTaskDelete                     1
#define INCLUDE_vTaskCleanUpResources           1
#define INCLUDE_vTaskSuspend                    1
#define INCLUDE_vTaskDelayUntil                 1
#define INCLUDE_vTaskDelay                      1
#define INCLUDE_eTaskGetState                   1
#define INCLUDE_xTimerPendFunctionCall          1
#define INCLUDE_xSemaphoreGetMutexHolder        1                               // SPI HAL 校验控制器锁的持有任务

/*-----------------------------------------------------------
 * Cortex-M 中断优先级配置
 * SR5E1E3 为 4 位优先级 (0-15) 与 __NVIC_PRIO_BITS 一致
 *----------------------------------------------------------*/
#ifdef __NVIC_PRIO_BITS
    #define configPRIO_BITS                     __NVIC_PRIO_BITS
#else
    #define configPRIO_BITS                     4
#endif

/* 最低中断优先级 数值最大 */
#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY         15

/* 允许调用 FreeRTOS FromISR API 的最高中断优先级 (数值 >= 4 的中断才可调用)
 * 注意 工程中无线串口 IRQ_PRIORITY_0 / 调试串口 IRQ_PRIORITY_1 / HRTIM IRQ_PRIORITY_3
 * 这些高优先级中断内禁止调用任何 FreeRTOS API */
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY    4

/* 内核自身中断优先级 PendSV 与 SysTick 使用最低优先级 */
#define configKERNEL_INTERRUPT_PRIORITY         ( configLIBRARY_LOWEST_INTERRUPT_PRIORITY << (8 - configPRIO_BITS) )
/* !!!! configMAX_SYSCALL_INTERRUPT_PRIORITY 不能为 0 !!!! */
#define configMAX_SYSCALL_INTERRUPT_PRIORITY    ( configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << (8 - configPRIO_BITS) )

/*-----------------------------------------------------------
 * 断言 开发阶段用于捕获非法调用 例如在中断中调用非 FromISR API
 *----------------------------------------------------------*/
#define configASSERT( x ) if( ( x ) == 0 ) { taskDISABLE_INTERRUPTS(); for( ;; ); }

/*-----------------------------------------------------------
 * 将 FreeRTOS 移植层中断入口映射到 CMSIS 标准名称
 * SDK 启动文件 vectors.S 中这三个符号均为弱定义 会被移植层覆盖
 *----------------------------------------------------------*/
#define xPortPendSVHandler                      PendSV_Handler
#define vPortSVCHandler                         SVC_Handler
#define xPortSysTickHandler                     SysTick_Handler

#endif /* __ASSEMBLER__ */

#endif /* FREERTOS_CONFIG_H */
