# ZFEVB-SR5E1E3 板级驱动与应用

本工程在 SR5E1E3 上运行 FreeRTOS，提供经典 CAN、10BASE-T1S 以太网、可选 SPI FRAM 或片内 Data Flash 存储、串口与 TCP 命令行。默认启用 LAN8651 网卡，关闭 FRAM 和 Flash 存储后端。没有接网卡时，可用 `make WITH_LAN8651=0 all` 构建仅使用串口 CLI 的版本。

[驱动与引脚](driver_code/README.md) · [协议与接口](protocol_code/README.md) · [外设与选型](device_code/README.md) · [任务与 CLI](user_code/README.md) · [构建与移植](PORTING.md)

## 快速上手

以下步骤用于共用入口完成平台 HAL 接入后的验收。

1. 工程随附构建所需的 StellarESDK 1.5.0 子集。命令行构建仍需环境提供 GNU Arm Embedded 10.3、GNU Make 和 SDK 构建脚本所需的 GNU 命令行工具。PowerShell 配置见 [PORTING.md](PORTING.md)。
2. 在配好工具链的工程根目录执行 `make all`。默认固件位于 `build/sr5e1/Config/core1/Debug/`，文件名为 `fireware.elf`、`fireware.hex` 和 `fireware.bin`。更换外设组合时，调试器要选用对应目录下的 ELF。
3. 将匹配板卡的固件下载到目标板。打开 UART3，设置 **460800、8N1**，关闭终端本地回显。上电后红灯每 500 ms 切换一次，串口每 5 s 打印心跳。输入 `ver`、`uptime`、`help` 检查设备与 CLI。
4. 测试网络时，通过兼容的 10BASE-T1S 接口接入同一网段，主机可设为 `192.168.1.10/24`。先从串口执行 `net` 和 `plca`，再测试 `ping 192.168.1.100`、UDP 5000 回显和 TCP 23 远程 CLI。

> TCP CLI 使用明文单连接，当前没有身份认证，支持复位和存储写入命令。`flash w/e` 等 Data Flash 破坏性命令仅限本地串口。请在受控的调试网络使用。

## 架构与目录

工程由 MCU 驱动、共享 HAL、协议与公共接口、外设与应用组成。器件实现和应用任务分别放在独立目录。表中的入口均对应当前工作树。

| 目录 | 职责 | 首先阅读 |
| --- | --- | --- |
| [driver_code](driver_code/README.md) | SR5E1E3 SDK、板级服务、控制器、IRQ、启动钩子与 FreeRTOS 平台配置 | [board.c](driver_code/board.c)、[BSP pinmux](BSP/bsp_board_pinmux.h)、[BSP device map](BSP/bsp_board_devices.h) |
| [共享 HAL](../../HAL/landtower_hal_spi.h) | SPI 设备句柄、同步消息传输、互斥、片选及错误清理 | [landtower_hal_spi.h](../../HAL/landtower_hal_spi.h)、[landtower_hal_spi.c](../../HAL/landtower_hal_spi.c) |
| [protocol_code](protocol_code/README.md) | 其他公共硬件接口声明、CAN 帧、T1S 帧、UART 字节流、Data Flash 存储和 lwIP | [hal_board.h](protocol_code/hal_board.h)、[uart_protocol.h](protocol_code/uart_protocol.h)、[flash_storage.h](protocol_code/flash_storage.h) |
| [device_code](device_code/README.md) | 选择器件、实现 SPI FRAM 和 LAN8651、封装存储服务与网卡后端（含内部 Flash 后端） | [devices.h](device_code/devices.h)、[devices.c](device_code/devices.c) |
| [user_code](user_code/README.md) | 单板任务、lwIP 网络接口、UDP 回显、串口和远程 CLI | [rtos_demo.c](user_code/rtos_demo.c)、[net_stack.c](user_code/net_stack.c) |
| [父仓 src](../src/main.c) | 共用固件入口，平台初始化接口待接入 | [main.c](../src/main.c) |
| [src-gen](src-gen/Config.h) | 板级引脚和时钟生成结果 | [Config.gpio](Config.gpio)、[clock_cfg.Sr5e1_clk](clock_cfg.Sr5e1_clk) |

