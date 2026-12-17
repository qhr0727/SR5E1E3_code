# 构建、移植与验收

[工程首页](README.md) · [驱动与引脚](driver_code/README.md) · [协议与接口](protocol_code/README.md) · [外设与选型](device_code/README.md) · [任务与 CLI](user_code/README.md)

应用通过 `devices.h` 使用器件，通过 `protocol_code` 中的公共接口使用 SPI、CAN 和板级服务。外设驱动实现具体芯片的指令与时序。平台实现负责控制器、片选、引脚复用、中断、调试串口、时钟和复位。

## 在原板上构建

在 StellarStudio 7.0 的构建环境中，可直接从工程根目录执行表中的命令。默认 SDK 为 StellarESDK 1.5.0。使用普通 PowerShell 时，先将 SDK 工具加入当前会话的搜索路径。下面的示例对应本工程使用的 Windows 工具包。

```powershell
$tools = 'C:/StellarStudio-7.0/SDKS/TOOLS-1.4.0'
$env:PATH = "$tools/HostTools/CoreUtils/bin;$tools/Toolchain/ARM/MINGW64_NT/10.3-2021.10/bin;$env:PATH"
make.exe --version
arm-none-eabi-gcc.exe --version
```

安装在其他目录时，按实际位置调整 `$tools`，并在构建时传入 SDK 目录，例如 `make STELLAR_E_SDK_RELATIVE_PATH=D:/StellarStudio-7.0/SDKS/StellarESDK-1.5.0 all`。切换 SDK、编译器或生成配置后，在 IDE 中清理旧产物再重新构建。

| 构建命令 | 网卡 | 存储 | 默认 Debug 产物目录 |
| --- | --- | --- | --- |
| `make all` | LAN8651 | 关闭 | `Debug` |
| `make WITH_FRAM=1 all` | LAN8651 | SPI FRAM | `Debug-net1-storage1` |
| `make WITH_LAN8651=0 WITH_FRAM=1 all` | 关闭 | SPI FRAM | `Debug-net0-storage1` |
| `make WITH_LAN8651=0 all` | 关闭 | 关闭 | `Debug-net0-storage0` |

各目录位于 `build/sr5e1/Config/core1/`，文件名沿用 `fireware.elf`、`fireware.hex` 和 `fireware.bin`。默认配置保留原工程关闭 FRAM 初始化的行为。启用其他组合时，调试器应选择对应目录中的 ELF。各组合顺序构建，SDK 在工程根目录共用临时链接清单 `c_objs.lst`。

## 替换 MCU

1. 以 [driver_code/platform.mk](driver_code/platform.mk) 为入口接入新平台的 SDK、启动文件、链接脚本、FreeRTOS 移植、编译选项和时钟。可替换整个 `driver_code`，也可通过 `make PLATFORM_MK=path/to/platform.mk` 指定其他平台。新平台读取根 Makefile 提供的 `PORTABLE_SRCS`、`PORTABLE_INCS` 和 `PORTABLE_DEFS`。保留每层独立的头文件搜索路径可以在构建时发现越层引用。
2. 实现 [hal_board.h](protocol_code/hal_board.h) 的板级服务。初始化完成后需能使用标准输出和非阻塞控制台输入。当前平台的 printf 重定向在 `driver_code/debug_uart.c`。网络复位使用逻辑有效值，中断输入返回原始电平，下降沿回调须支持 FreeRTOS 的 FromISR API。硬件启动钩子见 `driver_code/system_boot.c`。
3. 实现 [spi_port.h](protocol_code/spi_port.h) 的 `spi_port_ops`。每次传输保持一次完整片选，发送指针为空时发送零，接收指针为空时丢弃数据，两个指针不可同时为空。8 位和 16 位接口的长度均以帧为单位。失败要释放片选、恢复控制器并返回负值。启动阶段不能只依赖尚未运行的系统节拍。
4. 通过 `hal_can()` 提供 [canp_ops_t](protocol_code/can_protocol.h)。检查帧长度、过滤、超时和接收队列的语义。当前板使用 CAN1，经典 CAN 默认 1 Mbit/s。
5. 复用 FreeRTOS 的任务、互斥锁、队列、静态分配、任务统计和 1 ms 节拍配置。当前网络栈和应用仍使用 FreeRTOS API。更换 RTOS 或改变节拍时，需要另行适配任务和同步接口，核对 1 ms 轮询是否会被截断为零。

本板的 `Config.gpio`、`clock_cfg.Sr5e1_clk`、`src-gen` 以及 StellarStudio 工程文件保留在生成工具原有位置。新平台可直接忽略这些文件，使用自己的引脚和时钟生成流程。原 `driver_code/spi_config.h` 的板级旧接口仍在，使用旧 `spi_protocol_*_array` 的外部代码需改用 [spi_protocol.h](protocol_code/spi_protocol.h) 中按逻辑端点传输的接口。

