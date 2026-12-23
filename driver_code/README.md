# ZFEVB-SR5E1E3 驱动层

[工程首页](../README.md) · [构建与移植指南](../PORTING.md)

本目录负责把逻辑端口和板级服务映射到 SR5E1E3 的控制器、引脚和中断。
换接线先查 [BSP board pinmux](../BSP/bsp_board_pinmux.h)、[BSP device map](../BSP/bsp_board_devices.h) 和生成的 [Config.h](../src-gen/Config.h)，换 MCU 从 [platform.mk](platform.mk) 入手。

## 接口与实现

| 上层使用的接口 | 本层实现 | 主要职责 |
| --- | --- | --- |
| [hal_board.h](../protocol_code/hal_board.h) | [board.c](board.c) | 板级初始化、LED、控制台、时间、复位、网络辅助引脚和 CAN 后端选择 |
| [共享 SPI HAL](../../HAL/landtower_hal_spi.h) | [BSP/bsp_spi_port.c](../BSP/bsp_spi_port.c) | 由设备映射选择实例和 CS，由 pinmux 资源表提供 SCK/MISO/MOSI，提供分频、帧宽、片选、DMA 和超时恢复 |
| [can_protocol.h](../protocol_code/can_protocol.h) | [can_config.c](can_config.c) | 实现 `canp_can1_ops`，转换 CAN 帧、设置过滤器、处理中断和队列 |
| [uart_protocol.h](../protocol_code/uart_protocol.h) | [uart_config.c](uart_config.c) | 实现控制台端口：SDK 缓冲接收环 + 临界区排空计数，轮询发送，`_write`/`_sbrk` 重定向，保留 `debug_uart_*` 兼容层 |
| [flash_storage.h](../protocol_code/flash_storage.h) | [flash_config.c](flash_config.c) | 实现 Data Flash 服务：解锁、页合并暂存编程、块擦除、递归事务锁 |
| 标准输出和控制台输入 | [uart_config.c](uart_config.c) | 通过 `_write` 重定向输出，接收中断填充 256 字节环形缓冲 |
| 启动与调度 | [system_boot.c](system_boot.c)、[FreeRTOSConfig.h](FreeRTOSConfig.h) | 暖复位处理、系统节拍、堆和中断优先级配置 |

[driver_headfile.h](driver_headfile.h) 仅供平台内部使用。器件代码通过 [landtower_hal_spi.h](../../HAL/landtower_hal_spi.h) 的 `hal_spi_*` 发起事务。
SDK 私有头、外设实例指针和寄存器访问都留在本层。

## 从复位到任务运行

1. SDK 启动代码调用 `__early_init()`。它尝试将系统时钟切回 IRCOSC，确认切换成功后关闭 PLL0 和 PLL1，供后续时钟初始化重新配置。
2. [main.c](../src/main.c) 调用 `hal_board_init()`。平台先调用 `osal_sys_unlock()`，经 `test_env_init()` 初始化时钟、GPIO、板级默认引脚、IRQ 和 OSAL，再经 `uart_protocol_init()` 启动 UART3 和 TIM3 的 RGB PWM。
3. `canp_init(hal_can(), CANP_DEFAULT_BITRATE)` 启动 CAN1，`flash_storage_init()` 初始化并解锁 Data Flash。失败时打印启动告警，继续执行 [devices_init()](../device_code/devices.c)。只有 `WITH_FRAM=1` 或 `WITH_FLASH=1` 时才在此阶段初始化对应存储后端。
4. [rtos_demo_start()](../user_code/rtos_demo.c) 创建任务并启动调度器。启用网卡时，[网络任务](../user_code/net_stack.c) 调用 `t1s_init()`，由器件驱动初始化网络 SPI、复位和中断。网卡关闭时仍轮询串口 CLI。

存储初始化早于调度器启动。此时系统节拍可能不前进，SPI 单次硬件等待还设有轮询次数上限。
需要 `hal_delay_ms()` 的操作应在调度器启动后执行。

## 当前板级资源

| 用途 | 控制器 | 引脚和方向 | 默认配置 |
| --- | --- | --- | --- |
| 调试串口 | UART3 | PE9 接收，PE10 发送 | 460800，8N1，IRQ 优先级 4 |
| 数据存储 | 片内 Data Flash | 0x08F00000，64KB | 4×16KB 块，16 字节编程页，启动时解锁 |
| 三色灯 | TIM3 通道 1 至 3 | PG14 红，PG15 绿，PH0 蓝 | 亮度 0 至 100，启动时全灭 |
| CAN | CAN1 | PA4 接收，PA5 发送 | 经典 CAN，1 Mbit/s，IRQ 优先级 4 |
| 网络端口 | SPI4，AF5（可切 SPI2） | SPI4 为 PG5/PG6/PG7，SPI2 为 PG11/PF2/PF3，PG8 为设备 CS | 由 `LANDTOWER_NET_SPI_INSTANCE` 选择 |
| 网络辅助信号 | GPIO，EXTI0 | PI1 复位输出，PI0 中断输入 | 低电平复位，下降沿中断，优先级 6 |
| 存储端口 | SPI1，AF5 | PE7 SCK，PE6 MISO，PE5 MOSI，PE8 为设备 CS | 由 `BSP_SPI1_INSTANCE_ENABLE` 和设备配置选择 |

