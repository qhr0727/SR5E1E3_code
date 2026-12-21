/****************************************************************************
*
* Copyright (c) 2023 STMicroelectronics - All Rights Reserved
*
* License terms: STMicroelectronics Proprietary in accordance with licensing
* terms SLA0098 at www.st.com.
*
* THIS SOFTWARE IS DISTRIBUTED "AS IS," AND ALL WARRANTIES ARE DISCLAIMED,
* INCLUDING MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE.
*
* EVALUATION ONLY - NOT FOR USE IN PRODUCTION
*****************************************************************************/

#include <stdio.h>

#include "hal_board.h"
#include "flash_storage.h"
#include "devices.h"
#include "rtos_demo.h"

int main (void)
{
    hal_board_init();
    if (canp_init(hal_can(), CANP_DEFAULT_BITRATE) != 0)
    {
        printf("[BOOT] CAN unavailable\r\n");
    }
    if (flash_storage_init() != 0)
    {
        printf("[BOOT] flash unavailable\r\n");
    }
    devices_init();

    printf("Running111.\r\n");

    rtos_demo_start();                                                          // 创建演示任务并启动 FreeRTOS 调度器 正常情况下不会返回

    for( ; ; )                                                                  // 调度器启动失败才会执行到这里
    {
    }
}
