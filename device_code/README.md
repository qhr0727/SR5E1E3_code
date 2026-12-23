# 外设驱动与器件选择

[工程首页](../README.md) · [构建与移植](../PORTING.md) · [协议接口](../protocol_code/README.md) · [板级驱动](../driver_code/README.md)

应用从 [devices.h](devices.h) 获取网络后端和存储服务。器件目录负责芯片指令、初始化时序和运行状态。
引脚、SPI 控制器、时钟分频和中断路由由板级驱动配置。

## 选择器件

在工程根目录执行 `make WITH_FRAM=1 all` 可同时启用 LAN8651 和 FRAM。
仅测试存储时使用 `make WITH_LAN8651=0 WITH_FRAM=1 all`。内部 Flash 存储用 `make WITH_FLASH=1 all`。开关只接受 `0` 或 `1`，**`WITH_FRAM` 与 `WITH_FLASH` 互斥**（存储后端二选一，同时为 1 时构建报错）。

| 开关 | 默认值 | 关闭后的行为 |
| --- | --- | --- |
| `WITH_LAN8651` | 1 | 省略 LAN8651 和 libtc6 源码，网络任务只轮询串口 CLI |
| `WITH_FRAM` | 0 | 省略 FRAM 源码和初始化，容量返回 0，读写返回 -1 |
| `WITH_FLASH` | 0 | 省略 Flash 后端源码和初始化；Data Flash 原始服务（`flash_storage_*`）始终可用 |

[devices.mk](devices.mk) 按开关组装源码、头文件目录和宏定义。当前平台只向 [devices.c](devices.c) 的编译单元传入器件选择宏。
应用可通过接口返回值判断服务是否可用。切换组合后，调试器需要加载对应目录的 ELF，路径见[构建与移植](../PORTING.md)。

## 应用接口和启动顺序

[main.c](../src/main.c) 在板级初始化和 CAN 初始化后调用 `devices_init()`，随后启动 FreeRTOS。
启动阶段只初始化已启用的存储。网卡复位依赖任务延时，由[网络任务](../user_code/net_stack.c)调用 `t1s_init()`。

| 接口 | 使用约定 |
| --- | --- |
| `devices_net()` | 返回构建选中的 `t1s_ops_t`，禁用时返回 `NULL` |
| `devices_net_config()` | 返回静态只读配置，禁用时仍有有效指针，内容全零 |
| `devices_plca_diag()` | 读回 CTRL0、CTRL1、STS，三个输出指针均需有效，失败返回 -1 |
| `devices_storage_capacity()` | 返回字节数，未启用或初始化失败时返回 0 |
| `devices_storage_read()`、`devices_storage_write()` | 按字节地址和长度同步访问，成功返回 0，失败返回 -1。后端为 FRAM 或内部 Flash（构建开关二选一） |

`devices_net()` 返回有效指针只表示已选中后端。运行时诊断先取 `net_stack_t1s_ops()`，网卡初始化成功后该接口才返回有效指针。

## LAN8651 和 10BASE-T1S

[lan8651_t1s.c](lan8651/lan8651_t1s.c) 用操作表把通用 T1S 接口接到 [LAN8651 驱动](lan8651/lan8651.c)。
[lan8651.h](lan8651/lan8651.h) 配置 MAC、PLCA 默认值和 SPI 参数。同网段每块板需配置唯一 MAC。

### 初始化与重试

1. 通过 `hal_spi_open()` 和 `hal_spi_init()` 获取网络 SPI 设备并设置 Mode 0、8 位帧和 15 MHz 上限。同步全双工回调调用 `hal_spi_transfer()`，将 20 ms 转换为 FreeRTOS tick。
2. 创建 TC6 互斥锁、二值信号量和接收队列，再通过 `hal_net_io_init()` 注册中断回调。
3. 复位有效 10 ms，释放后等待 100 ms。libtc6 执行软复位、器件识别、校准和 MAC、PLCA 配置。
4. 每轮最多调用 5 次寄存器初始化，失败后延时 100 ms。整轮失败后，网络任务在约 1 秒的重试间隔内继续轮询串口。
5. 初始化成功后，网络任务向 lwIP 的 TCP/IP 线程提交链路启用回调。实际 PHY 状态可用 `net` 查看。

### 中断与收发

[TC6 适配代码](lan8651/oa_tc6/oa_tc6_port.c) 使用单个 MAC-PHY 实例并依赖 FreeRTOS。

- IRQ 低有效。下降沿回调仅用 `xSemaphoreGiveFromISR()` 唤醒任务。网络任务每次最多等待信号量 1 ms，超时也会读取 IRQ 电平并处理 TC6 事务。
- T1S 收发缓冲区最多容纳 1536 字节，不含 FCS。接收方应提供完整帧缓冲区，`len` 用于返回实际长度。
- 接收回调重组分片，向深度为 4 的静态队列提交完整帧。队列满时丢帧并增加 `rx_errors`。网络任务取帧后交给 lwIP。
- 发送使用一个静态帧缓冲区。前一帧仍被库引用时，新发送返回 -1。SPI 失败时适配代码清空本次接收数据并向库报告错误。

### PLCA 调试

