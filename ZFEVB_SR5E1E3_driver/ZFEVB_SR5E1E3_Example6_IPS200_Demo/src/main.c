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
//      使用 Type-C 连接开发板供电 再使用 StellarLINK 连接调试接口
//      使用 Type-C 连接开发板供电 再使用 StellarLINK 连接调试接口
//      使用 Type-C 连接开发板供电 再使用 StellarLINK 连接调试接口
//      
//      接入 IPS200-SPI 串口屏幕 仅支持 SPI 屏幕


// *************************** 例程测试说明 ***************************
// 1.正常连接供电后 编译本示例程序 然后按照调试说明手册步骤进行烧录调试
// 
// 2.同时使用逐飞助手或其他串口助手打开 StellarLINK 的 COM 虚拟串口 波特率设置为 460800
// 
// 3.运行本示例程序 可以在逐飞助手或其他串口助手看到串口传输的消息：
//      IPS200 test running.
// 
// 4.随后看到 IPS200 屏幕的显示循环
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

    uint16 data[128];
    int16 data_index = 0;
    uint16 display_index = 0;
    for( ; 64 > data_index; data_index ++)
    {
        data[data_index] = data_index;
    }
    for(data_index = 64; 128 > data_index; data_index ++)
    {
        data[data_index] = 128 - data_index;
    }

    ips200_set_dir(IPS200_PORTAIT);
    ips200_set_font(IPS200_8X16_FONT);
    ips200_set_color(RGB565_RED, RGB565_BLACK);
    ips200_init();
    debug_uart_init();                                                          // 以默认配置初始化调试输出串口
    printf("IPS200 test running.\r\n");

    for ( ; ; )
    {
        // 显示的 flaot 数据 最多显示 8bit 位整数 最多显示 6bit 位小数
        ips200_show_float(  0,  16 * display_index   ,   -13.141592,     1, 6); // 显示 float 数据 1bit 整数 6bit 小数 应当显示 -3.141592 总共会有 9 个字符的显示占位
        ips200_show_float( 80,  16 * display_index ++,   13.141592,      8, 4); // 显示 float 数据 8bit 整数 4bit 小数 应当显示 13.1415 总共会有 14 个字符的显示占位 后面会有 5 个字符的空白占位

        ips200_show_int(    0,  16 * display_index   ,   -127,           2);    // 显示 int8 数据
        ips200_show_uint(  80,  16 * display_index ++,   255,            4);    // 显示 uint8 数据

        ips200_show_int(    0,  16 * display_index   ,  -32768,          4);    // 显示 int16 数据
        ips200_show_uint(  80,  16 * display_index ++,  65535,           6);    // 显示 uint16 数据

        ips200_show_int(    0,  16 * display_index   ,  -2147483648,     8);    // 显示 int32 数据 8bit 整数 应当显示 -47483648
        ips200_show_uint(  80,  16 * display_index ++,  4294967295,      8);    // 显示 uint32 数据 10bit 整数 应当显示 4294967295

        osal_delay_millisec(1000);

        ips200_full(RGB565_GRAY);
        ips200_show_wave(88, 144, data, 128, 64,  64, 32);                      // 显示一个三角波形 波形宽度 128 波形最大值 64 显示宽度 64 显示最大值 32
        osal_delay_millisec(1000);
        ips200_full(RGB565_GRAY);
        ips200_show_wave(56, 128, data, 128, 64, 128, 64);                      // 显示一个三角波形 波形宽度 128 波形最大值 64 显示宽度 128 显示最大值 64
        osal_delay_millisec(1000);

        // 使用画线函数 从顶上两个角画射线
        ips200_clear();
        for(data_index = 0; 240 > data_index; data_index += 10)
        {
            ips200_draw_line(0, 0, data_index, 320 - 1, RGB565_66CCFF);
            osal_delay_millisec(20);
        }
        ips200_draw_line(0, 0, 240 - 1, 320 - 1, RGB565_66CCFF);
        for(data_index = 310; 0 <= data_index; data_index -= 10)
        {
            ips200_draw_line(0, 0, 240 - 1, data_index, RGB565_66CCFF);
            osal_delay_millisec(20);
        }

        ips200_draw_line(240 - 1, 0, 239, 320 - 1, RGB565_66CCFF);
        for(data_index = 230; 0 <= data_index; data_index -= 10)
        {
            ips200_draw_line(240 - 1, 0, data_index, 320 - 1, RGB565_66CCFF);
            osal_delay_millisec(20);
        }
        ips200_draw_line(240 - 1, 0, 0, 320 - 1, RGB565_66CCFF);
        for(data_index = 310; 0 <= data_index; data_index -= 10)
        {
            ips200_draw_line(240 - 1, 0, 0, data_index, RGB565_66CCFF);
            osal_delay_millisec(20);
        }
        osal_delay_millisec(1000);

        ips200_full(RGB565_RED);
        osal_delay_millisec(500);
        ips200_full(RGB565_GREEN);
        osal_delay_millisec(500);
        ips200_full(RGB565_BLUE);
        osal_delay_millisec(500);
        ips200_full(RGB565_WHITE);
        osal_delay_millisec(500);
        // 此处编写需要循环执行的代码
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
// 问题2：屏幕无显示
//      确认正确接入 无虚接 错位等
//      确认屏幕类型正确 不支持 IPS200 并口屏幕
// 
