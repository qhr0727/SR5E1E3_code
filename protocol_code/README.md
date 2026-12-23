# 协议层与公共硬件接口

[工程首页](../README.md) · [驱动实现](../driver_code/README.md) · [器件接入](../device_code/README.md) · [网络应用](../user_code/README.md) · [移植指南](../PORTING.md)

本目录定义跨平台的数据类型、函数调用约定和后端接口，另包含 lwIP 及其 FreeRTOS 移植。读取接口时先确认**谁提供实现、何时选择实现**。SPI 已移到主仓共享 HAL，CAN 与 T1S 的选择方式见下表，UART 与 Data Flash 同板级服务由平台直接实现。

| 能力 | 上层使用 | 实现与选择 |
| --- | --- | --- |
| 板级服务 | [hal_board.h](hal_board.h) | 平台在 [board.c](../driver_code/board.c) 中实现同名函数，链接时确定 |
| SPI | [landtower_hal_spi.h](../../HAL/landtower_hal_spi.h) | 共享 HAL 管理逻辑设备和消息，BSP 端口提供控制器、引脚、片选与数据搬运 |
| CAN | [can_protocol.h](can_protocol.h) | 调用方经 `hal_can()` 获得 `canp_ops_t`，本板返回 [CAN1 操作表](../driver_code/can_config.c) |
| 10BASE-T1S | [t1s_protocol.h](t1s_protocol.h) | [devices_net()](../device_code/devices.c) 提供 `t1s_ops_t`，器件实现网络帧和链路操作 |
| UART 字节流 | [uart_protocol.h](uart_protocol.h) | 平台在 [uart_config.c](../driver_code/uart_config.c) 实现控制台端口，链接时确定 |
| Data Flash 存储 | [flash_storage.h](flash_storage.h) | 平台在 [flash_config.c](../driver_code/flash_config.c) 实现，链接时确定 |
| IPv4 / TCP / UDP | [lwIP 2.2.0](lwip/LICENSE-NOTE.md) | [net_stack.c](../user_code/net_stack.c) 将 lwIP 的网络接口连接到 T1S 后端 |

## SPI 事务

SPI 的公共实现位于主仓 [landtower_hal_spi.c](../../HAL/landtower_hal_spi.c)，声明位于 [landtower_hal_spi.h](../../HAL/landtower_hal_spi.h)。本目录不再维护 SPI 中间封装。器件驱动通过 `hal_spi_open()` 获取逻辑设备，再用 `hal_spi_init()` 应用自身配置。当前 LAN8651 默认使用 SPI4，也可通过 `LANDTOWER_NET_SPI_INSTANCE` 切到 SPI2，FRAM 使用 SPI1。物理信号资源见 [bsp_board_pinmux.h](../BSP/bsp_board_pinmux.h)，设备级 CS/IRQ/RESET 见 [bsp_board_devices.h](../BSP/bsp_board_devices.h)。

| 调用 | 约定 |
| --- | --- |
| `hal_spi_init(spi, config)` / `hal_spi_configure(spi, config)` | 每设备保存 Mode、帧宽、位序、片选极性和频率上限，平台拒绝不支持的配置 |
| `hal_spi_transfer(spi, tx, rx, length, timeout_ticks, transferred)` | 同步全双工，一次调用完成一个片选周期，超时单位为 FreeRTOS tick |
| `hal_spi_send()`、`hal_spi_recv()` | 单向同步传输，接收时发送零产生时钟 |
| `hal_spi_send_then_recv()`、`hal_spi_send_then_send()` | 命令和数据分段传输，两段之间保持片选 |
| `hal_spi_transfer_message()` | 在一次总线锁内按顺序执行消息链 |

所有同步接口返回 0 表示成功，负错误码区分参数、不支持、忙、超时、硬件和状态错误。长度统一按字节计，16 位帧要求偶数字节和双字节对齐缓冲。空发送指针发送零，空接收指针丢弃数据。调用返回后可以复用缓冲区。

HAL 在控制器锁内应用设备配置，再控制片选并执行传输。超时以 FreeRTOS tick 计，整条消息共享时间预算。BSP 在错误返回前终止硬件对缓冲区的访问，HAL 清理片选、释放锁并让配置缓存失效。同步接口限任务上下文或启动阶段调用，启动阶段的硬件等待还受平台轮询次数上限保护。

