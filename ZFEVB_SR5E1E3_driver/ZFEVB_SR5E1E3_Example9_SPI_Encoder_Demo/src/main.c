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
//      将 ZEEVB-SR5E1E3 开发板与对应的无刷驱动板对接 并接上对应的无刷电机
//      
//      使用 3S 锂电池 连接无刷驱动板供电 再使用 StellarLINK 连接调试接口
//      使用 3S 锂电池 连接无刷驱动板供电 再使用 StellarLINK 连接调试接口
//      使用 3S 锂电池 连接无刷驱动板供电 再使用 StellarLINK 连接调试接口
//      


// *************************** 例程测试说明 ***************************
// 1.正常连接供电后 编译本示例程序 然后按照调试说明手册步骤进行烧录调试
// 
// 2.同时使用逐飞助手或其他串口助手打开 StellarLINK 的 COM 虚拟串口 波特率设置为 460800
// 
// 3.运行本示例程序 可以在逐飞助手或其他串口助手看到串口传输的消息：
//      SPI_ENCODER test running.
// 
// 4.每 500ms 可以看到串口输出的无刷电机绝对值编码器输出的角度信息与偏移角度
//      ENC location:xxx.xxx, xxx.xxx.
//      ENC offset:xxx.xxx, xxx.xxx.
// 
// 如果发现现象与说明严重不符 请参照本文件最下方 例程常见问题说明 进行排查


#define     PIT_COUNT_MAX       ( 1000U )
#define     PIT_PERIOD_MS       ( 100U )

void pit_spi_enc_handler (tim_ts_driver_t *tdp);

uint16_t    pit_count   = PIT_PERIOD_MS;
uint8_t     pit_flag    = 0;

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
    spi_encoder_init();
    timts_set_callback(pit_spi_enc_handler);
    timts_pit_ms_init(PIT_PERIOD_MS);
    printf("SPI_ENCODER test running.\r\n");

    while(1)
    {
        if(pit_flag && 0 == pit_count % 500)
        {
            printf("\r\n");
            printf("ENC location:%3.3f, %3.3f.\r\n", spi_encoder_now_angle[0], spi_encoder_now_angle[1]);
            printf("ENC offset:%3.3f, %3.3f.\r\n",
                    spi_encoder_get_offset(SPI_ENCODER_MOTOR1),
                    spi_encoder_get_offset(SPI_ENCODER_MOTOR2));
            pit_flag = 0;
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
// 问题4：编码器无数据
//      确认连接正确  无短路与断路等问题
//      确认 3S 锂电池供电正常
// 

void pit_spi_enc_handler (tim_ts_driver_t *tdp)
{
    (void)tdp;
    pit_flag = 1;
    pit_count = (PIT_COUNT_MAX > pit_count) ? (pit_count + PIT_PERIOD_MS)  : (PIT_PERIOD_MS);
    spi_encoder_get_location(SPI_ENCODER_MOTOR1);
    spi_encoder_get_location(SPI_ENCODER_MOTOR2);
}
