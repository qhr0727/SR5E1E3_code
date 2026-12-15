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
//      接入 WIRLESS_UART 模块


// *************************** 例程测试说明 ***************************
// 1.正常连接供电后 编译本示例程序 然后按照调试说明手册步骤进行烧录调试
// 
// 2.同时使用逐飞助手或其他串口助手打开 StellarLINK 的 COM 虚拟串口 波特率设置为 460800
// 
// 3.运行本示例程序 可以在逐飞助手或其他串口助手看到串口传输的消息：
//      WIRLESS_UART test running.
// 
// 4.额外打开一个逐飞助手 并打开无线串口 USB 端对应的 COM 口 波特率设置为 460800
//  可以在 示波器 界面看到数据波形 打开拓展工具的 开启调参功能
//  调整参数时可以看到数据波形变化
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

    system_rgb_pwm_init();                                                      // 初始化 RGB 灯配置
    debug_uart_init();                                                          // 以默认配置初始化调试输出串口
    
    wireless_uart_init();
    seekfree_assistant_interface_init(SEEKFREE_ASSISTANT_WIRELESS_UART);
    wireless_uart_write_string("WIRLESS_UART test running.\r\n");
    printf("WIRLESS_UART test running.\r\n");

    seekfree_assistant_oscilloscope_data.channel_num = 8;
    for ( ; ; )
    {
        osal_delay_millisec(50);
        seekfree_assistant_data_analysis();
        for(uint8 i = 0; 8 > i; i ++)
        {
            if(seekfree_assistant_parameter_update_flag[i])
            {
                printf("Data[%d] updata: %4.6f.\r\n", i, seekfree_assistant_parameter[i]);
                seekfree_assistant_oscilloscope_data.data[i] = seekfree_assistant_parameter[i];
                seekfree_assistant_parameter_update_flag[i] = 0;
            }
        }
        seekfree_assistant_oscilloscope_send(&seekfree_assistant_oscilloscope_data);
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
// 问题4：无线串口模块数据乱码
//      确认使用的是 460800 波特率
//      确认是 8bit 数据位 1bit 停止位 无校验格式
// 
// 问题5：无线串口模块无数据
//      确认打开的是正确的 COM 口
//      确认两个模块配置正确
// 
