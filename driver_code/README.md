# ZFEVB-SR5E1E3 驱动层

[工程首页](../README.md) · [构建与移植指南](../PORTING.md)

本目录负责把逻辑端口和板级服务映射到 SR5E1E3 的控制器、引脚和中断。
串口、CAN 和 SPI 接线见父仓 [Board 配置](../../bsp/board/zfevb_sr5e1e3/)。LAN8651 的复位和中断引脚由 [Config.gpio](../Config.gpio) 生成到 [Config.h](../src-gen/Config.h)，[board.c](board.c) 负责配置 GPIO 和 EXTI。更换 MCU 从 [platform.mk](platform.mk) 入手。

## 接口与实现

| 上层使用的接口 | 本层实现 | 主要职责 |
| --- | --- | --- |
| [hal_board.h](../protocol_code/hal_board.h) | [board.c](board.c) | 板级初始化、LED、控制台、时间、复位、网络辅助引脚和 CAN 后端选择 |
| [SPI 驱动](../../drivers/include/spi.h) | [SPI 通道绑定](../../drivers/spi/spi_hw.c)、[SR5E1 SPI PORT](../../bsp/hal/sr5e1/sr5e1_spi_config.c) | 按板表绑定实例、片选和引脚，分别选择收发中断或 DMA |
| [can_protocol.h](../protocol_code/can_protocol.h) | [can_config.c](can_config.c) | 实现 `canp_can1_ops`，转换 CAN 帧、设置过滤器、处理中断和队列 |
| [uart_protocol.h](../protocol_code/uart_protocol.h) | [uart_config.c](uart_config.c) | 实现控制台端口：父仓 UART Driver 收发、`_write`/`_sbrk` 重定向 |
| [flash_storage.h](../protocol_code/flash_storage.h) | [flash_config.c](flash_config.c) | 实现 Data Flash 服务：解锁、页合并暂存编程、块擦除、递归事务锁 |
| 标准输出和控制台输入 | [uart_config.c](uart_config.c) | 通过 `_write` 重定向输出，接收中断填充 256 字节环形缓冲 |
| 启动与调度 | [system_boot.c](system_boot.c)、[FreeRTOSConfig.h](../FreeRTOS/config/FreeRTOSConfig.h) | 暖复位处理、系统节拍、堆和中断优先级配置 |

LAN8651 通过 [APP_SPI_LAN8651](../../app/spi_channels.h) 和 `Spi_Transfer()` 发起事务。
驱动负责锁和等待，底层 [SPI HAL](../../bsp/hal/include/hal_spi.h) 负责异步收发、中断和片选。

## 从复位到任务运行

1. SDK 启动代码调用 `__early_init()`。它尝试将系统时钟切回 IRCOSC，确认切换成功后关闭 PLL0 和 PLL1，供后续时钟初始化重新配置。
2. [hal_platform_init()](platform_init.c) 经 `test_env_init()` 初始化时钟、GPIO、板级默认引脚、IRQ 和 OSAL，再由 `SR5E1_PortInit()` 绑定 UART、CAN 时钟和 TIM2 时基，由 `SR5E1_SpiBindClock()` 绑定 SPI4 时钟。
3. 板级演示仍可使用 `hal_board_init()`，它在平台初始化后开启 UART3 控制台和 TIM3 的 RGB PWM。共用入口可直接使用平台 HAL，让应用自行初始化 UART 和 CAN。

调度器启动前调用一次 `Spi_InitHardware(APP_SPI_LAN8651)`。在调度器启动后的任务中使用 `Spi_Transfer()` 和 `hal_delay_ms()`。

## 当前板级资源

| 用途 | 控制器 | 引脚和方向 | 默认配置 |
| --- | --- | --- | --- |
| 调试串口 | UART3 | PE9 接收，PE10 发送 | 460800，8N1，IRQ 优先级 4 |
| 数据存储 | 片内 Data Flash | 0x08F00000，64KB | 4×16KB 块，16 字节编程页，默认不初始化存储服务 |
| 三色灯 | TIM3 通道 1 至 3 | PG14 红，PG15 绿，PH0 蓝 | 亮度 0 至 100，启动时全灭 |
| CAN | CAN1 | PA4 接收，PA5 发送 | 经典 CAN，1 Mbit/s，IRQ 优先级 4 |
| 网络端口 | SPI4，AF5 | PG5 为 SCK，PG6 为 MISO，PG7 为 MOSI，PG8 为低有效 CS | 主机，模式 0，8 位，MSB 优先，SCK 上限 15 MHz，双向中断 |
| 网络辅助信号 | GPIO，EXTI0 | PI1 复位输出，PI0 中断输入 | 低电平复位，下降沿中断，优先级 6 |

**上电电平。** [Config.gpio](../Config.gpio) 将 PG6、PG8 和 PI0 设为上拉输入。SPI PORT 初始化时先预置 PG8 为高电平，再切换到输出模式。接入新板时应检查从上电到首笔事务之间的片选和复位波形。

### SPI 收发方式

在 [board_spi_config.h](../../bsp/board/zfevb_sr5e1e3/board_spi_config.h) 中分别配置 `tx_dma_channel` 和 `rx_dma_channel`。每个方向填 `BOARD_DMA_NONE` 使用中断，填可用的 DMA 逻辑通道号使用 DMA。两个方向都使用 DMA 时必须分配不同通道。例如，TX 填 9、RX 填 8 即为 DMA2 Stream1 发送、Stream0 接收。指定通道不可用时初始化失败。

