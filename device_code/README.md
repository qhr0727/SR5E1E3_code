# LAN8651 与片内 Data Flash

[工程首页](../README.md) · [构建与移植](../PORTING.md) · [协议接口](../protocol_code/README.md) · [板级驱动](../driver_code/README.md)

[devices.mk](devices.mk) 将 LAN8651、Microchip libtc6 和片内 Flash 后端加入单板源码清单。[devices.h](devices.h) 提供 T1S 操作表、默认网络参数和独立的存储服务。父仓 [main.c](../../src/main.c) 默认启动 LAN8651 验证，不调用存储初始化接口。

| 初始化入口 | 工作内容 |
| --- | --- |
| [Lan8651SpiTest_Init()](../../app/labs/lan8651_spi_test.c) | 绑定逻辑 SPI 通道并创建静态任务。调度后由任务复位 LAN8651、执行 TC6 初始化并重复读取器件 ID |
| [devices_storage_init()](devices.c) | 顺序调用 `flash_storage_init()` 与 `flash_backend_init()`，准备片内 Data Flash，成功返回 0，失败返回 -1 |

在父仓执行 `make all BOARD=SR5E1E3`，产物固定在 `SR5E1E3/build/sr5e1/Config/core1/Debug/`。默认 SPI 测试不启动单板 lwIP 或 CLI。

## 器件接口

| 接口 | 使用约定 |
| --- | --- |
| `devices_net()` | 返回 LAN8651 的 `t1s_ops_t` 操作表。网卡是否就绪应检查初始化结果 |
| `devices_net_config()` | 返回 MAC、PLCA 模式、节点 ID 和节点数的静态只读配置 |
| `devices_plca_diag()` | 读回 CTRL0、CTRL1、STS。三个输出指针均需有效，失败返回 -1 |
| `devices_storage_capacity()` | 返回可访问字节数，存储后端未就绪时返回 0 |
| `devices_storage_read()`、`devices_storage_write()` | 按数据区偏移和字节数同步访问片内 Flash，成功返回 0，失败返回 -1 |

## LAN8651 与 10BASE-T1S

[lan8651_t1s.c](lan8651/lan8651_t1s.c) 将通用 T1S 操作表接到 [LAN8651 驱动](lan8651/lan8651.c)。[lan8651.h](lan8651/lan8651.h) 定义默认 MAC、PLCA 参数和 TC6 事务超时。同一网段的各板应使用唯一 MAC。

### SPI 与启动时序

1. 调度前，测试 APP 调用 `Spi_InitHardware(APP_SPI_LAN8651)`。[父仓板表](../../bsp/board/zfevb_sr5e1e3/board_spi_config.h) 将逻辑通道 0 映射到 SPI4，默认收发均用中断。Mode 0、8 位、MSB 优先，SCK 上限 15 MHz。若使用 DMA，分别为 TX 和 RX 指定空闲的 DMA2 通道。SDK 使用 DMA1。
2. 调度后，[TC6 适配代码](lan8651/oa_tc6/oa_tc6_port.c) 准备互斥锁、二值信号量和接收队列，再通过 `hal_net_io_init()` 注册中断回调。复位有效 10 ms，释放后等待 100 ms。
3. libtc6 执行软复位、器件识别、校准和 MAC、PLCA 配置。寄存器初始化最多尝试 5 次，失败后延时 100 ms。测试任务在初始化成功后反复读取设备 ID，验证连续事务。
4. 每次 `lan8651_spi_xfer()` 调用一次父仓 [Spi_Transfer](../../drivers/include/spi.h)。等待预算为 `pdMS_TO_TICKS(20U)`，仅在返回 `SPI_OK` 且完成字节数等于请求长度时报告成功。失败时 TC6 适配清空接收数据并向库报告错误。

若初始化或读 ID 反复失败，先核对 PI1 复位、PG8 片选和 SPI 波形，再查看 TC6 事件及器件 ID。芯片识别与配置由 Microchip 库完成，其他 MAC-PHY 需要相应的初始化实现。发布前查看 [原库许可说明](lan8651/oa_tc6/LICENSE-NOTE.md)。

### 完整网络演示中的收发与 PLCA

以下行为适用于另行启动的[网络任务](../user_code/net_stack.c)。网络任务与 SPI 测试任务共用同一 MAC-PHY 实例，应避免同时初始化或驱动它。

- PI0 低有效，下降沿回调用 `xSemaphoreGiveFromISR()` 唤醒任务。网络任务每次最多等待 1 ms，超时后仍查询 IRQ 电平并处理 TC6 事务。
- 发送缓冲区容纳一帧。前一帧仍被库引用时，新发送返回 -1。接收回调重组分片，向深度为 4 的静态队列提交完整帧。队列满时丢帧并增加 `rx_errors`。帧长上限为 1536 字节，不含 FCS。
- 初始化失败后网络任务约 1 秒重试一次，期间继续轮询串口。成功后通过 lwIP 的 TCP/IP 线程启用链路。用 `net_stack_t1s_ops()` 判断网络任务是否已完成初始化。
- 默认使用 CSMA/CD，此时 `beacon=0` 属正常现象。启用 PLCA 时协调节点 ID 为 0，各节点 ID 唯一、节点数一致。`plca on 1 8` 将本机设为节点 1，节点数为 8。重启后恢复默认配置。
- 执行 `plca off` 后回读 `ctrl0` 的 `0x8000` 位。当前库的 [HandlePlca](lan8651/oa_tc6/libtc6/tc6-regs.c) 在关闭时调整碰撞检测，需核对使能位是否已清零。

## 片内 Data Flash

[flash_backend.c](flash/flash_backend.c) 通过 [flash_storage.h](../protocol_code/flash_storage.h) 访问 64 KiB 片内数据区，用于低频配置和状态存储。初始化检查服务容量与块大小，不擦写用户数据。

- `devices_storage_write()` 使用 4 字节对齐的 16 KiB 静态缓冲区，逐块读取、合并修改、擦除、回写并校验。跨块写入可能在部分块已经写入后失败。
- `flash_storage_acquire()` 和 `flash_storage_release()` 使用同一把递归事务锁保护完整操作。单板 CLI 的原始 `flash` 命令也使用该服务。
- **擦除后、回写前掉电可能丢失整块数据。** 即使只改一个字节，也会擦写所在块。重要数据需考虑校验、冗余与恢复。
- 另行初始化存储服务并启动单板 CLI 后，可用 `flash r` 读取原始数据。`flash w` 和 `flash e` 仅限本地串口，原始写入前须先擦除对应块。仅在已备份的专用测试区验证。

## 换型号或接入新外设

1. 核对父仓板表和目标 PORT 对实例、片选及信号引脚的支持，复位和中断信号由板级服务提供。
2. 更换网卡时实现 [t1s_ops_t](../protocol_code/t1s_protocol.h)，缺少对应诊断寄存器时让 `devices_plca_diag()` 返回 -1。依赖延时和同步的初始化放在任务中。
3. 变更片内 Flash 时核对基址、容量、擦除粒度和编程要求。保留存储未就绪时的容量及错误返回约定。
4. 更新 [devices.mk](devices.mk) 的 `DEVICE_SRCS`、`DEVICE_INCS` 和 [devices.c](devices.c) 中的服务实现，再按 [移植指南](../PORTING.md) 完成验收。
