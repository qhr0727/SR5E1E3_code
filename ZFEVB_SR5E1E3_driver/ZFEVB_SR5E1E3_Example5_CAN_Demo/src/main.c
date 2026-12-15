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
//      CAN test running.
// 
// 4.同时可以看到 RGB 的绿色 LED 呈呼吸灯闪烁
// 
// 5.使用 USB 转 CAN 模块或者其他 ZFEVB-SR5E1E3 开发板烧录本测试例程后
//  连接 CAN 总线接线端子 CAN 通信速率设置为 1Mbps 按下开发板上 C7 按键后
//  ZFEVB-SR5E1E3 开发板的 CAN 模块会发送一组数据 ID 为 0x7F0
//  如果接收到回传的数据则会通过串口输出
//      ID:0x7F0, data:.
//      0x**, 0x**, 0x**, 0x**,
//      0x**, 0x**, 0x**, 0x**,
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

    uint16  run_led_duty    = 0;
    uint16  send_led_duty   = 0;
    uint16  key_count_ms    = 0;

    debug_uart_init();                                                          // 以默认配置初始化调试输出串口
    system_rgb_pwm_init();                                                      // 初始化 RGB 灯配置
    can_module_init();
    printf("CAN test running.\r\n");

    for ( ; ; )
    {
        osal_delay_millisec(10U);
        run_led_duty = (100 > run_led_duty) ? (run_led_duty + 1) : (0);
        system_rgb_control(SYSTEM_LED_GREEN, run_led_duty);
        if(can_rx_flag)
        {
            printf("ID:0x%x, data:.\r\n", can_remote_id);
            printf("0x%x,0x%x,0x%x,0x%x,\r\n",
                can_receive_buffer[0], can_receive_buffer[1],
                can_receive_buffer[2], can_receive_buffer[3]);
            printf("0x%x,0x%x,0x%x,0x%x,\r\n",
                can_receive_buffer[4], can_receive_buffer[5],
                can_receive_buffer[6], can_receive_buffer[7]);
            osal_delay_millisec(100U);
            for(uint8 i = 0; 8 > i; i ++)
            {
                can_receive_buffer[i] ++;
            }
            can_send_frame(can_remote_id, can_receive_buffer);
            can_rx_flag = 0;
        }
        if(!gpio_read_pin(USER_KEY_C7))
        {
            if(key_count_ms ++ > 10)
            {
                send_led_duty = 100 - send_led_duty;
                system_rgb_control(SYSTEM_LED_RED, send_led_duty);
                key_count_ms = 0;
                can_remote_id = 0x7F0;
                for(uint8 i = 0; 8 > i; i ++)
                {
                    can_receive_buffer[i] = 0x30 + i;
                }
                can_send_frame(can_remote_id, can_receive_buffer);
            }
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
// 问题2：串口助手无数据
//      确认打开的是正确的 COM 口
// 
// 问题3：串口助手乱码
//      确认使用的是 460800 波特率
//      确认是 8bit 数据位 1bit 停止位 无校验格式
// 
// 问题2：CAN 通信无反应
//      必须使用 Type-C 连接开发板供电 或通过 5V 引脚供电 否则 CAN 收发器不工作
//      ID 仅匹配 0x7F0 其余 ID 不匹配 除非修改 canconfig.h 中的 ID 定义
//      检查是否连接牢固 是否将开关拨动到 120R 端接电阻一侧
// 