**按器件指令划分片选周期。** FRAM 的 WREN 与 WRITE 保持两个独立周期。WRITE 的操作码、地址和数据使用同一次事务，读取时可通过 `hal_spi_send_then_recv()` 在保持片选的情况下先发命令再收数据。实际调用见 [spi_fram.c](../device_code/fram/spi_fram.c)。

存储服务仍用器件互斥锁保护整个读写操作，TC6 也保留协议状态互斥锁。共享控制器上的每个设备应挂到同一个 HAL 总线对象，由 HAL 统一保护配置切换和消息执行。首版不提供跨调用保持片选或异步传输。

## CAN 帧

[can_protocol.c](can_protocol.c) 负责函数分发。操作表或相应回调为空时返回 -1，后端负责校验帧并操作控制器。应用在 [main.c](../src/main.c) 中初始化，运行中通过同一逻辑通道收发。

```c
#include "hal_board.h"

int send_status(uint8_t status)
{
    canp_frame_t frame = { .id = 0x123U, .dlc = 1U, .data = { status } };
    return canp_transmit(hal_can(), &frame);
}
```

- `ide` 区分标准帧和扩展帧。`dlc` 在公共接口中表示数据字节数。默认使用经典 CAN，长度为 0 至 8。结构体预留 64 字节用于 CAN FD。
- `canp_receive()` 从队列取帧，超时单位为毫秒。当前后端传 0 立即返回，-1 可表示无帧、超时或队列未初始化。不要在 ISR 中等待接收。
- 本板的 BRS 由控制器整体配置决定。启用 FD 前需核对控制器和对端支持、SDK 的 DLC 编码、过滤器及重启期间的收发间断。现有 CLI 只发送经典标准帧。

## UART 字节流

[uart_protocol.h](uart_protocol.h) 声明初始化、发送和读取三个接口，本板由 [uart_config.c](../driver_code/uart_config.c) 在 UART3 上实现，帧格式固定 8N1。printf 重定向（`_write`）与 `hal_console_read` 均走此接口。

| 调用 | 约定 |
| --- | --- |
| `uart_protocol_init(port, baudrate)` | 0 成功。baudrate 传 0 用平台默认 460800，仅支持标准波特率表取值 |
| `uart_protocol_write(port, buf, len, timeout_ms)` | 0 成功 -1 失败。`timeout_ms` 为**整次调用预算**（非逐字节），0 用默认预算，实际保留每字节下限 |
| `uart_protocol_read(port, buf, len, timeout_ms)` | 返回**实际拷贝字节数**。0 真非阻塞立即返回；>0 至多等待相应毫秒，超时返回已收数量 |

- 读取不依赖 SDK `uart_read` 的返回值（其恒返回请求长度）。接收环由平台维护，临界区内计算可用数并拷贝，无数据时返回 0，不会交出未更新的缓冲内容。环满丢最旧字节。
- 读取仅限任务上下文；带超时读取要求调度器已运行。发送为轮询实现，调度器启动前与 ISR 可用，ISR 中应限制输出长度。并发写可能按字节交错，调用方自行串行化。
- 旧 `debug_uart_*` 接口保留为兼容层，`debug_uart_write_buffer` 仍返回剩余未发送字节数。

## Data Flash 存储

[flash_storage.h](flash_storage.h) 面向片内专用 64KB Data Flash（0x08F00000，4×16KB 块），与代码 Flash 隔离。`addr` 为数据区内偏移。本板由 [flash_config.c](../driver_code/flash_config.c) 基于 SDK FLASH 驱动（C55 SSD）实现，启动时解锁全部数据块。

- **写前须擦除。** `write` 支持任意地址/长度，内部按 16 字节编程页经对齐暂存缓冲拼整页，满足 SSD 的 `dest%8==0`、`(source|size)%4==0` 约束；页内写入范围外的字节须仍为 0xFF，否则返回 -1。编程后逐页校验。
- `erase_block(block)` 以 16KB 块为单位，block 取 0..3。擦除/写入期间掉电不保证数据完整。
- 全部接口禁止 ISR 调用。SSD 同步忙等，擦除耗时较长，期间中断开放、其他任务可运行。
- **事务锁。** 互斥锁为递归锁，单次 API 内部自行加锁；`flash_storage_acquire/release` 供读-改-擦-写等复合事务整段持有（同任务成对），内部单次调用递归重入。[flash_backend](../device_code/flash/flash_backend.c) 与原始 CLI 共用此锁，复合事务期间单次调用被串行化。
- `WITH_FLASH=1` 时 `devices_storage_*` 由 [flash_backend](../device_code/flash/flash_backend.c) 接管，自动按 16KB 块读-改-擦-写，应用侧语义与 FRAM 一致；定位为低频配置/状态存储。

