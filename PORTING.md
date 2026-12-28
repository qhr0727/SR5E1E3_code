# 构建、移植与验收

[工程首页](README.md) · [驱动与引脚](driver_code/README.md) · [片内存储](driver_code/README.md#片内-data-flash) · [网络联调](README.md#网络联调)

## 在父仓构建

板内 `SDK/ZFEVB_SR5E1E3/` 提供 StellarESDK 1.5.0 模块和 CommonBuild 资源。命令行环境需要 GNU Arm Embedded 10.3、GNU Make 和 SDK 使用的 GNU 工具，包括 `pwd`、`tr`、`find`、`sed`、`rm` 和 `mkdir`。

在 Windows 上使用 StellarStudio 配套的 Make 时，将 `HostTools/CoreUtils/bin` 加入 `PATH`。单板 [platform.mk](driver_code/platform.mk) 会在同一工具包下查找 GNU Arm Embedded 10.3。使用独立工具链时，将其 `bin` 目录加入 `PATH` 或指定 `STELLAR_E_SDK_TOOLCHAIN_PATH`。在**父仓根目录**执行以下命令。

```powershell
make all BOARD=SR5E1E3
```

若需指定工具链，使用 `make all BOARD=SR5E1E3 STELLAR_E_SDK_TOOLCHAIN_PATH=D:/toolchains/arm-gnu-10.3/bin`。更换 SDK 时可指定 `STELLAR_E_SDK_RELATIVE_PATH`，并按当前 SDK 的中断和 DMA 资源分配核对新版本。

产物固定在 `SR5E1E3/build/sr5e1/Config/core1/Debug/`。调试器加载 `fireware.elf`，下载文件为 `fireware.hex` 和 `fireware.bin`。SDK 在单板根目录维护链接清单 `c_objs.lst`，避免同时对同一单板目录发起多次构建。

[单板 Makefile](Makefile) 通过 `COMMON_ROOT` 和 `vpath` 引入父仓 [main.c](../src/main.c) 及 APP。[platform.mk](driver_code/platform.mk) 汇总 [driver_code](driver_code/) 中的单板源文件，选择父仓 SR5E1 HAL、SPI/GPIO/CAN/UART Drivers 和本板 Board 表。对象文件和依赖文件保存在单板构建目录。

## 启动与内存布局

父仓 [main.c](../src/main.c) 在 `Applications_Init()` 中调用 [Lan8651App_Init()](../app/lan8651/lan8651_app.c) 绑定逻辑 SPI 通道并创建网络任务。此调用失败时停在 `BOOT_APPLICATIONS`，调度器不会启动。成功后由父仓入口启动调度器，网络任务复位 LAN8651，执行 TC6 初始化，持续向 lwIP 投递收到的帧。默认入口不初始化片内 Data Flash。

[单板 Makefile](Makefile) 的 `LAN8651_SRCS` 从父仓 [app/lan8651](../app/lan8651/) 引入应用、协议、TC6 和 TCP 诊断。父仓 [lwip.mk](../app/lan8651/lwip/lwip.mk) 维护 lwIP 源文件清单和头文件目录，[lwipopts.h](../app/lan8651/lwip/port/lwipopts.h) 配置协议和缓冲池。[TC6 适配](../app/lan8651/oa_tc6/oa_tc6_port.c) 将收到的分片按偏移写入同一条 `PBUF_POOL` 缓冲链。完整帧经 `tcpip_input()` 投递成功后由 lwIP 接管，失败时由 TC6 适配层释放。

[FreeRTOSConfig.h](FreeRTOS/config/FreeRTOSConfig.h) 配置 48 KiB 的 FreeRTOS 堆，由 `heap_4.c` 在 SRAM1 分配。lwIP 的动态内存与 FreeRTOS 共用此堆。SPI DMA 缓冲区也位于 SRAM1。

启用 `configKERNEL_PROVIDED_STATIC_MEMORY = 1` 后，[FreeRTOS 内核](FreeRTOS/Source/tasks.c) 提供空闲任务和软件定时器任务的静态栈与控制块。父仓 [vApplicationStackOverflowHook()](../app/app_freertos/app_freertos.c) 在检测到任务栈溢出时按内核优先级阈值屏蔽中断并停在循环中。调试时可在此处设置断点。

## SPI4、片选与中断

[APP_SPI_LAN8651](../app/spi_channels.h) 表示逻辑通道 0。[spi_hw.c](../drivers/spi/spi_hw.c) 读取 [board_spi_config.h](../bsp/board/zfevb_sr5e1e3/board_spi_config.h) 中第 0 项，将 `instance = 4U` 及板级参数传给 [SPI HAL](../bsp/hal/include/hal_spi.h)。APP 和 TC6 适配通过 [Spi_Transfer](../drivers/include/spi.h) 访问已绑定的通道。

[GPIO 逻辑通道](../app/gpio_channels.h) 中的 `APP_GPIO_LAN8651_RST` 和 `APP_GPIO_LAN8651_IRQ` 分别对应复位和中断信号。[gpio_hw.c](../drivers/gpio/gpio_hw.c) 从 [GPIO 板表](../bsp/board/zfevb_sr5e1e3/board_gpio_config.h) 读取引脚和默认配置，交给 [SR5E1 GPIO PORT](../bsp/hal/sr5e1/sr5e1_gpio.c) 操作硬件。PG8 片选仍由 SPI PORT 管理。

[platform.mk](driver_code/platform.mk) 保留 SDK GPIO 供启动和 PWM 等模块使用，关闭 SDK EXTI 驱动。父仓 GPIO PORT 通过 `SR5E1_EnableIrq()` 和 `SR5E1_DisableIrq()` 管理 EXTI0～15 的中断向量。EXTI5～9 和 EXTI10～15 各自共用一个向量，同组的优先级须一致。可选的 [电机保护输入](driver_code/motor_exti_config.c) 也使用父仓 GPIO 驱动。

SDK 的 COMP 和 RTC 默认关闭，两者依赖 SDK EXTI。将来启用时需适配各自使用的中断线，并确保 EXTI0～15 的向量仅由一个模块定义。

| 信号或资源 | 单板配置 |
| --- | --- |
| 时钟和数据 | PG5/SCK、PG6/MISO、PG7/MOSI，AF5，Mode 0，8 位，MSB 优先 |
| 软件片选 | PG8 低有效，启动时上拉输入，PORT 预置高电平后切为输出 |
| LAN8651 辅助引脚 | PI1 低电平复位，PI0 上拉输入，EXTI0 下降沿中断，优先级 6 |
| SPI4 中断 | `Vector110`，板表优先级 4 |
| TX/RX 默认方式 | `tx_dma_channel` 和 `rx_dma_channel` 均为 `BOARD_DMA_NONE`，分别使用中断 |
| DMA 示例 | TX 逻辑通道 9 对应 DMA2 Stream1、请求 107、`Vector124`。RX 逻辑通道 8 对应 DMA2 Stream0、请求 106、`Vector120` |

[平台初始化](driver_code/platform_init.c) 通过 `SR5E1_SpiBindClock(CLOCK_SPI4CLK)` 传入内核时钟。[时钟树](src-gen/sr5e1/clock.h) 将 SPI4 接到 PCLK2。输入为 150 MHz 时，15 MHz 上限对应 16 分频和 **9.375 MHz** 的理论 SCK。`hal_spi_get_config()` 返回请求上限，`hal_spi_get_baudrate()` 返回分频后的频率。用逻辑分析仪确认实测值。

TX 和 RX 可独立选中断或 DMA。变更时只需修改板表并重新构建。SDK 使用 DMA1 的通道 0～7，父仓 HAL 使用 DMA2 的通道 8～15。两方向使用 DMA 时须分配不同的空闲通道。SDK 释放 DMA1 通道时应保留 DMA2 及共享 DMAMUX1 时钟。移植时检查中断向量归属、缓存一致性和实际中断响应时间，尤其要确认 TX DMA 搭配 RX 中断时接收 FIFO 无溢出。

## 更换 MCU 或器件

1. 在 [platform.mk](driver_code/platform.mk) 接入新平台的 SDK、启动文件、链接脚本、FreeRTOS 移植和时钟。按目标文件限制头文件范围。保留父仓 HAL 的独立性，避免将 FreeRTOS 配置预包含到 HAL 实现。
2. 按 [hal_platform.h](../bsp/hal/include/hal_platform.h) 实现平台初始化、复位标志读取和系统复位，核对时钟树和微秒时基。按 [hal_gpio.h](../bsp/hal/include/hal_gpio.h) 实现 GPIO PORT，在目标板表填写 RST 与 IRQ 引脚。LAN8651 复位和 IRQ 均低有效，GPIO 读写使用原始电平。下降沿中断优先级须允许调用 FreeRTOS 的 `FromISR` 接口。
3. 在目标板表描述 SPI 实例和引脚，在对应芯片 PORT 实现 [hal_spi.h](../bsp/hal/include/hal_spi.h) 和 [hal_dma.h](../bsp/hal/include/hal_dma.h)。保持每次事务一个 CS 周期。确认完成、超时和错误恢复时硬件对缓冲区的所有权。变更引脚时同步核对 [Config.gpio](Config.gpio)、[生成配置](src-gen/Config.h) 和实板接线。
4. 在目标板表配置 UART 和 CAN，按父仓 [UART HAL](../bsp/hal/include/hal_uart.h) 和 [CAN HAL](../bsp/hal/include/hal_can.h) 实现移植层。原板使用 UART3（460800、8N1）和 CAN1（经典 CAN，默认 1 Mbit/s）。核对 HOST 逻辑通道、CAN 过滤条件、队列和超时。
5. 如需 [片内 Data Flash](driver_code/flash_storage.h)，检查数据区基址、解锁、块布局和编程对齐。SR5E1 使用 4 个 16 KiB 块和 16 字节编程页。底层 SSD 要求目标地址 8 字节对齐，源地址和长度 4 字节对齐。事务锁应覆盖完整的读、改、擦、写过程。
6. 更换网卡时在父仓 [LAN8651 APP](../app/lan8651/) 核对 MAC、PLCA 参数、硬件复位时序以及 lwIP 帧接口。芯片识别和校准逻辑见 [Microchip libtc6](../app/lan8651/oa_tc6/libtc6/)。更换调度环境时核对队列、信号量、任务分配、1 ms 节拍换算和 [lwIP 系统适配](../app/lan8651/lwip/port/sys_arch.c)。

## 构建后检查

在父仓根目录下可用 PowerShell 核对本次 ELF 中保留的入口和中断向量。

```powershell
$debug = 'SR5E1E3/build/sr5e1/Config/core1/Debug'
arm-none-eabi-nm.exe --defined-only "$debug/fireware.elf" |
    Select-String ' (Lan8651App_Init|Lan8651Cli_Task|Gpio_InitHardware|Gpio_Read|Gpio_Write|Spi_InitHardware|Spi_Transfer|TC6_Init|tcpip_input|ucHeap|Vector58|Vector110|Vector120|Vector124)$'
```

结合 `fireware.map` 检查 EXTI0（`Vector58`）、SPI4、DMA1 和 DMA2 向量的实际提供者，确认 `ucHeap`、静态任务栈、lwIP 池和 SPI 缓冲区的 RAM 占用。未引用代码可能被链接器裁剪，开启链接时优化后符号也可能被内联。检查相应目标旁的 `.d` 文件，确认 LAN8651 使用父仓的 `spi.h` 和 `gpio_driver.h`，父仓外设 HAL 不依赖 FreeRTOS。

## 实板验收

1. 冷启动后通过调试器确认平台初始化、SPI 绑定和网络任务的启动顺序。允许复位时再验证暖启动。
2. 核对 PI1 复位脉宽、PI0 中断、SPI 时钟及 PG8 片选边沿。记录 TC6 初始化结果和器件 ID。
3. 连接 10BASE-T1S 对端，执行 `ping 192.168.1.100`，核对 UDP 5000 原样回显和 TCP 23 的 `net` 输出。持续发送报文后复查收发、错误和丢包计数。具体操作见[网络联调](README.md#网络联调)。
4. 对中断和选用的 DMA 组合分别记录完成字节数、错误码和波形。验证超时后片选释放、后续事务恢复，并检查高速传输没有接收溢出。再确认 UART、CAN 仍能与对端收发。
5. 仅在另行启用 Flash 驱动时检查初始化结果与容量。擦写验证使用已备份的专用测试块，核对目标页写入和重启回读，结束后恢复原始数据。
