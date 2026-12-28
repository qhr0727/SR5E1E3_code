# 协议层与公共硬件接口

[工程首页](../README.md) · [驱动实现](../driver_code/README.md) · [器件接入](../device_code/README.md) · [网络应用](../user_code/README.md) · [移植指南](../PORTING.md)

本目录定义跨平台的数据类型、函数约定和后端接口，包含 lwIP 及其 FreeRTOS 移植。SPI 由父仓通用 Driver 提供。单板协议清单见 [protocol.mk](protocol.mk)。

| 能力 | 上层使用 | 实现与选择 |
| --- | --- | --- |
| 板级服务 | [hal_board.h](hal_board.h) | 平台在 [board.c](../driver_code/board.c) 中实现同名函数，链接时确定 |
| SPI | [父仓 spi.h](../../drivers/include/spi.h) | Driver 根据 Board 表绑定物理实例，SR5E1 HAL 负责时钟、引脚、片选和异步收发 |
| CAN | [can_protocol.h](can_protocol.h) | 调用方经 `hal_can()` 获得 `canp_ops_t`，本板返回 [CAN1 操作表](../driver_code/can_config.c) |
| 10BASE-T1S | [t1s_protocol.h](t1s_protocol.h) | [devices_net()](../device_code/devices.c) 提供 `t1s_ops_t`，器件实现网络帧和链路操作 |
| UART 字节流 | [uart_protocol.h](uart_protocol.h) | 平台在 [uart_config.c](../driver_code/uart_config.c) 实现控制台端口，链接时确定 |
| Data Flash 存储 | [flash_storage.h](flash_storage.h) | 平台在 [flash_config.c](../driver_code/flash_config.c) 实现，链接时确定 |
| IPv4 / TCP / UDP | [lwIP 2.2.0](lwip/LICENSE-NOTE.md) | [net_stack.c](../user_code/net_stack.c) 将 lwIP 的网络接口连接到 T1S 后端 |

## SPI 事务

父仓 [main.c](../../src/main.c) 调用 [Lan8651SpiTest_Init()](../../app/labs/lan8651_spi_test.c)，在调度前初始化逻辑通道并创建静态测试任务。调度后，任务执行 TC6 初始化并重复读取器件 ID。完整的 lwIP 和单板 CLI 由独立的板级演示启动。停用测试时移除该初始化调用即可。

[APP_SPI_LAN8651](../../app/spi_channels.h) 为逻辑通道 0。[spi_hw.c](../../drivers/spi/spi_hw.c) 读取 [Board 表](../../bsp/board/zfevb_sr5e1e3/board_spi_config.h) 的第 0 项，按物理实例 4 初始化 SPI4。默认使用 Mode 0、8 位、MSB 优先和 15 MHz 时钟上限。TX 和 RX 默认均为中断，`tx_dma_channel` 和 `rx_dma_channel` 可以分别改为可用的 DMA2 通道。SDK 管理 DMA1，父仓 HAL 管理 DMA2。

| [SPI Driver](../../drivers/include/spi.h) 调用 | 使用约定 |
| --- | --- |
| `Spi_InitHardware(channel)` | 调度前串行调用一次，成功返回 `SPI_OK`。重复初始化或资源冲突会失败 |
| `Spi_Transfer(channel, tx, rx, length, timeout, transferred)` | 任务上下文同步全双工传输，每次调用一个片选周期。获取互斥锁和等待完成共享一份 FreeRTOS 节拍预算 |

当前单次长度为 1～544 字节。空 TX 输出填充值，空 RX 丢弃收到的数据。Driver 使用独立收发副本，调用返回后调用方可复用缓冲区。`SPI_OK` 表示已完成所有字节并撤销片选。失败时可能只完成部分字节，驱动不会自动重发。[LAN8651 回调](../device_code/lan8651/lan8651.c) 使用 20 ms 等待预算，并检查状态和完整字节数。

