# ZFEVB-SR5E1E3 驱动层

[工程首页](../README.md) · [构建与移植指南](../PORTING.md)

本目录提供平台初始化、单板适配和构建配置。父仓 Drivers 按 [Board 配置](../../bsp/board/zfevb_sr5e1e3/) 绑定 UART、CAN、SPI 和 GPIO 逻辑通道。上电时的引脚状态由 [Config.gpio](../Config.gpio) 生成到 [Config.h](../src-gen/Config.h)。更换 MCU 从 [platform.mk](platform.mk) 入手。

## 接口与实现

| 上层使用的接口 | 实现位置 | 主要职责 |
| --- | --- | --- |
| [hal_platform.h](../../bsp/hal/include/hal_platform.h) | [platform_init.c](platform_init.c) | 平台初始化、读取复位标志和请求系统复位 |
| [GPIO 驱动](../../drivers/include/gpio_driver.h) | [GPIO 通道绑定](../../drivers/gpio/gpio_hw.c)、[SR5E1 GPIO PORT](../../bsp/hal/sr5e1/sr5e1_gpio.c) | 按板表绑定独立引脚，控制电平和外部中断 |
| [SPI 驱动](../../drivers/include/spi.h) | [SPI 通道绑定](../../drivers/spi/spi_hw.c)、[SR5E1 SPI PORT](../../bsp/hal/sr5e1/sr5e1_spi_config.c) | 按板表绑定实例、片选和引脚，分别选择收发中断或 DMA |
| [CAN 驱动](../../drivers/include/can.h) | [CAN 通道绑定](../../drivers/can/can_hw.c)、[SR5E1 CAN PORT](../../bsp/hal/sr5e1/sr5e1_can.c) | 按板表绑定 CAN1，按应用设置过滤器，完成收发和分发 |
| [UART 驱动](../../drivers/include/uart.h) | [UART 通道绑定](../../drivers/uart/uart_hw.c)、[SR5E1 UART PORT](../../bsp/hal/sr5e1/sr5e1_uart_config.c) | 将 HOST 通道绑定到 UART3，供父仓应用收发 |
| C 库输出与堆 | [syscalls.c](syscalls.c) | `_write` 复用 HOST 发送队列，`_sbrk` 限定在链接脚本预留的 C 库堆区间 |
| [flash_storage.h](flash_storage.h) | [flash_config.c](flash_config.c) | 按需初始化 Data Flash，负责解锁、页编程、块擦除和递归事务锁 |
| 启动与调度 | [system_boot.c](system_boot.c)、[FreeRTOSConfig.h](../FreeRTOS/config/FreeRTOSConfig.h) | 暖复位处理、系统节拍、堆和中断优先级配置 |

[父仓 LAN8651 协议](../../app/lan8651/lan8651_protocol.c) 通过 [APP_SPI_LAN8651](../../app/spi_channels.h) 和 `Spi_Transfer()` 发起事务。驱动负责锁和等待，底层 [SPI HAL](../../bsp/hal/include/hal_spi.h) 负责异步收发、中断和片选。[GPIO 板表](../../bsp/board/zfevb_sr5e1e3/board_gpio_config.h) 将复位输出映射到 PI1，中断输入映射到 PI0。PI0 下降沿通过 [TC6 回调](../../app/lan8651/oa_tc6/oa_tc6_port.c) 唤醒网络任务，任务等待 1 ms 超时后也会读取 IRQ 电平。

## 从复位到任务运行

1. SDK 启动代码调用 `__early_init()`。它尝试将系统时钟切回 IRCOSC，确认切换成功后关闭 PLL0 和 PLL1，供后续时钟初始化重新配置。
2. [hal_platform_init()](platform_init.c) 经 `test_env_init()` 初始化时钟、GPIO、板级默认引脚、IRQ 和 OSAL，再由 `SR5E1_PortInit()` 绑定 UART、CAN 时钟和 TIM2 时基，由 `SR5E1_SpiBindClock()` 绑定 SPI4 时钟。
3. 父仓 [main.c](../../src/main.c) 完成 HOST 串口、CAN 和所选应用的初始化。随后 [Lan8651App_Init()](../../app/lan8651/lan8651_app.c) 调用一次 `Spi_InitHardware(APP_SPI_LAN8651)`，并创建网络任务。初始化失败时不启动调度器。
4. 调度后由网络任务使用 `Gpio_Write()` 和 FreeRTOS 的 `vTaskDelay()` 控制 LAN8651 复位时序，再通过 `Spi_Transfer()` 执行 TC6 初始化并持续处理网络报文。单板无需另起网卡任务。

## 当前板级资源

