/*
 * rtos_demo.c
 *
 * FreeRTOS 基础并发演示
 * 任务 1  红色 RGB 灯 500ms 周期闪烁
 * 任务 2  调试串口 1000ms 周期打印心跳与系统节拍
 * 两个任务周期不同 可直观验证抢占式调度与延时阻塞
 */

#include "rtos_demo.h"

#include "driver_headfile.h"

#include "net_stack.h"

#define LOG_PERIOD_MS   5000                                                    // 心跳日志周期 原 1s 降为 5s

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     LED 闪烁任务
// 参数说明     *arg            任务参数 未使用
// 返回参数     void            无返回值
// 使用示例     由 rtos_demo_start 创建
// 备注信息     使用 vTaskDelayUntil 实现固定周期 不受任务执行时间影响
//-------------------------------------------------------------------------------------------------------------------
static void rtos_led_task (void *arg)
{
    (void)arg;
    TickType_t last_wake_time = xTaskGetTickCount();
    uint8_t brightness = 100;

    for( ; ; )
    {
        system_rgb_control(SYSTEM_LED_RED, brightness);                         // 亮度 100 最亮 0 熄灭
        brightness = (100 == brightness) ? (0) : (100);
        vTaskDelayUntil(&last_wake_time, pdMS_TO_TICKS(500U));                  // 阻塞 500ms 期间 CPU 交给其他任务
    }
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     日志心跳任务
// 参数说明     *arg            任务参数 未使用
// 返回参数     void            无返回值
// 使用示例     由 rtos_demo_start 创建
// 备注信息     osal_get_tick 在 FreeRTOS 下即系统节拍计数 1ms 加 1
//-------------------------------------------------------------------------------------------------------------------
static void rtos_log_task (void *arg)
{
    (void)arg;
    TickType_t last_wake_time = xTaskGetTickCount();

    for( ; ; )
    {
        printf("[RTOS] log task alive, tick = %lu\r\n", (unsigned long)osal_get_tick());
        vTaskDelayUntil(&last_wake_time, pdMS_TO_TICKS(LOG_PERIOD_MS));         // 阻塞 5s
    }
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     栈溢出钩子函数
// 参数说明     xTask           溢出任务句柄
// 参数说明     *pcTaskName     溢出任务名称
// 返回参数     void            无返回值
// 使用示例     configCHECK_FOR_STACK_OVERFLOW 为 2 时由内核自动调用
// 备注信息     检测到栈溢出后打印任务名并停机 便于调试定位
//-------------------------------------------------------------------------------------------------------------------
void vApplicationStackOverflowHook (TaskHandle_t xTask, char *pcTaskName)
{
    (void)xTask;
    printf("[RTOS] stack overflow in task: %s\r\n", pcTaskName);
    taskDISABLE_INTERRUPTS();
    for( ; ; )
    {
    }
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     静态分配支持回调 空闲任务与定时器任务的 TCB/栈由工程提供
// 备注信息     configSUPPORT_STATIC_ALLOCATION=1 时内核强制要求
//              静态栈不占 heap_4 堆 减轻 lwIP 动态内存压力
//-------------------------------------------------------------------------------------------------------------------
static StaticTask_t rtos_idle_tcb;
static StackType_t  rtos_idle_stack[configMINIMAL_STACK_SIZE];
static StaticTask_t rtos_timer_tcb;
static StackType_t  rtos_timer_stack[configTIMER_TASK_STACK_DEPTH];

void vApplicationGetIdleTaskMemory (StaticTask_t **ppxIdleTaskTCBBuffer,
                                    StackType_t **ppxIdleTaskStackBuffer,
                                    uint32_t *pulIdleTaskStackSize)
{
    *ppxIdleTaskTCBBuffer   = &rtos_idle_tcb;
    *ppxIdleTaskStackBuffer = rtos_idle_stack;
    *pulIdleTaskStackSize   = configMINIMAL_STACK_SIZE;
}

void vApplicationGetTimerTaskMemory (StaticTask_t **ppxTimerTaskTCBBuffer,
                                     StackType_t **ppxTimerTaskStackBuffer,
                                     uint32_t *pulTimerTaskStackSize)
{
    *ppxTimerTaskTCBBuffer   = &rtos_timer_tcb;
    *ppxTimerTaskStackBuffer = rtos_timer_stack;
    *pulTimerTaskStackSize   = configTIMER_TASK_STACK_DEPTH;
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     创建演示任务并启动 FreeRTOS 调度器
// 参数说明     void            无参数
// 返回参数     void            无返回值
// 使用示例     rtos_demo_start();
// 备注信息     调度器启动后不会返回 main 的后续代码仅在启动失败时执行
//-------------------------------------------------------------------------------------------------------------------
void rtos_demo_start (void)
{
    BaseType_t result;

    result = xTaskCreate(rtos_led_task,                                         // 任务函数
                         "led_task",                                            // 任务名 最长 9 字符
                         512,                                                   // 栈深度 512 字 = 2KB
                         NULL,                                                  // 任务参数
                         2,                                                     // 优先级 2 高于日志任务
                         NULL);                                                 // 任务句柄 不需要保存
    if(pdPASS != result)
    {
        printf("[RTOS] create led task failed\r\n");
        for( ; ; )
        {
        }
    }

    result = xTaskCreate(rtos_log_task,                                         // 任务函数
                         "log_task",                                            // 任务名
                         1024,                                                  // 栈深度 1024 字 = 4KB printf 需要较大栈
                         NULL,                                                  // 任务参数
                         1,                                                     // 优先级 1
                         NULL);                                                 // 任务句柄
    if(pdPASS != result)
    {
        printf("[RTOS] create log task failed\r\n");
        for( ; ; )
        {
        }
    }

    net_stack_start();                                                        // lwIP 初始化 + 网络/UDP回显/远程CLI 任务

    printf("[RTOS] starting scheduler...\r\n");
    vTaskStartScheduler();                                                      // 启动调度器 内核自动创建空闲任务与定时器任务

    /* 正常情况不会执行到这里 到这里说明堆空间不足以创建空闲任务或定时器任务 */
    printf("[RTOS] scheduler start failed\r\n");
    for( ; ; )
    {
    }
}