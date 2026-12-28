# ZFEVB-SR5E1E3 板级驱动与应用

[驱动与引脚](driver_code/README.md) · [协议与接口](protocol_code/README.md) · [器件与存储](device_code/README.md) · [任务与 CLI](user_code/README.md) · [构建与移植](PORTING.md)

SR5E1E3 固件使用父仓 [src/main.c](../src/main.c) 和 FreeRTOS。LAN8651 测试任务通过父仓 SPI Driver 初始化 TC6、重复读取器件 ID。片内 Data Flash 单独初始化。**默认入口不启动单板的 lwIP、UDP 回显、串口 CLI 或 TCP CLI。** 验证 SPI 时只需连接 LAN8651，无需 10BASE-T1S 对端。

## 快速上手

1. 准备 GNU Arm Embedded 10.3、GNU Make 和 GNU 命令行工具。板内附带所需的 StellarESDK 1.5.0 子集，工具链配置见 [PORTING.md](PORTING.md)。
2. 在父仓根目录执行 `make all BOARD=SR5E1E3`。输出固定在 `SR5E1E3/build/sr5e1/Config/core1/Debug/`，包括 `fireware.elf`、`fireware.hex` 和 `fireware.bin`。
3. 下载固件后检查 UART3（460800、8N1）和调试器中的初始化结果。测试通过时可见 `[SPI] LAN8651 passed DEVID=0x...`。若启动停止，先查看 [main.c](../src/main.c) 的 `s_bootStage`。
4. 使用逻辑分析仪核对 SPI4 的 PG5/SCK、PG6/MISO、PG7/MOSI 和 PG8/CS。每次事务应只有一次低有效片选，模式为 Mode 0，8 位，MSB 优先，实际 SCK 不超过 15 MHz。

## 启动顺序

| 阶段 | 入口 | 工作内容 |
| --- | --- | --- |
| 复位 | [__early_init](driver_code/system_boot.c) | 暖复位时处理时钟切换，为重配 PLL 做准备 |
| 平台初始化 | [hal_platform_init](driver_code/platform_init.c) | 初始化时钟、GPIO、板级引脚、OSAL 和 TIM2 微秒时基，绑定 UART、CAN、SPI4 时钟 |
| 应用初始化 | [Applications_Init](../src/main.c) | 初始化 HOST 串口、CAN 和所选父仓应用 |
| 调度前 | [devices_storage_init](device_code/devices.c) | 准备片内 Data Flash 存储服务，与 SPI 互相独立 |
| 调度前 | [Lan8651SpiTest_Init](../app/labs/lan8651_spi_test.c) | 绑定逻辑 SPI 通道并创建静态测试任务 |
| 调度后 | LAN8651 测试任务 | 在任务上下文复位 MAC-PHY，执行 TC6 初始化并重复读取器件 ID |

`s_storageInit == 0` 表示存储就绪，`s_spiTestInit == pdPASS` 表示 SPI 绑定及测试任务创建成功。TC6 和设备 ID 的验证结果由任务另行上报。两项服务的初始化失败均不会阻止父仓既有任务启动。

要停用 SPI 测试或存储服务，在父仓 [main.c](../src/main.c) 中移除对应的 `Lan8651SpiTest_Init()` 或 `devices_storage_init()` 调用并重新构建即可。两项初始化互相独立。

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
| SPI 测试 | [父仓 APP](../app/labs/lan8651_spi_test.c)、[SPI Driver](../drivers/spi/spi.c) | 静态任务、完整收发长度、等待预算 |
| SPI 引脚、速率和传输方式 | [Board 表](../bsp/board/zfevb_sr5e1e3/board_spi_config.h)、[SR5E1 PORT](../bsp/hal/sr5e1/sr5e1_port.c) | 物理实例、分频、AF5 路由、片选和 DMA 资源 |
| 网络复位与中断 | [board.c](driver_code/board.c)、[Config.gpio](Config.gpio)、[Config.h](src-gen/Config.h) | PI1 低电平复位，PI0 下降沿中断，启动电平 |
| LAN8651 和 TC6 | [器件驱动](device_code/lan8651/lan8651.c)、[TC6 适配](device_code/lan8651/oa_tc6/oa_tc6_port.c) | MAC、PLCA、寄存器访问、IRQ 通知 |
| UART 和 CAN | [父仓板表](../bsp/board/zfevb_sr5e1e3/)、[uart_config.c](driver_code/uart_config.c)、[can_config.c](driver_code/can_config.c) | HOST 串口及 CAN 逻辑通道、速率和接收过滤器 |
| 片内 Data Flash | [flash_backend.c](device_code/flash/flash_backend.c)、[flash_config.c](driver_code/flash_config.c) | 数据区块布局、编程页对齐、复合事务锁、掉电风险 |
| 板级网络演示 | [net_stack.c](user_code/net_stack.c)、[cli.c](user_code/cli.c)、[cli_tcp.h](user_code/cli_tcp.h) | 任务启动、网段和端口、命令权限 |
| 更换 MCU 或 SDK | [移植指南](PORTING.md)、[platform.mk](driver_code/platform.mk)、[时钟配置](clock_cfg.Sr5e1_clk) | 启动、链接、驱动移植与实板时序 |

## 新文件如何进入构建

[单板 Makefile](Makefile) 汇总父仓应用、单板任务、[协议清单](protocol_code/protocol.mk) 和 [器件清单](device_code/devices.mk)。[platform.mk](driver_code/platform.mk) 加入平台代码和父仓 HAL、Drivers，按目标文件设置头文件搜索范围，并接入 SDK 构建规则。新增源文件需写入所属清单。

FreeRTOS V11.1.0 内核、GCC ARM_CM4F 移植和 [FreeRTOSConfig.h](FreeRTOS/config/FreeRTOSConfig.h) 由单板维护。父仓 HAL 不依赖 FreeRTOS。发布前请核对 [lwIP 许可](protocol_code/lwip/LICENSE-NOTE.md) 和 [Microchip 库许可](device_code/lan8651/oa_tc6/LICENSE-NOTE.md)。