| 用途 | 控制器 | 引脚和方向 | 默认配置 |
| --- | --- | --- | --- |
| 调试串口 | UART3 | PE9 接收，PE10 发送 | 460800，8N1，IRQ 优先级 4 |
| 数据存储 | 片内 Data Flash | 0x08F00000，64KB | 4×16KB 块，16 字节编程页，默认不初始化存储服务 |
| 三色灯 | TIM3 通道 1 至 3 | PG14 红，PG15 绿，PH0 蓝 | 默认未初始化。PWM 初始化后可调亮度 0 至 100 |
| CAN | CAN1 | PA4 接收，PA5 发送 | 经典 CAN，1 Mbit/s，IRQ 优先级 4 |
| 网络端口 | SPI4，AF5 | PG5 为 SCK，PG6 为 MISO，PG7 为 MOSI，PG8 为低有效 CS | 主机，模式 0，8 位，MSB 优先，SCK 上限 15 MHz，双向中断 |
| 网络辅助信号 | GPIO，EXTI0 | PI1 复位输出，PI0 中断输入 | 低电平复位，下降沿中断，优先级 6 |

**上电电平。** [Config.gpio](../Config.gpio) 将 PG6、PG8 和 PI0 设为上拉输入。SPI PORT 初始化时先预置 PG8 为高电平，再切换到输出模式。接入新板时应检查从上电到首笔事务之间的片选和复位波形。

**外部中断。** [platform.mk](platform.mk) 保留 SDK GPIO 供上电配置和 PWM 等模块使用，关闭 SDK EXTI 驱动。父仓 [GPIO PORT](../../bsp/hal/sr5e1/sr5e1_gpio.c) 统一管理 EXTI0～15。LAN8651 使用 EXTI0（`Vector58`）。[电机保护输入](motor_exti_config.c) 保留原有的初始化、回调注册和中断开关接口，内部也通过父仓 GPIO Driver 绑定 PI3 和 PI5。

### SPI 收发方式

在 [board_spi_config.h](../../bsp/board/zfevb_sr5e1e3/board_spi_config.h) 中分别配置 `tx_dma_channel` 和 `rx_dma_channel`。每个方向填 `BOARD_DMA_NONE` 使用中断，填可用的 DMA 逻辑通道号使用 DMA。两个方向都使用 DMA 时必须分配不同通道。例如，TX 填 9、RX 填 8 即为 DMA2 Stream1 发送、Stream0 接收。指定通道不可用时初始化失败。

本板在 [platform.mk](platform.mk) 中将 DMA1 的通道 0 至 7 和中断向量留给 SDK 定时器、ADC 等模块。SDK 的任意通道申请也只会选择 DMA1。父仓 HAL 独占 DMA2 的通道 8 至 15 和中断向量，供 SPI、UART 等外设分配。两侧共享 DMAMUX1 时钟，SDK 释放最后一条 DMA1 通道时仍需保留该时钟。

## 已编译但默认启动流程未调用的模块

| 功能 | 初始化入口 | 启用前检查 |
| --- | --- | --- |
| RGB PWM | [system_rgb_pwm_init()](system_init.c) | 确认 TIM3 和输出引脚空闲，初始化后使用 `system_rgb_control()` 控制亮度 |
| 电机 PWM | [hrtimer_init()](hrtim_pwm.c) | HRTIM1 输出、死区和保护状态。初始化会使能 PWM 输出 |
| 模拟采样 | [sradc_init()](sradc_sample.c) | ADC2、ADC3、ADC4 的采样通道与 DMA 资源 |
| 周期中断 | [timts_pit_ms_init()](timts_pit.c) | TIM_TS 时钟、周期参数和回调 |
| 电机保护输入 | [motor_exti_init()](motor_exti_config.c) | PI3、PI5 上升沿，最低优先级 15，默认回调为空。PI5 与 EXTI6～9 共用中断向量 |
| 硬件三角函数 | [system_cordic_default_init()](system_init.c) | CORDIC 模式、角度和定点数范围 |

平台构建选项决定可链接的 SDK 模块。启用上述功能时，还需安排初始化顺序和资源分配。
跨平台能力按父仓 [架构准则](../../docs/架构准则.md) 放入通用 Drivers 和芯片 HAL。

## 片内 Data Flash

[flash_storage.h](flash_storage.h) 声明片内 Data Flash 的原始操作，[flash_config.c](flash_config.c) 调用 SDK 的 C55 SSD 驱动。默认启动不访问这块存储。数据区基址为 `0x08F00000`，共 64 KiB。读写参数 `addr` 为区内字节偏移，从 0 开始。初始化、读写和擦除成功返回 0，失败返回 -1。