**注意上电和运行时的引脚复用。** [Config.gpio](../Config.gpio) 生成的初始配置将 PG6 用作 LCD 复位、PG8 用作编码器片选、PI0 和 PI1 用作电机指示灯、PE8 用作软件 I²C 数据线。
端口初始化会改写相应引脚。接入新板时要确认上电到端口初始化之间的电平，也要排查旧功能与新器件是否在电气上共用这些管脚。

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

1. **调整引脚或控制器。** 先在 BSP pinmux 资源表登记物理实例引脚，再在 BSP device map 选择设备使用的控制器和 CS/IRQ/RESET。通过 `BSP_SPIx_INSTANCE_ENABLE`、`BSP_CANx_INSTANCE_ENABLE`、`BSP_UARTx_INSTANCE_ENABLE` 使能实例。不要在 LAN8651、FRAM 等设备驱动中定义 SCK/MISO/MOSI。
2. **检查生成配置。** 通过 StellarStudio 更新 [Config.gpio](../Config.gpio) 或 [时钟配置](../clock_cfg.Sr5e1_clk)，重新生成并核对 [引脚](../src-gen/Config.h) 和 [时钟树](../src-gen/sr5e1/clock.h)。手工修改生成文件可能在下次生成时丢失。
3. **核对中断优先级。** 当前 FreeRTOS 配置允许数值为 4 至 15 的中断使用相应的 `FromISR` 接口。UART3 的优先级为 4（任务侧临界区可屏蔽，保护接收环的排空与指针推进），HRTIM1 配置为 3，其回调中应避免调用内核 API。
4. **验证实际速率。** SPI 驱动读取控制器输入时钟，选择同时满足器件和控制器上限的最快二次幂分频。当前 SPI1 和 SPI4 使用 PCLK2。推算频率见 [移植指南](../PORTING.md)，改动后用逻辑分析仪核对。

### 运行约束

- 两个 SPI 设备各占一个控制器。平台为每个控制器提供总线锁，HAL 在锁内应用设备配置并执行整条消息。共享控制器的设备应挂载到同一个总线对象。
- SPI 采用同步阻塞轮询，支持主机模式的 8 位和 16 位帧，长度统一按字节计，16 位缓冲要求双字节对齐且长度为偶数。事务失败后停止硬件访问缓冲区并恢复控制器，HAL 释放片选和锁。旧数组包装接口已移除。
- CAN 默认接收标准帧和扩展帧。静态队列深度为 16 帧，队满时丢弃新帧。追加过滤条件时需同时检查已有的全通过滤器，重启控制器会短暂中断收发。
- UART 接收用 SDK INT_BUFF_SYNC 连续环形缓冲（SDK 中断末尾无条件写回 CR1，回调内重挂载会被覆盖，故不用逐字节回调方案）。读取在临界区内按环指针计算实际字节数，不调用 `uart_read`（其返回值恒为请求长度）。环满丢最旧字节。
- Data Flash 操作为 SSD 同步忙等，持递归事务锁期间其他任务可运行但同类调用被阻塞；擦除 16KB 块耗时较长，禁止 ISR 调用。写入目标页须已擦除，页合并要求范围外字节为 0xFF。
- 当前系统节拍为 1 ms，FreeRTOS 堆为 48 KiB。更换内核移植或调整频率后，复核超时换算、任务栈和堆余量。

## 更换 MCU

1. 以 [platform.mk](platform.mk) 为参考，接入目标 SDK、启动文件、链接脚本、时钟、引脚和 FreeRTOS 移植。新平台可通过 `make PLATFORM_MK=path/to/platform.mk all` 选用。
2. 保留根 [Makefile](../Makefile) 提供的上层源码、头文件路径和器件选择宏。沿用分层头文件搜索范围，避免上层依赖厂商 SDK。
3. 按本页接口表实现板级服务、共享 SPI HAL 的平台回调和 CAN。先打通启动、串口和节拍，再逐项接入总线。根据目标芯片的复位域重新设计启动钩子和复位请求。
4. 核对链接映射文件中的中断向量、任务栈、堆和静态缓冲区。确认内存布局符合目标芯片的 RAM 和 Flash 容量。

## 验收

按[构建与移植指南](../PORTING.md)依次构建网卡与存储的四种组合。检查驱动层生成的 `.d` 文件，确认没有引入器件或应用头文件。用目标板对应的固件完成以下检查。

- 冷启动后确认串口日志、红灯亮度变化和 `ver` 输出。在允许重启的测试环境验证暖复位后仍能进入 CLI。
- 用 CAN 对端验证标准帧收发与 `can rx 100` 无帧超时。连续接收时关注队列溢出。
- 测量 SPI 时钟、片选建立与保持时间，验证超时后片选恢复高电平，下一笔事务可正常完成。
- 网卡启用时观察复位和中断波形，检查 `net` 计数及实际吞吐量。存储启用时在专用测试区验证跨块读写。
