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
// 2.同时使用逐飞助手或其他串口助手打开 StellarLINK 的 COM 虚拟串口 波特率设置为 460800
// 
// 3.运行本示例程序 可以在逐飞助手或其他串口助手看到串口传输的消息：
//      KEY EXTI test running.
// 
// 4.同时可以看到 RGB 的绿色 LED 呈呼吸灯闪烁
// 
// 5.按下开发板上按键 松开时会可以在逐飞助手或其他串口助手上看到如下消息 (x=[1-4])：
//      key[x]_exti_handler.
// 
// 如果发现现象与说明严重不符 请参照本文件最下方 例程常见问题说明 进行排查


void key1_exti_handler (void);
void key2_exti_handler (void);
void key3_exti_handler (void);
void key4_exti_handler (void);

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

    debug_uart_init();                                                          // 以默认配置初始化调试输出串口

    void (*callback[4])(void) = {
        key1_exti_handler, key2_exti_handler,
        key3_exti_handler, key4_exti_handler };
    // 按键引脚已经由 test_env_init 按照 Config.gpio 进行初始化
    // 此处将按键 C7/8/9/10 对应的 EXTI 中断配置
    // 先配置对应 Line 为中断 上升沿触发 也就是松发
    // 然后来源选择 C 端口 最后配置优先级和回调函数
    for(uint8_t i = 0; 4 > i; i ++)
    {
        exti_set_line   (EXTI_LINE_7 + i, EXTI_MODE_INTERRUPT, EXTI_TRIGGER_RISING);
        exti_set_port   (EXTI_LINE_7 + i, GPIO_PORT_C);
        exti_set_irq    (EXTI_LINE_7 + i, IRQ_MIN_PRIORITY, callback[i]);
    }
    system_rgb_pwm_init();                                                      // 初始化 RGB 灯配置
    printf("KEY EXTI test running.\r\n");

    uint16_t led_brightness = 0;
    for ( ; ; )
    {
        osal_delay_millisec(10U);
        led_brightness = (200 > led_brightness) ? (led_brightness + 1) : (1);
        system_rgb_control(SYSTEM_LED_GREEN, (100 > led_brightness) ? (led_brightness) : (200 - led_brightness));
    }
}

// *************************** 例程常见问题说明 ***************************
// 遇到问题时请按照以下问题检查列表检查
// 
// 问题1：调试报错
//      按照调试说明手册进行问题排查
//      务必确认连接正常 无短路与断路等问题
// 
// 问题2：串口助手无数据
//      确认打开的是正确的 COM 口
// 
// 问题3：串口助手乱码
//      确认使用的是 460800 波特率
//      确认是 8bit 数据位 1bit 停止位 无校验格式
// 
// 问题4：按键按下无反应
//      可能按键稍有接触不良或者按下时间过短
// 

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     按键外部中断触发函数
// 参数说明     void            无参数
// 返回参数     void            无返回值
// 使用示例
// 备注信息
//-------------------------------------------------------------------------------------------------------------------
void key1_exti_handler (void)
{
    printf("key1_exti_handler.\r\n");
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     按键外部中断触发函数
// 参数说明     void            无参数
// 返回参数     void            无返回值
// 使用示例
// 备注信息
//-------------------------------------------------------------------------------------------------------------------
void key2_exti_handler (void)
{
    printf("key2_exti_handler.\r\n");
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     按键外部中断触发函数
// 参数说明     void            无参数
// 返回参数     void            无返回值
// 使用示例
// 备注信息
//-------------------------------------------------------------------------------------------------------------------
void key3_exti_handler (void)
{
    printf("key3_exti_handler.\r\n");
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     按键外部中断触发函数
// 参数说明     void            无参数
// 返回参数     void            无返回值
// 使用示例
// 备注信息
//-------------------------------------------------------------------------------------------------------------------
void key4_exti_handler (void)
{
    printf("key4_exti_handler.\r\n");
}