| 调用 | 使用约定 |
| --- | --- |
| `flash_storage_init()` | 创建递归互斥锁，解锁 4 个数据块并回读锁状态。初始化本身不擦写数据 |
| `flash_storage_capacity()` | 初始化成功后返回 65536 字节，未就绪时返回 0 |
| `flash_storage_read(addr, buf, len)` | 长度须大于 0，范围不得超过数据区 |
| `flash_storage_erase_block(block)` | 块号 0～3，每次擦除整个 16 KiB 块 |
| `flash_storage_write(addr, buf, len)` | 在已擦除的页中按 16 字节编程并校验。写入范围外的同页字节必须保持 `0xFF` |

仅在任务中调用。单次读、写和擦除在驱动内持锁。复合操作须在同一任务中成对调用 `flash_storage_acquire()` 和 `flash_storage_release()`。SSD 采用同步忙等，块擦除耗时较长。**写入不会自动擦除或恢复原数据。** 擦写中途掉电可能造成数据丢失，实板验证请使用已备份的专用测试块。

## 调整资源

1. **调整引脚或控制器。** 在父仓 Board 表中配置实例和信号引脚，确认目标 PORT 支持该映射，并同步检查网络复位和中断引脚。
2. **检查生成配置。** 通过 StellarStudio 更新 [Config.gpio](../Config.gpio) 或 [时钟配置](../clock_cfg.Sr5e1_clk)，重新生成并核对 [引脚](../src-gen/Config.h) 和 [时钟树](../src-gen/sr5e1/clock.h)。手工修改生成文件可能在下次生成时丢失。
3. **核对中断优先级。** 当前 FreeRTOS 配置允许数值为 4 至 15 的中断使用相应的 `FromISR` 接口。UART3 的优先级为 4（任务侧临界区可屏蔽，保护接收环的排空与指针推进），HRTIM1 配置为 3，其回调中应避免调用内核 API。
4. **验证实际速率。** SPI4 使用 PCLK2。SPI PORT 选择同时满足板表和控制器上限的最快二次幂分频，改动后用逻辑分析仪核对。

### 运行约束

- SPI 使用 8 位主机全双工传输。每次 `Spi_Transfer()` 在同一片选周期内完成收发，获取互斥锁和等待传输完成共用一份超时预算。单次长度受驱动和 HAL 容量共同限制。
- CAN 逻辑总线 0 绑定 CAN1。默认 CyberGear 应用在 [BoardCan_Init()](../../app/protocol/board_can.c) 中配置扩展帧过滤器，应用订阅所需的报文。移植时结合 [CAN 板表](../../bsp/board/zfevb_sr5e1e3/board_can_config.h) 检查位速率和接收 FIFO 深度。
- UART3 通过父仓 UART 驱动收发，默认收发均使用中断。详见 [board_uart_config.h](../../bsp/board/zfevb_sr5e1e3/board_uart_config.h)。
- C 库输出依赖应用已绑定的 [HOST 逻辑通道](../../app/uart_channels.h)。`_write` 仅在调度器运行中的任务上下文提交数据，队列满时可能短写或失败。调度前、中断中和栈溢出时使用调试器查看状态。
- 当前系统节拍为 1 ms，FreeRTOS 堆为 48 KiB。更换内核移植或调整频率后，复核超时换算、任务栈和堆余量。

## 更换 MCU

1. 以 [platform.mk](platform.mk) 为参考，接入目标 SDK、启动文件、链接脚本、时钟、引脚和 FreeRTOS 移植。新平台可通过 `make PLATFORM_MK=path/to/platform.mk all` 选用。
2. 保留根 [Makefile](../Makefile) 提供的上层源码和头文件路径。沿用分层头文件搜索范围，避免上层依赖厂商 SDK。
3. 按父仓 HAL 接口实现 GPIO、SPI、UART、CAN 和 DMA 的目标 PORT。先打通启动、串口和节拍，再逐项接入总线。根据目标芯片的复位域重新设计启动钩子和复位请求。
4. 核对链接映射文件中的中断向量、任务栈、堆和静态缓冲区。确认内存布局符合目标芯片的 RAM 和 Flash 容量。

## 验收

检查目标旁的 `.d` 文件，确认父仓 GPIO 和 SPI 驱动均通过板表绑定引脚，应用不依赖 SDK 私有头。检查 EXTI0、SPI4、DMA1 和 DMA2 中断向量归属。用目标板对应的固件完成以下检查。

- 冷启动后确认调试器中的 `s_bootStage` 和 HOST 串口收发。在允许重启的环境验证暖复位后仍能启动调度器。
- 用 CAN 对端发送符合当前过滤规则的报文，验证收发与无帧超时。连续接收时关注队列溢出。
- 测量 SPI 时钟、片选建立与保持时间，验证超时后片选恢复高电平，下一笔事务可正常完成。
- 观察 LAN8651 复位和中断波形。按[网络联调](../README.md#网络联调)检查 ping、UDP 回显和 TCP 23 的 `net` 计数。另行启用存储时，在专用测试块验证擦除、写入和回读。