默认使用 CSMA/CD。启用 PLCA 前应确认协调节点的 ID 为 0，网段内各节点 ID 唯一，节点数配置一致。

- `plca` 显示寄存器和同步状态。CSMA/CD 下 `beacon=0` 属正常现象。
- `plca on 1 8` 将本机设为节点 1，网段节点数为 8。运行时更改在重启后恢复为编译配置。
- 执行 `plca off` 后回读 `ctrl0`，确认使能位（掩码 `0x8000`）已清零。当前库的 [HandlePlca](lan8651/oa_tc6/libtc6/tc6-regs.c) 在关闭时调整碰撞检测，未显式清除此位。

遇到反复初始化失败，先核对复位和 SPI 波形，再查看串口的 TC6 事件和器件 ID。
当前 Microchip 库检查 LAN865x 型号，其他 MAC-PHY 需要自己的初始化实现。发布前查看[原库许可说明](lan8651/oa_tc6/LICENSE-NOTE.md)。

## SPI FRAM

[spi_fram.h](fram/spi_fram.h) 默认容量为 32 KiB，使用两字节地址，高字节先发。
FRAM SPI 设备使用外层 `hal_spi_*` 接口，配置为 Mode 0、8 位帧和 7.5 MHz 上限，每条指令的 SPI 超时参数为 20 ms。实际时钟由平台分频决定。

- [spi_fram.c](fram/spi_fram.c) 拒绝空指针、零长度和越界访问。每块最多 256 字节有效数据，写入前单独发送一次 WREN，再用另一轮片选发送 WRITE。
- [fram_storage.c](fram/fram_storage.c) 用互斥锁保护整次调用，包括所有分块。多任务访问请走 `devices_storage_*`，避免直接并发使用底层静态缓冲区。
- 多块写入中途失败时，已写入的数据可能保留。对一致性有要求的业务需自行处理校验和恢复。
- 初始化打印 8 字节 RDID，未校验厂商或容量。读到全 FF 或全 00 时仍可能报告已就绪，需核对接线、供电及型号对 RDID 的支持。

串口执行 `fram r 0x0 16` 可读取前 16 字节，单次可读 1 至 32 字节。
写入验证请先备份专用测试区，按 `fram w <地址> <字节> ...` 写入并回读，最后恢复原数据。
[CLI](../user_code/cli.c) 当前最多解析 8 个参数，扣除命令、子命令和地址，一次最多写 5 字节。
用一次超过 256 字节的 `devices_storage_write()` 和对应读操作验证自动分块。

## 内部 Flash 后端

`WITH_FLASH=1` 时 [flash_backend.c](flash/flash_backend.c) 接管 `devices_storage_*`，基于 [flash_storage.h](../protocol_code/flash_storage.h) 服务自动管理擦除，应用侧按字节地址读写，语义与 FRAM 一致。**定位为低频配置/状态存储**，不适合高频记录类写入。

- 写入按受影响的 16KB 块做读-改-擦-写：静态 16KB 块缓冲（4 字节对齐，仅该开关启用时占用 .bss）→ 读整块 → 修改目标区间 → 擦除 → 整块回写并校验。
- 事务锁由 flash 服务提供（递归），`flash_storage_acquire/release` 覆盖整个序列；原始 `flash_storage_*` 调用（含 CLI `flash` 命令）与后端事务被同一把锁串行化，不会插入 RMW 中间造成损坏。后端不自建互斥锁。
- **掉电风险窗口**：擦除后回写前掉电会丢失整块数据；写放大为每次写入至少擦写一个 16KB 块。对一致性有要求的业务需自行处理校验和恢复。
- Data Flash 原始服务在所有构建中可用（启动时解锁 4 个数据块），串口 `flash r/w/e` 可验证原始语义；`flash w/e` 仅限本地串口，TCP 前端拒绝。写入须先 `flash e <块>` 擦除。

## 换型号或接入新外设

1. 确认硬件资源。SPI 器件沿用[共享 SPI HAL](../../HAL/landtower_hal_spi.h)，其逻辑设备句柄保存独立配置。增加独立片选或控制器时，补齐 BSP 设备映射和端口定义，增加 IRQ 时同步配置辅助信号。
2. 在本目录新增器件子目录，放置芯片操作和私有配置。更换网卡时实现 [t1s_ops_t](../protocol_code/t1s_protocol.h)，缺少对应诊断寄存器时让 `devices_plca_diag()` 返回 -1。
3. 更换存储时核对地址宽度、写使能、页边界和忙等待要求。兼容现有指令的 FRAM 可先调整配置，其他器件需实现对应的读写时序。
4. 在 `devices.mk` 中按开关更新 `DEVICE_SRCS`、`DEVICE_INCS` 和 `DEVICE_DEFS`。新增开关时一并更新 `BUILD_VARIANT`（当前为 `-net…-storage…-flash…` 三字段），让各组合使用独立的中间文件目录。
5. 在 `devices.c` 选择后端，保留禁用时的返回约定。新增服务时在 `devices.h` 声明应用接口，依赖调度器的初始化放到任务中。
6. 分别构建启用和禁用组合。检查链接结果中是否残留旧器件符号，并按[移植指南](../PORTING.md)完成实板验收。