MCU 控制器驱动与板级配置位于 `driver_code/` 和 `BSP/`。SPI 使用主仓 `../../HAL/landtower_hal_spi.[ch]` 中的共享 HAL，BSP 端口负责控制器、引脚、片选和 DMA。父仓提供 [hal_platform_init()](../bsp/hal/include/hal_platform.h) 接口，SR5E1E3 的实现位于 [platform_init.c](driver_code/platform_init.c)。父仓入口目前仍保留 NXP 初始化。LAN8651 的 TC6 适配和厂商库位于 `device_code/lan8651/oa_tc6/`。

### 代码怎样连接

下图箭头表示运行时调用。SPI 使用外层共享 HAL，CAN 和 T1S 的接口由协议层定义，硬件操作由平台提供。

```mermaid
flowchart TD
    APP["应用任务和 CLI"] --> DEV["devices.h 器件服务"]
    APP --> CAN["can_protocol + hal_can"]
    APP --> HAL["hal_board 板级服务"]
    APP --> UART["uart_protocol"]
    APP --> FLASH["flash_storage"]
    APP --> NET["net_stack + lwIP"]
    NET -->|"获取网卡后端"| DEV
    NET --> T1S["t1s_protocol"]
    T1S -->|"t1s_ops_t"| LAN["LAN8651 + libtc6"]
    DEV -->|"存储读写"| FRAM["fram_storage + spi_fram"]
    DEV -->|"WITH_FLASH=1"| FB["flash_backend 读-改-擦-写"]
    FB --> FLASH
    LAN --> SPI["hal_spi 共享 HAL"]
    FRAM --> SPI
    LAN -->|"复位、IRQ、时间"| HAL
    SPI -->|"bsp_spi_port"| BSP["BSP + SR5E1E3 SDK"]
    CAN -->|"canp_ops_t"| BSP
    UART -->|"uart_config"| BSP
    FLASH -->|"flash_config"| BSP
    HAL --> BSP
```

后端选择分几处。SPI 器件通过 `hal_spi_open()` 获取逻辑设备并设置配置，HAL 通过 BSP 端口访问控制器、片选和 DMA。CAN 由 `hal_can()` 选择控制器，T1S 由 `devices_net()` 选择 MAC-PHY，存储由 `WITH_FRAM`/`WITH_FLASH` 开关二选一。UART 与 Data Flash 服务同 `hal_board` 模式，接口在协议层声明、平台直接实现。切换芯片时，调用者继续使用原有的接口和数据结构。

### 平台初始化与板级演示

| 阶段 | 入口 | 主要工作 |
| --- | --- | --- |
| 启动代码 | [__early_init](driver_code/system_boot.c) | 处理暖复位后的时钟切换，为重新配置 PLL 做准备 |
| 平台初始化 | [hal_platform_init](driver_code/platform_init.c) | 为共用入口准备时钟、GPIO、中断、OSAL 和 HAL 时基 |
| 板级服务 | [hal_board_init](driver_code/board.c)、[devices_init](device_code/devices.c) | 供原板级应用按需初始化调试串口、RGB PWM 和器件 |
| 板级演示 | [rtos_demo_start](user_code/rtos_demo.c)、[net_stack_start](user_code/net_stack.c) | 可创建 LED、日志和网络任务。选中网卡时还可启动 lwIP、UDP 和 TCP 服务 |
| 调度器运行后 | [net_stack_task](user_code/net_stack.c) | 完成网卡复位和初始化，通知 lwIP 启用链路，处理收帧和串口输入 |

网卡复位用到了任务延时，因此初始化安排在调度器启动后。排查网卡故障时，先用 `devices_net()` 确认构建时选中了后端，再用 `net_stack_t1s_ops()` 判断器件初始化是否成功，最后查看 `net` 命令的 `link` 字段确认物理链路。

## 修改从哪里开始

