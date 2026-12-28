# ZFEVB-SR5E1E3 板级支持与网络验证

[驱动与引脚](driver_code/README.md) · [协议与接口](protocol_code/README.md) · [片内存储](device_code/README.md) · [RTOS 与网络联调](user_code/README.md) · [构建与移植](PORTING.md)

SR5E1E3 固件由父仓 [src/main.c](../src/main.c) 启动。父仓 [LAN8651 APP](../app/lan8651/) 通过 SPI4 驱动 MAC-PHY，持续收发以太网帧，使用 lwIP 提供 ICMP、UDP 回显和 TCP 诊断。单板提供复位和中断引脚、lwIP 移植、FreeRTOS 钩子及可选的片内 Data Flash 服务。默认启动流程不初始化 Flash。

## 快速上手

1. 准备 GNU Arm Embedded 10.3、GNU Make 和 GNU 命令行工具。板内附带所需的 StellarESDK 1.5.0 子集，工具链配置见 [PORTING.md](PORTING.md)。
2. 在父仓根目录执行 `make all BOARD=SR5E1E3`。输出固定在 `SR5E1E3/build/sr5e1/Config/core1/Debug/`，包括 `fireware.elf`、`fireware.hex` 和 `fireware.bin`。
3. 下载固件，连接 10BASE-T1S 对端，在同一网段使用不同的主机地址。执行 `ping 192.168.1.100`，向 UDP 端口 5000 发送短报文，核对原样回包。
4. 连接 TCP 端口 23，输入 `net` 查看器件 ID、链路和收发计数。命令及排查步骤见[网络联调](user_code/README.md)。若启动停止，先查看 [main.c](../src/main.c) 的 `s_bootStage`。

## 启动顺序

| 阶段 | 入口 | 工作内容 |
| --- | --- | --- |
| 复位 | [__early_init](driver_code/system_boot.c) | 暖复位时处理时钟切换，为重配 PLL 做准备 |
| 平台初始化 | [hal_platform_init](driver_code/platform_init.c) | 初始化时钟、GPIO、板级引脚、OSAL 和 TIM2 微秒时基，绑定 UART、CAN、SPI4 时钟 |
| 应用初始化 | [Applications_Init](../src/main.c) | 初始化 HOST 串口、CAN 和所选父仓应用 |
| 调度前 | [Lan8651App_Init](../app/lan8651/lan8651_app.c) | 绑定逻辑 SPI 通道并创建网络任务 |
| 调度后 | [LAN8651 APP](../app/lan8651/lan8651_app.c) | 复位 MAC-PHY，初始化 TC6 和 lwIP，持续处理收发与网络服务 |

`Lan8651App_Init()` 的返回值反映调度前的初始化结果。器件通信、链路和网络服务需在调度后分别确认。

## SPI 通道与传输方式

[APP_SPI_LAN8651](../app/spi_channels.h) 为逻辑通道 `0`。[spi_hw.c](../drivers/spi/spi_hw.c) 读取 [Board 表第 0 项](../bsp/board/zfevb_sr5e1e3/board_spi_config.h)，将 `instance = 4U` 和其它参数传给 [SPI HAL](../bsp/hal/include/hal_spi.h)。调度器运行后，TC6 的每笔事务都调用 [Spi_Transfer](../drivers/include/spi.h)。驱动负责任务互斥和超时，HAL 负责异步收发、片选和完成通知。

| 板表字段 | 默认值 | 可选配置 |
| --- | --- | --- |
| `tx_dma_channel` | `BOARD_DMA_NONE`，TX 中断 | 空闲的 DMA2 通道，例如 `9` |
| `rx_dma_channel` | `BOARD_DMA_NONE`，RX 中断 | 空闲的 DMA2 通道，例如 `8` |

两个方向可分别选择。使用双 DMA 时要指定不同的通道。修改板表后重新构建，APP 调用保持不变。SDK 管理 DMA1 的通道 0～7，父仓 HAL 管理 DMA2 的通道 8～15，SPI 与 UART 需避免重复占用。

## 目录与修改入口

| 功能 | 修改入口 | 重点核对 |
| --- | --- | --- |
| LAN8651 网络任务 | [父仓 APP](../app/lan8651/lan8651_app.c)、[SPI Driver](../drivers/spi/spi.c) | 网络参数、持续收发、事务长度和等待预算 |
| SPI 引脚、速率和传输方式 | [Board 表](../bsp/board/zfevb_sr5e1e3/board_spi_config.h)、[SR5E1 PORT](../bsp/hal/sr5e1/sr5e1_port.c) | 物理实例、分频、AF5 路由、片选和 DMA 资源 |
| 网络复位与中断 | [board.c](driver_code/board.c)、[Config.gpio](Config.gpio)、[Config.h](src-gen/Config.h) | PI1 低电平复位，PI0 下降沿中断，启动电平 |
| LAN8651 和 TC6 | [器件协议](../app/lan8651/lan8651_protocol.c)、[TC6 适配](../app/lan8651/oa_tc6/oa_tc6_port.c) | MAC、PLCA、寄存器访问、IRQ 通知 |
| UART 和 CAN | [父仓板表](../bsp/board/zfevb_sr5e1e3/)、[uart_config.c](driver_code/uart_config.c)、[can_config.c](driver_code/can_config.c) | HOST 串口及 CAN 逻辑通道、速率和接收过滤器 |
| 片内 Data Flash | [flash_backend.c](device_code/flash/flash_backend.c)、[flash_config.c](driver_code/flash_config.c) | 数据区块布局、编程页对齐、复合事务锁、掉电风险 |
| lwIP 与 TCP 诊断 | [lwipopts.h](protocol_code/lwip/port/lwipopts.h)、[父仓 CLI](../app/lan8651/lan8651_cli.c) | 协议配置、内存池、允许的命令 |
| 更换 MCU 或 SDK | [移植指南](PORTING.md)、[platform.mk](driver_code/platform.mk)、[时钟配置](clock_cfg.Sr5e1_clk) | 启动、链接、驱动移植与实板时序 |

## 新文件如何进入构建

[单板 Makefile](Makefile) 通过 `LAN8651_SRCS` 引入父仓 APP、器件协议、CLI 和 libtc6，并汇总 FreeRTOS 钩子、[协议清单](protocol_code/protocol.mk) 和 [Flash 清单](device_code/devices.mk)。[platform.mk](driver_code/platform.mk) 加入平台代码和父仓 HAL、Drivers，按目标文件设置头文件搜索范围，并接入 SDK 构建规则。

FreeRTOS V11.1.0 内核、GCC ARM_CM4F 移植和 [FreeRTOSConfig.h](FreeRTOS/config/FreeRTOSConfig.h) 由单板维护。父仓 HAL 不依赖 FreeRTOS。发布前请核对 [lwIP 许可](protocol_code/lwip/LICENSE-NOTE.md) 和 [Microchip 库许可](../app/lan8651/oa_tc6/LICENSE-NOTE.md)。
