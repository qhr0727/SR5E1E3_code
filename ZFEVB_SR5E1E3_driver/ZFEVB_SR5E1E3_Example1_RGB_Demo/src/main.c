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

#include <test_env.h>

#include "driver_headfile.h"

// 打开新的工程或者工程移动了位置务必执行以下操作
// 第一步 关闭所有打开的文件
// 第二步 project->clean  等待下方进度条走完


// *************************** 例程硬件连接说明 ***************************
//      使用 Type-C 连接开发板供电 再使用 StellarLINK 连接调试接口即可
//      使用 Type-C 连接开发板供电 再使用 StellarLINK 连接调试接口即可
//      使用 Type-C 连接开发板供电 再使用 StellarLINK 连接调试接口即可


// *************************** 例程测试说明 ***************************
// 1.正常连接供电后 编译本示例程序 然后按照调试说明手册步骤进行烧录调试
// 
// 2.运行本示例程序 可以看到 RGB LED 变换颜色
// 
// 如果发现现象与说明严重不符 请参照本文件最下方 例程常见问题说明 进行排查


//-------------------------------------------------------------------------------------------------------------------
// 函数简介     主函数
// 参数说明     void            无参数
// 返回参数     void            无返回值
// 使用示例
// 备注信息
//-------------------------------------------------------------------------------------------------------------------
int main (void)
{
    osal_sys_unlock();                                                          // 启用所有中断

    test_env_init((TestInit_t)(                                                 // 这个接口用于开启 SDK 的默认设置
        TEST_INIT_CLOCK    |                                                    // 默认时钟配置 应用 StellarStudio 的 clock_cfg.Sr5e1_clk 文件
        TEST_INIT_GPIO     |                                                    // 这里其实只是开启了 GPIO 的时钟 而不是配置 GPIO 设置
        TEST_INIT_BOARD    |                                                    // 默认引脚配置 应用 StellarStudio 的 Config.gpio 文件
        TEST_INIT_IRQ      |                                                    // 启用中断
        TEST_INIT_OSAL));                                                       // 启用 OSAL 组件 主要是初始化 Systick 的延时与计数

    // RGB-LED 示例控制变量
    uint8_t                 led_brightness_max      = 30;                       // 最大亮度限制在 30%
    int8_t                  led_brightness[3]       = {0,0,0};                  // 初始亮度为 0
    uint8_t                 led_brightness_dir[3]   = {1,1,1};                  // 初始亮度步进方向
    uint8_t                 led_brightness_diff[3]  = {2,3,5};                  // 设置的亮度步进值
    system_led_channle_enum led_channel_index[3]    = {SYSTEM_LED_RED,SYSTEM_LED_GREEN,SYSTEM_LED_BLUE};

    debug_uart_init();                                                          // 以默认配置初始化调试输出串口
    system_rgb_pwm_init();                                                      // 初始化 RGB 灯配置
    printf("RGB LED test running.\r\n");

    for( ; ; )                                                                  // 主循环的代码就是控制各个 LED 呼吸亮灭
    {
        osal_delay_millisec(200U);
        for(uint8_t i = 0; 3 > i; i ++)
        {
            if(led_brightness_dir[i])
            {
                led_brightness[i] += led_brightness_diff[i];
                if(led_brightness_max <= led_brightness[i])
                {
                    led_brightness[i] = led_brightness_max;
                    led_brightness_dir[i] = 0;
                }
            }
            else
            {
                led_brightness[i] -= led_brightness_diff[i];
                if(0 >= led_brightness[i])
                {
                    led_brightness[i] = 0;
                    led_brightness_dir[i] = 1;
                }
            }
            system_rgb_control(led_channel_index[i], led_brightness[i]);        // 通过这个接口更新亮度 参数是通道和亮度百分比数值
        }
    }
}

// *************************** 例程常见问题说明 ***************************
// 遇到问题时请按照以下问题检查列表检查
// 
// 问题1：调试报错
//      按照调试说明手册进行问题排查
//      务必确认连接正常 无短路与断路等问题
// 