## 替换器件

- 在 [devices.mk](device_code/devices.mk) 选择文件和头文件目录，在 [devices.c](device_code/devices.c) 选择后端。应用只包含 [devices.h](device_code/devices.h)。新器件能使用现有硬件资源和接口时，改动集中在 `device_code`。
- 替换网卡时实现 [t1s_ops_t](protocol_code/t1s_protocol.h)，返回不含 FCS 的以太网帧，最大帧长 1536 字节。网络任务启动后才执行复位和初始化。更换芯片时更新 MAC、PLCA 默认值和诊断实现。没有相应寄存器时，诊断接口返回 -1。Microchip 的芯片识别和校准逻辑随 LAN8651 放在 [oa_tc6](device_code/lan8651/oa_tc6/LICENSE-NOTE.md) 中。
- 替换存储时保留容量和按地址读写接口。当前默认器件容量 32 KiB，地址 2 字节，每次最多传输 256 字节有效数据。更换型号需要检查容量、地址宽度、写使能、分页或忙等待要求。容量为零表示未启用或未就绪。原有 RDID 只用于打印，不能靠它判断芯片是否接好。
- 新器件如果更换总线类型、占用新的引脚或需要额外中断，需同步更新板级资源。当前两个 SPI 端点各占一条总线，若改为共享控制器，板级实现须为整次事务加总线互斥，并在切换设备时重新应用模式和速率。

## 原板 SPI 和中断

物理映射见 [board_pins.h](driver_code/board_pins.h)。驱动会在端点初始化时设置复用，与 `Config.gpio` 中的上电默认用途一起核对，尤其注意 PG6、PG8 和 PE8。

| 逻辑端点 | 控制器 | SCK / MISO / MOSI / CS | 额外引脚 | 目标上限 | 按 SDK 时钟树推算的 SCK |
| --- | --- | --- | --- | --- | --- |
| `SPI_PORT_NETWORK` | SPI4 | PG5 / PG6 / PG7 / PG8 | PI1 复位，PI0 EXTI0 | 15 MHz | 9.375 MHz |
| `SPI_PORT_STORAGE` | SPI1 | PE7 / PE6 / PE5 / PE8 | 无 | 7.5 MHz | 4.6875 MHz |

当前 SDK 的 `spi_dev_get_clock()` 对 SPI1、SPI4 返回 PCLK2，即 150 MHz。原先固定四分频和八分频对应 37.5 MHz 和 18.75 MHz。新驱动在可用的二次幂分频中选择满足上限的最快一档。目标上限沿用原注释中的预期速率，配置位于 `lan8651.h`、`spi_fram.h`，单次事务超时均为 20 ms。实际频率、器件允许的时钟及网络吞吐量需结合对应型号手册和实板测量确认。

## 构建检查

修改分层接口或构建清单后，按上表顺序构建四种组合。检查各自的 ELF 和链接映射文件，避免将其他组合遗留的目标文件误认为本次链接内容。以下命令在已配置工具链的 PowerShell 中执行。

```powershell
$root = 'build/sr5e1/Config/core1'
foreach ($variant in 'Debug','Debug-net1-storage1','Debug-net0-storage1','Debug-net0-storage0') {
    Write-Output $variant
    arm-none-eabi-nm.exe --defined-only "$root/$variant/fireware.elf" |
        Select-String ' (cli_execute|canp_can1_ops|lan8651_t1s_ops|TC6_Init|fram_storage_init)$'
}
```

四种组合都应含 `cli_execute` 和 `canp_can1_ops`。仅网卡启用时应出现 `lan8651_t1s_ops`、`TC6_Init`，仅存储启用时应出现 `fram_storage_init`。此检查针对当前 Debug 配置，开启链接时优化后符号可能被内联或改名。

检查各层编译依赖时，在对应目录的 `fireware.map` 中找 `LOAD` 条目，再查看相应目标旁的 `.d` 文件。驱动应独立于具体器件和应用头。协议层不应包含器件头或寄存器头。应用经 `device_code/devices.h` 使用器件服务。平台统一预包含的 `driver_code/FreeRTOSConfig.h` 适用于所有编译单元。

## 实板验收

实板验收建议按以下顺序进行。

1. 检查冷启动、串口 460800 8N1、心跳、LED 和 `ver` 输出。在允许复位的测试台上验证暖复位。
2. 用逻辑分析仪确认实际 SCK、低有效片选、复位脉宽、IRQ 下降沿和 SPI 超时后的片选释放。
3. 验证 CAN 回环或对端收发。网卡启用时测试 `net`、`plca`、默认地址 192.168.1.100 的 ping、UDP 5000 回显和 TCP 23 CLI。网卡禁用时验证串口 CLI 仍可用。
4. 存储启用时先读 ID，在专用测试区备份后验证跨 256 字节边界的写入和回读，恢复原数据。未启用时确认 `fram` 提示不可用。
