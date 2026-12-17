/*
 * rtos_demo.h
 *
 * FreeRTOS 基础并发演示
 * 创建两个任务验证调度器正常运行 后续可在此基础上扩展内存管理 / 命令行等功能
 */

#ifndef USER_CODE_RTOS_DEMO_H_
#define USER_CODE_RTOS_DEMO_H_

#include "FreeRTOS.h"
#include "task.h"

void rtos_demo_start (void);

#endif /* USER_CODE_RTOS_DEMO_H_ */