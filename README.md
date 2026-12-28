# ZFEVB-SR5E1E3 板级支持与网络验证

[驱动与引脚](driver_code/README.md) · [片内存储](driver_code/README.md#片内-data-flash) · [网络联调](#网络联调) · [构建与移植](PORTING.md)

SR5E1E3 固件由父仓 [src/main.c](../src/main.c) 启动，默认运行 [CyberGear](../app/cybergear/) 和 [LAN8651](../app/lan8651/)。CyberGear 使用 HOST 串口和 CAN 总线。LAN8651 通过 SPI4 访问 MAC-PHY，通过 GPIO 控制复位和读取中断电平，使用应用目录内的 [lwIP](../app/lan8651/lwip/) 提供 ICMP、UDP 回显和 TCP 诊断。单板提供上电引脚配置、FreeRTOS 内核及可选的片内 Data Flash 驱动。默认启动流程不初始化 Flash。

## 快速上手

1. 准备 GNU Arm Embedded 10.3、GNU Make 和 GNU 命令行工具。板内附带所需的 StellarESDK 1.5.0 子集，工具链配置见 [PORTING.md](PORTING.md)。
2. 在父仓根目录执行 `make all BOARD=SR5E1E3`。输出固定在 `SR5E1E3/build/sr5e1/Config/core1/Debug/`，包括 `fireware.elf`、`fireware.hex` 和 `fireware.bin`。
3. 下载固件，连接 10BASE-T1S 对端，在同一网段使用不同的主机地址。执行 `ping 192.168.1.100`，向 UDP 端口 5000 发送短报文，核对原样回包。
4. 连接 TCP 端口 23，输入 `net` 查看器件 ID、链路和收发计数。命令及排查步骤见[网络联调](#网络联调)。若启动停止，先查看 [main.c](../src/main.c) 的 `s_bootStage`。

## 启动顺序

| 阶段 | 入口 | 工作内容 |
| --- | --- | --- |
| 复位 | [__early_init](driver_code/system_boot.c) | 暖复位时处理时钟切换，为重配 PLL 做准备 |
| 平台初始化 | [hal_platform_init](driver_code/platform_init.c) | 初始化时钟、GPIO、板级引脚、OSAL 和 TIM2 微秒时基，绑定 UART、CAN、SPI4 时钟 |
| 应用初始化 | [Applications_Init](../src/main.c) | 初始化 HOST 串口、CAN 和所选父仓应用 |
| 调度前 | [Lan8651App_Init](../app/lan8651/lan8651_app.c) | 绑定逻辑 SPI 通道并创建网络任务 |
| 调度后 | [LAN8651 APP](../app/lan8651/lan8651_app.c) | 复位 MAC-PHY，初始化 TC6 和 lwIP，持续处理收发与网络服务 |

`Lan8651App_Init()` 失败时，`Applications_Init()` 返回 `false`，调度器不会启动，`s_bootStage` 停在 `BOOT_APPLICATIONS`。返回 `pdPASS` 后还需在任务中确认器件通信、链路和网络服务。

调度后，[Lan8651_Init()](../app/lan8651/lan8651_protocol.c) 先创建 TC6 同步对象，再绑定 GPIO 复位和中断通道。PI1 拉低 10 ms，释放后等待 100 ms。器件初始化后连续校验三次 DEVID，失败时网络任务等待 1 秒重试。成功后 lwIP 的 TCP/IP 线程注册网卡和 UDP 回显，HOST 串口上报 DEVID、IP 和 UDP 端口。PI0 下降沿唤醒网络任务，等待 1 ms 超时后任务也会采样 IRQ。

## 网络联调

板端静态地址为 `192.168.1.100/24`，网关为 `192.168.1.1`。使用 10BASE-T1S 适配器，将主机设为同一网段的空闲地址，例如 `192.168.1.10/24`，确保 IP 和 MAC 各自唯一。默认使用 CSMA/CD，对端模式应与板端一致。MAC 和 PLCA 参数见 [LAN8651 协议头](../app/lan8651/lan8651_protocol.h)。

| 操作 | 预期结果 |
| --- | --- |
| 执行 `ping 192.168.1.100` | 持续收到 ICMP 应答 |
| 向 UDP 5000 发送短报文 | 从同一端口收到原样回包 |
| 用 TCP 终端连接 23 端口 | 看到 `lan8651>` 提示符 |
| 输入 `net`，执行 ping 和 UDP 验证，再输入 `net` | 核对 `eth rx`、`tx` 和 lwIP 计数增量，关注 `rx_errors`、`rx_drops`、`link_drop` |
| 输入 `echo hello`，再输入 `exit` 后重新连接 | 收到 `hello`，会话结束后可重新连接 |

[TCP 23 诊断](../app/lan8651/lan8651_cli.c) 仅支持 `net`、`echo [text]`、`help`、`exit` 和 `quit`，单次服务一个会话。命令区分大小写，使用 CR 或 LF 提交，每行最多 127 字节。空闲 120 秒后断开。连接为明文，建议仅在隔离的调试网络中使用。

- 无法连接时，先检查 HOST 串口日志或调试器中的 [Lan8651App_GetStatus()](../app/lan8651/lan8651_app.h) 相关状态。`ready` 表示 MAC-PHY 和网卡初始化成功，`link` 是最近一次读取的 PHY 链路状态。默认关闭 PLCA，`plca=0` 符合预期。DEVID 稳定但网络不通时，检查主机路由、网段及对端模式。
- 网络任务每秒核对一次 DEVID，连续三次读取失败或与初值不符时停用网卡，解除接收绑定并复位 MAC-PHY。反复出现 `communication lost` 时核对 PI1 复位、PG8 片选和 PI0 波形。
- [TC6 适配](../app/lan8651/oa_tc6/oa_tc6_port.c) 与 lwIP 共用接收池。`net` 输出的 `pbuf` 行中，`used` 显示当前占用数和池容量，`peak` 显示历史最高占用数，`alloc_fail` 为分配失败计数。查询本身也可能占用缓冲，排查丢包时应比较持续收发前后的计数和 `rx_drops`。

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
| 网络复位与中断 | [GPIO 板表](../bsp/board/zfevb_sr5e1e3/board_gpio_config.h)、[GPIO Driver](../drivers/include/gpio_driver.h)、[SR5E1 GPIO PORT](../bsp/hal/sr5e1/sr5e1_gpio.c) | PI1 低电平复位，PI0 上拉输入、下降沿中断。上电配置见 [Config.gpio](Config.gpio) 和 [Config.h](src-gen/Config.h) |
| LAN8651 和 TC6 | [器件协议](../app/lan8651/lan8651_protocol.c)、[TC6 适配](../app/lan8651/oa_tc6/oa_tc6_port.c) | MAC、PLCA、寄存器访问、IRQ 通知 |
| UART 和 CAN | [父仓板表](../bsp/board/zfevb_sr5e1e3/)、[UART 通道](../app/uart_channels.h)、[CAN 过滤规则](../app/protocol/board_can.c) | HOST 串口及 CAN 逻辑通道、速率和接收过滤器 |
| 片内 Data Flash | [flash_storage.h](driver_code/flash_storage.h)、[flash_config.c](driver_code/flash_config.c) | 数据区块布局、编程页对齐、复合事务锁、掉电风险 |
| lwIP 与 TCP 诊断 | [lwipopts.h](../app/lan8651/lwip/port/lwipopts.h)、[父仓 CLI](../app/lan8651/lan8651_cli.c) | 协议配置、内存池、允许的命令 |
| 更换 MCU 或 SDK | [移植指南](PORTING.md)、[platform.mk](driver_code/platform.mk)、[时钟配置](clock_cfg.Sr5e1_clk) | 启动、链接、驱动移植与实板时序 |

## 新文件如何进入构建

[单板 Makefile](Makefile) 引入父仓启动入口及应用，通过 `LAN8651_SRCS` 引入网络应用、器件协议、TCP 诊断和 libtc6，通过父仓 [lwip.mk](../app/lan8651/lwip/lwip.mk) 引入 lwIP 源文件和头文件目录。[platform.mk](driver_code/platform.mk) 加入平台代码、片内 Flash 驱动和父仓 HAL、Drivers，按目标文件设置头文件搜索范围，并接入 SDK 构建规则。

FreeRTOS V11.1.0 内核、GCC ARM_CM4F 移植和 [FreeRTOSConfig.h](FreeRTOS/config/FreeRTOSConfig.h) 由单板维护。[内核](FreeRTOS/Source/tasks.c) 提供空闲和定时器任务的静态内存，父仓 [app_freertos.c](../app/app_freertos/app_freertos.c) 提供栈溢出钩子。父仓外设 HAL 不依赖 FreeRTOS。发布前请核对 [lwIP 许可](../app/lan8651/lwip/LICENSE-NOTE.md) 和 [Microchip 库许可](../app/lan8651/oa_tc6/LICENSE-NOTE.md)。