[HAL](../../bsp/hal/include/hal_spi.h) 的 `hal_spi_transfer_async()` 使用异步约定。HAL 客户端须等待终止事件或确认中止成功后再复用在途缓冲区。调速、切换 CPOL/CPHA 和修改帧格式限空闲实例。`hal_spi_get_config()` 返回请求参数，`hal_spi_get_baudrate()` 返回分频后的实际 SCK。

## CAN 帧

[can_protocol.c](can_protocol.c) 负责函数分发。操作表或相应回调为空时返回 -1，后端负责校验帧并操作控制器。使用该接口的应用调用 `canp_init()` 初始化 CAN，运行中通过同一逻辑通道收发。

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

[uart_protocol.h](uart_protocol.h) 声明单板演示的控制台接口。[uart_config.c](../driver_code/uart_config.c) 使用父仓 UART Driver 管理 UART3，帧格式为 8N1。单板 `_write` 和 `hal_console_read` 依赖该适配器完成初始化。

| 调用 | 当前实现 |
| --- | --- |
| `uart_protocol_init(port, baudrate)` | 控制台首次初始化接受 0 或 460800，成功返回 0。已就绪时再次调用会清空接收环 |
| `uart_protocol_write(port, buf, len, timeout_ms)` | 调度前调用同步 HAL。调度中通过 `UartTx_Submit()` 提交到发送队列，0 表示提交成功，-1 表示失败 |
| `uart_protocol_read(port, buf, len, timeout_ms)` | 返回实际拷贝字节数。超时为 0 时立即返回，调度中指定正超时时可逐节拍等待读取 |

接收任务通过 `UartRx_Process()` 填充 256 字节环形缓冲区，满时丢弃最旧字节。读取和写入索引在临界区内更新。调度中发送超时为 0 表示立即尝试提交，提交成功时数据仍可能在队列中。

## Data Flash 存储

父仓 [main.c](../../src/main.c) 单独调用 [devices_storage_init()](../device_code/devices.c) 使片内存储就绪。移除该调用即可停用存储初始化。平台 [flash_config.c](../driver_code/flash_config.c) 通过 SDK C55 SSD 初始化并解锁 4 个数据块，数据区起始地址为 `0x08F00000`，共 64 KiB。`addr` 表示区内偏移。

- [flash_storage.h](flash_storage.h) 提供原始读写和擦除接口。每块 16 KiB，块号 0～3。写入前须先擦除。写入按 16 字节编程页暂存并逐页校验，页内写入范围外的字节须保持 `0xFF`。SSD 目标地址要求 8 字节对齐，源地址和长度要求 4 字节对齐。
- `flash_storage_acquire()` 与 `flash_storage_release()` 在同一任务中成对使用。递归互斥锁可覆盖整个复合事务。禁止在 ISR 中访问该服务，擦除操作可能耗时较长。
- [flash_backend.c](../device_code/flash/flash_backend.c) 为 `devices_storage_*` 提供按字节访问，自动按块读、改、擦、写。适用于低频配置和状态存储，擦除后掉电可能丢失整块数据。单板 CLI 的 `flash` 命令直接调用原始接口。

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
2. **调整 SPI 通道。** 在父仓 [Board 表](../../bsp/board/zfevb_sr5e1e3/board_spi_config.h) 中核对通道对应的实例、引脚、片选和 DMA 资源。新增路由时同步扩展芯片 PORT，APP 使用逻辑通道。
3. **新增协议或操作。** 在本目录定义数据类型、返回值、缓冲区所有权、超时单位和调用上下文。把新实现加入 `PROTOCOL_SRCS`，硬件实现留在平台层。扩展操作表时，一并处理缺失回调的情况。
4. **核对隔离。** 检查协议目标的 `.d` 文件。允许平台预包含的 FreeRTOS 配置及内核头，协议源码应能脱离芯片私有头、具体器件和应用头进行编译。再按[移植指南](../PORTING.md)核对单板镜像和实测波形。