## T1S 和 lwIP 的边界

[t1s_protocol.c](t1s_protocol.c) 负责分发网卡命令，MAC-PHY 的具体初始化和寄存器访问由 [LAN8651 适配器](../device_code/lan8651/lan8651_t1s.c) 及其器件驱动完成。其他网卡可以使用不同的总线或芯片库，复用相同的帧接口。

| 操作 | 后端需要满足的约定 |
| --- | --- |
| `init` | 读取 MAC 和 PLCA 配置，在任务上下文完成复位与启动，成功后才允许收发 |
| `transmit` | 接收连续以太网帧，不含 FCS。调用方返回后会复用缓冲区，异步实现需先复制数据 |
| `wait_event` / `receive` | 先等待事件，再循环取帧直到队列为空。接收缓冲至少为 `T1S_MAX_FRAME_SIZE`，当前为 1536 字节。`len` 是返回值，调用方不传缓冲区容量 |
| `link_state` / `get_stats` | 分别提供 PHY 链路、PLCA 同步状态，以及收发帧数和接收错误计数 |
| `set_plca` | 在运行时切换 PLCA 或 CSMA/CD。设备专属寄存器诊断由外设层提供 |

当前网络接口 MTU 为 1500 字节。发送路径将 lwIP 的 `pbuf` 链复制成连续帧。接收路径把器件帧复制到 `pbuf`，再交给 `tcpip_input()`。限长检查涉及网卡、T1S 和 lwIP 三处，改变 MTU 时需要一起核对。

## lwIP 配置和移植

- [lwipopts.h](lwip/port/lwipopts.h) 选用 `NO_SYS=0`、IPv4、静态 IP 和 netconn API。应用服务运行在独立任务中，涉及协议栈内部状态的操作由 TCP/IP 线程处理，例如通过 `tcpip_callback()` 设置链路。
- [sys_arch.c](lwip/port/sys_arch.c) 将信号量、邮箱、互斥锁、线程和时间映射到 FreeRTOS。这里已经提供 `sys_msleep()`，[protocol.mk](protocol.mk) 因此省略 lwIP 的 `core/sys.c`。移植时检查节拍到毫秒的换算，尤其是小于一个节拍的等待。
- 动态内存使用 FreeRTOS 堆，MEMP 和接收包池占用静态 RAM。当前接收池有 8 个 1536 字节缓冲。排查丢包时同时检查 `net` 的计数和 `free` 的堆余量，空闲堆充足也可能耗尽接收池。
- 启用 DHCP、DNS 等功能时，要同步核对功能宏、[编译源文件清单](protocol.mk) 和应用初始化流程。一般配置变更集中在 `lwip/port`，保留 `lwip/src` 的第三方源码便于后续升级。

## 扩展与验证

1. **沿用已有端点。** 新型号使用相同接线和总线语义时，在外设层完成命令封装。原板接线变化时只调整平台映射。
2. **添加 SPI 设备。** 在 [bsp_board_devices.h](../BSP/bsp_board_devices.h) 中补齐逻辑设备到控制器和 CS 的映射，并在 BSP 端口中提供设备编号。需要的新 SCK/MISO/MOSI 引脚放入 [bsp_board_pinmux.h](../BSP/bsp_board_pinmux.h)，器件驱动通过 `hal_spi_open()` 和 `hal_spi_init()` 设置逻辑设备及配置。
3. **新增协议或操作。** 在本目录定义数据类型、返回值、缓冲区所有权、超时单位和调用上下文。把新实现加入 `PROTOCOL_SRCS`，硬件实现留在平台层。扩展操作表时，一并处理缺失回调的情况。
4. **核对隔离。** 检查协议目标的 `.d` 文件。允许平台预包含的 FreeRTOS 配置及内核头，协议源码应能脱离芯片私有头、具体器件和应用头进行编译。再按[移植指南](../PORTING.md)验证启用和禁用组合。