本板在 [platform.mk](platform.mk) 中将 DMA1 的通道 0 至 7 和中断向量留给 SDK 定时器、ADC 等模块。SDK 的任意通道申请也只会选择 DMA1。父仓 HAL 独占 DMA2 的通道 8 至 15 和中断向量，供 SPI、UART 等外设分配。两侧共享 DMAMUX1 时钟，SDK 释放最后一条 DMA1 通道时仍需保留该时钟。

## 已编译但默认启动流程未调用的模块

| 功能 | 初始化入口 | 启用前检查 |
| --- | --- | --- |
| 电机 PWM | [hrtimer_init()](hrtim_pwm.c) | HRTIM1 输出、死区和保护状态。初始化会使能 PWM 输出 |
| 模拟采样 | [sradc_init()](sradc_sample.c) | ADC2、ADC3、ADC4 的采样通道与 DMA 资源 |
| 周期中断 | [timts_pit_ms_init()](timts_pit.c) | TIM_TS 时钟、周期参数和回调 |
| 电机保护输入 | [motor_exti_init()](motor_exti_config.c) | PI3、PI5 上升沿和保护回调。默认回调为空 |
| 硬件三角函数 | [system_cordic_default_init()](system_init.c) | CORDIC 模式、角度和定点数范围 |

平台构建选项决定可链接的 SDK 模块。启用上述功能时，还需安排初始化顺序和资源分配。
若应用要跨平台使用这些能力，先在协议层定义独立于 MCU 的接口，再由本层接入。

## 调整资源

1. **调整引脚或控制器。** 在父仓 Board 表中配置实例和信号引脚，确认目标 PORT 支持该映射，并同步检查网络复位和中断引脚。
2. **检查生成配置。** 通过 StellarStudio 更新 [Config.gpio](../Config.gpio) 或 [时钟配置](../clock_cfg.Sr5e1_clk)，重新生成并核对 [引脚](../src-gen/Config.h) 和 [时钟树](../src-gen/sr5e1/clock.h)。手工修改生成文件可能在下次生成时丢失。
3. **核对中断优先级。** 当前 FreeRTOS 配置允许数值为 4 至 15 的中断使用相应的 `FromISR` 接口。UART3 的优先级为 4（任务侧临界区可屏蔽，保护接收环的排空与指针推进），HRTIM1 配置为 3，其回调中应避免调用内核 API。
4. **验证实际速率。** SPI4 使用 PCLK2。SPI PORT 选择同时满足板表和控制器上限的最快二次幂分频，改动后用逻辑分析仪核对。

### 运行约束

- SPI 使用 8 位主机全双工传输。每次 `Spi_Transfer()` 在同一片选周期内完成收发，获取互斥锁和等待传输完成共用一份超时预算。单次长度受驱动和 HAL 容量共同限制。
- CAN 默认接收标准帧和扩展帧。静态队列深度为 16 帧，队满时丢弃新帧。追加过滤条件时需同时检查已有的全通过滤器，重启控制器会短暂中断收发。
- UART3 通过父仓 UART 驱动收发，默认收发均使用中断。详见 [board_uart_config.h](../../bsp/board/zfevb_sr5e1e3/board_uart_config.h)。
- Data Flash 操作为 SSD 同步忙等，持递归事务锁期间其他任务可运行但同类调用被阻塞；擦除 16KB 块耗时较长，禁止 ISR 调用。写入目标页须已擦除，页合并要求范围外字节为 0xFF。
- 当前系统节拍为 1 ms，FreeRTOS 堆为 48 KiB。更换内核移植或调整频率后，复核超时换算、任务栈和堆余量。

## 更换 MCU

1. 以 [platform.mk](platform.mk) 为参考，接入目标 SDK、启动文件、链接脚本、时钟、引脚和 FreeRTOS 移植。新平台可通过 `make PLATFORM_MK=path/to/platform.mk all` 选用。
2. 保留根 [Makefile](../Makefile) 提供的上层源码和头文件路径。沿用分层头文件搜索范围，避免上层依赖厂商 SDK。
3. 按父仓 HAL 接口实现 SPI、UART、CAN 和 DMA 的目标 PORT。先打通启动、串口和节拍，再逐项接入总线。根据目标芯片的复位域重新设计启动钩子和复位请求。
4. 核对链接映射文件中的中断向量、任务栈、堆和静态缓冲区。确认内存布局符合目标芯片的 RAM 和 Flash 容量。

## 验收

检查驱动层的 `.d` 文件，确认没有引入器件或应用头文件。检查 SPI4、DMA1 和 DMA2 中断向量归属。用目标板对应的固件完成以下检查。

- 冷启动后确认串口日志、红灯亮度变化和 `ver` 输出。在允许重启的测试环境验证暖复位后仍能进入 CLI。
- 用 CAN 对端验证标准帧收发与 `can rx 100` 无帧超时。连续接收时关注队列溢出。
- 测量 SPI 时钟、片选建立与保持时间，验证超时后片选恢复高电平，下一笔事务可正常完成。
- 网卡启用时观察复位和中断波形，检查 `net` 计数及实际吞吐量。存储启用时在专用测试区验证跨块读写。