| 需求 | 修改入口 | 重点核对 |
| --- | --- | --- |
| 打开或移除网卡、FRAM、Flash 存储 | [devices.mk](device_code/devices.mk) | `WITH_LAN8651`、`WITH_FRAM`、`WITH_FLASH`（存储二选一）、构建产物目录 |
| 换串口实例或波特率 | [uart_config.c](driver_code/uart_config.c)、[uart_protocol.h](protocol_code/uart_protocol.h) | 控制台端口映射、标准波特率表、接收环大小 |
| 调整 Data Flash 服务 | [flash_config.c](driver_code/flash_config.c)、[flash_storage.h](protocol_code/flash_storage.h) | 数据区基址与块布局、编程页对齐、事务锁 |
| 换 SPI 引脚、片选或网络中断脚 | [BSP pinmux](BSP/bsp_board_pinmux.h)、[BSP device map](BSP/bsp_board_devices.h)、[Config.gpio](Config.gpio) | 上电电平、复用号、EXTI 端口和旧功能占用 |
| 调整 SPI 速率 | [lan8651.h](device_code/lan8651/lan8651.h)、[spi_fram.h](device_code/fram/spi_fram.h) | 器件给出频率上限，驱动按时钟树选择分频，实测 SCK |
| 改 CAN 波特率或过滤器 | [can_config.c](driver_code/can_config.c)、[父仓 CAN 配置](../bsp/board/zfevb_sr5e1e3/board_can_config.h) | 初始化参数、过滤器、对端速率 |
| 更换同类网卡或存储 | [外设指南](device_code/README.md)、[devices.c](device_code/devices.c) | 保留接口、初始化上下文、禁用时的返回值 |
| 修改 IP、UDP 或 TCP 端口 | [net_stack.h](user_code/net_stack.h)、[cli_tcp.h](user_code/cli_tcp.h) | 网段、端口冲突、多板的 IP 和 MAC 唯一性 |
| 添加任务或 CLI 命令 | [应用指南](user_code/README.md)、[cli.c](user_code/cli.c) | 处理函数、命令表、帮助、任务栈和阻塞时间 |
| 扩展总线能力、共用一条 SPI | [SPI HAL](../../HAL/landtower_hal_spi.h)、[BSP port](BSP/bsp_spi_port.c)、[device map](BSP/bsp_board_devices.h) | 逻辑设备映射、控制器锁、切换配置和超时恢复 |
| 换 MCU 或 SDK | [移植指南](PORTING.md)、[platform.mk](driver_code/platform.mk) | 启动与链接、HAL 实现、FreeRTOS 移植及实板时序 |

## 新文件如何进入构建

[Makefile](Makefile) 显式列出 `APP_SRCS`，并汇总 [protocol.mk](protocol_code/protocol.mk) 和 [devices.mk](device_code/devices.mk) 的源文件、包含路径和器件开关。[platform.mk](driver_code/platform.mk) 添加 `PLATFORM_SRCS` 和共享 SPI HAL 源码，接入 SDK 构建规则。构建时需要保留主仓 `HAL/` 与单板目录的相对位置。**只把 C 文件复制到目录不会参与编译。**

平台按目标文件限制头文件搜索范围。应用使用公共协议和器件服务头，SPI 器件使用共享 HAL 接口，BSP 实现负责硬件访问。FreeRTOS V11.1.0 内核、GCC ARM_CM4F 移植层和 [FreeRTOSConfig.h](FreeRTOS/config/FreeRTOSConfig.h) 均由单板目录维护，位于 SDK 之外。如果新模块需要直接包含 `spi_private.h` 或访问 `RCC`，应把这部分操作放入平台实现。

维护时以现有硬件能力为边界。使用同类总线和已有信号的器件通常只需调整器件层。增加独立片选、控制器或 IRQ 需要配套的板级映射。当前 lwIP 移植、器件同步和任务调度都依赖 FreeRTOS，换内核时需同步适配这些部分。

## 交付前检查

共用入口接入平台 HAL 后，按 [PORTING.md](PORTING.md) 构建并核对外设开关组合，再按涉及的硬件完成实板检查。发布前请核对 [lwIP 许可说明](protocol_code/lwip/LICENSE-NOTE.md) 和 [Microchip 库说明](device_code/lan8651/oa_tc6/LICENSE-NOTE.md)。
