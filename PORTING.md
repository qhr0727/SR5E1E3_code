# 构建、移植与验收

[工程首页](README.md) · [驱动与引脚](driver_code/README.md) · [协议与接口](protocol_code/README.md) · [外设与选型](device_code/README.md) · [任务与 CLI](user_code/README.md)

应用通过 `devices.h` 使用器件。SPI 器件使用主仓 [共享 SPI HAL](../../HAL/landtower_hal_spi.h)，CAN、UART、Data Flash 和板级服务继续使用 `protocol_code` 中的公共接口。外设驱动实现具体芯片的指令与时序。平台实现负责控制器、片选、引脚复用、中断、调试串口、时钟和复位。

## 在原板上构建

固件入口使用父仓 `src/main.c`。该文件仍保留 NXP 初始化，SR5E1E3 已提供 `hal_platform_init()` 的实现，等待共用入口接入。

工程将构建所需的 StellarESDK 1.5.0 模块和 CommonBuild 资源放在 SDK/ZFEVB_SR5E1E3/，不需要安装 StellarStudio。构建环境仍需提供 GNU Arm Embedded 10.3、GNU Make，以及 SDK Makefile 使用的 GNU 命令行工具（如 pwd、tr、find、sed、rm、mkdir）。以下命令展示 PowerShell 配置方式，路径按本机安装调整。

在 Windows 上使用 StellarStudio 配套的 Make 时，只需将 `HostTools/CoreUtils/bin` 加入 `PATH`。当前单板会从同一工具包中定位 GNU Arm Embedded 10.3，设置仅在本次构建及其子进程中生效。使用独立工具链时，可以将其 `bin` 目录加入 `PATH`，或者显式指定 `STELLAR_E_SDK_TOOLCHAIN_PATH`。显式指定优先于自动查找。

在主仓根目录执行以下命令。第二条展示如何指定独立工具链，路径按实际安装位置调整。

```powershell
make all BOARD=SR5E1E3
make all BOARD=SR5E1E3 STELLAR_E_SDK_TOOLCHAIN_PATH=D:/toolchains/arm-gnu-10.3/bin
```

在单板目录内执行 `make all` 即可。工程位于主仓的 `SOC/SR5E1E3_code/` 时，`COMMON_ROOT` 默认指向主仓根目录，可通过 `make COMMON_ROOT=F:/work/code/LT_IntegratedElectronics all` 指定公共代码根目录。Makefile 使用 `vpath` 在该目录下查找 `APP/%.c`、`BSP/%.c` 和 `HAL/%.c`。当前共享源码清单包含 `HAL/landtower_hal_spi.c`，头文件路径为 `$(COMMON_ROOT)/HAL`，对象和依赖文件保存在各构建组合自己的 `HAL/` 子目录。SDK 默认从单板目录内读取 `SDK/ZFEVB_SR5E1E3/`，也可用 `make STELLAR_E_SDK_RELATIVE_PATH=D:/sdk/ZFEVB_SR5E1E3 all` 指定另一份 SDK。更换编译器或 SDK 后应使用 `make -B all` 强制重编。

| 构建命令 | 网卡 | 存储 | 默认 Debug 产物目录 |
| --- | --- | --- | --- |
| `make all` | LAN8651 | 关闭 | `Debug` |
| `make WITH_FRAM=1 all` | LAN8651 | SPI FRAM | `Debug-net1-storage1-flash0` |
| `make WITH_LAN8651=0 WITH_FRAM=1 all` | 关闭 | SPI FRAM | `Debug-net0-storage1-flash0` |
| `make WITH_LAN8651=0 all` | 关闭 | 关闭 | `Debug-net0-storage0-flash0` |
| `make WITH_FLASH=1 all` | LAN8651 | 内部 Flash | `Debug-net1-storage0-flash1` |
| `make WITH_LAN8651=0 WITH_FLASH=1 all` | 关闭 | 内部 Flash | `Debug-net0-storage0-flash1` |

`WITH_FRAM` 与 `WITH_FLASH` 互斥，同时为 1 时构建报错。各目录位于 `build/sr5e1/Config/core1/`，文件名沿用 `fireware.elf`、`fireware.hex` 和 `fireware.bin`。默认配置保留原工程关闭 FRAM 初始化的行为。启用其他组合时，调试器应选择对应目录中的 ELF。各组合顺序构建，SDK 在工程根目录共用临时链接清单 `c_objs.lst`。

## 替换 MCU

1. 以 [driver_code/platform.mk](driver_code/platform.mk) 为入口接入新平台的 SDK、启动文件、链接脚本、FreeRTOS 移植、编译选项和时钟。可替换整个 `driver_code`，也可通过 `make PLATFORM_MK=path/to/platform.mk` 指定其他平台。新平台读取根 Makefile 提供的 `PORTABLE_SRCS`、`PORTABLE_INCS` 和 `PORTABLE_DEFS`。保留每层独立的头文件搜索路径可以在构建时发现越层引用。
2. 实现 [hal_board.h](protocol_code/hal_board.h) 的板级服务。初始化完成后需能使用标准输出和非阻塞控制台输入。当前平台的 printf 重定向在 `driver_code/uart_config.c`。网络复位使用逻辑有效值，中断输入返回原始电平，下降沿回调须支持 FreeRTOS 的 FromISR API。硬件启动钩子见 `driver_code/system_boot.c`。
3. 实现 [uart_protocol.h](protocol_code/uart_protocol.h) 的控制台端口。读取返回实际字节数，`timeout_ms=0` 真非阻塞；发送超时为整次预算。当前平台由父仓 UART Driver 管理 UART3，平台适配层只提供协议接口和标准输出重定向。
4. 实现 [flash_storage.h](protocol_code/flash_storage.h) 的 Data Flash 服务。核对目标芯片数据区基址、块布局、编程页对齐（当前 SSD 要求 dest%8==0、(source|size)%4==0）与解锁流程。写入经对齐暂存拼页，递归事务锁覆盖复合操作。无片内数据闪存的芯片可让服务返回失败，应用侧容量为 0。
5. 为 [共享 SPI HAL](../../HAL/landtower_hal_spi.h) 实现 BSP 端口 [bsp_spi_port.h](BSP/bsp_spi_port.h)。端口负责设备到控制器的映射、引脚复用、配置、数据搬运、片选和毫秒计时。HAL 管理逻辑设备句柄、控制器互斥、消息链和超时预算。长度统一按字节计，16 位帧要求偶数字节和双字节对齐。空发送指针发送配置的填充值，空接收指针丢弃数据。出错返回前，BSP 必须停止硬件对缓冲区的访问。启动阶段不能只依赖尚未运行的系统节拍。
6. 通过 `hal_can()` 提供 [canp_ops_t](protocol_code/can_protocol.h)。检查帧长度、过滤、超时和接收队列的语义。当前板使用 CAN1，经典 CAN 默认 1 Mbit/s。
7. 复用 FreeRTOS 的任务、互斥锁、队列、静态分配、任务统计和 1 ms 节拍配置。当前网络栈和应用仍使用 FreeRTOS API。更换 RTOS 或改变节拍时，需要另行适配任务和同步接口，核对 1 ms 轮询是否会被截断为零。

本板的 `Config.gpio`、`clock_cfg.Sr5e1_clk`、`src-gen` 以及 StellarStudio 工程文件保留在生成工具原有位置。新平台可直接忽略这些文件，使用自己的引脚和时钟生成流程。SPI 的旧中间封装和数组包装接口已移除，器件统一使用 `hal_spi_*`。SR5E1E3 的寄存器、时钟、引脚、片选和 DMA 适配位于 `BSP/bsp_spi_port.c`。

## 替换器件

- 在 [devices.mk](device_code/devices.mk) 选择文件和头文件目录，在 [devices.c](device_code/devices.c) 选择后端。应用只包含 [devices.h](device_code/devices.h)。新器件能使用现有硬件资源和接口时，改动集中在 `device_code`。
- 替换网卡时实现 [t1s_ops_t](protocol_code/t1s_protocol.h)，返回不含 FCS 的以太网帧，最大帧长 1536 字节。网络任务启动后才执行复位和初始化。更换芯片时更新 MAC、PLCA 默认值和诊断实现。没有相应寄存器时，诊断接口返回 -1。Microchip 的芯片识别和校准逻辑随 LAN8651 放在 [oa_tc6](device_code/lan8651/oa_tc6/LICENSE-NOTE.md) 中。
- 替换存储时保留容量和按地址读写接口。当前默认器件容量 32 KiB，地址 2 字节，每次最多传输 256 字节有效数据。更换型号需要检查容量、地址宽度、写使能、分页或忙等待要求。容量为零表示未启用或未就绪。原有 RDID 只用于打印，不能靠它判断芯片是否接好。
- 新器件如果更换总线类型、占用新的引脚或需要额外中断，需同步更新板级资源。逻辑设备映射位于 `BSP/bsp_board_devices.h`，物理信号资源位于 `BSP/bsp_board_pinmux.h`。共享控制器的设备应映射到相同的 BSP 控制器编号，HAL 会在整次消息期间持有对应的控制器锁。

## 原板 SPI 和中断

物理 SPI 信号映射见 [bsp_board_pinmux.h](BSP/bsp_board_pinmux.h)，设备级 CS/IRQ/RESET 映射见 [bsp_board_devices.h](BSP/bsp_board_devices.h)。驱动会在实例配置时设置复用，与 `Config.gpio` 中的上电默认用途一起核对，尤其注意 SPI2 的 PG11/PF2/PF3，以及设备片选 PG8 和 PE8。

| 逻辑端点 | 控制器 | SCK / MISO / MOSI / CS | 额外引脚 | 目标上限 | 按 SDK 时钟树推算的 SCK |
| --- | --- | --- | --- | --- | --- |
| LAN8651 网络设备 | SPI4 | PG5 / PG6 / PG7 / PG8 | PI1 复位，PI0 EXTI0 | 15 MHz | 9.375 MHz |
| FRAM 存储设备 | SPI1 | PE7 / PE6 / PE5 / PE8 | 无 | 7.5 MHz | 4.6875 MHz |

当前 SDK 的 `spi_dev_get_clock()` 对 SPI1、SPI4 返回 PCLK2，即 150 MHz。原先固定四分频和八分频对应 37.5 MHz 和 18.75 MHz。新驱动在可用的二次幂分频中选择满足上限的最快一档。目标上限沿用原注释中的预期速率，配置位于 `lan8651.h`、`spi_fram.h`，单次事务超时均为 20 ms。实际频率、器件允许的时钟及网络吞吐量需结合对应型号手册和实板测量确认。

## 构建检查

修改分层接口或构建清单后，按上表顺序构建各组合。检查各自的 ELF 和链接映射文件，避免将其他组合遗留的目标文件误认为本次链接内容。以下命令在已配置工具链的 PowerShell 中执行。

```powershell
$root = 'build/sr5e1/Config/core1'
foreach ($variant in 'Debug','Debug-net1-storage1-flash0','Debug-net0-storage1-flash0','Debug-net0-storage0-flash0','Debug-net1-storage0-flash1','Debug-net0-storage0-flash1') {
    Write-Output $variant
    arm-none-eabi-nm.exe --defined-only "$root/$variant/fireware.elf" |
        Select-String ' (cli_execute|canp_can1_ops|uart_protocol_init|flash_storage_init|lan8651_t1s_ops|TC6_Init|fram_storage_init|flash_backend_init)$'
}
```

各组合都应含 `cli_execute`、`canp_can1_ops`、`uart_protocol_init` 和 `flash_storage_init`。仅网卡启用时应出现 `lan8651_t1s_ops`、`TC6_Init`，仅 FRAM 启用时应出现 `fram_storage_init`，仅 Flash 后端启用时应出现 `flash_backend_init`。此检查针对当前 Debug 配置，开启链接时优化后符号可能被内联或改名。同时核对 map 文件 .bss：256 字节 UART 接收环在所有构建，16KB 块缓冲仅出现在 `WITH_FLASH=1` 构建。

检查各层编译依赖时，在对应目录的 `fireware.map` 中找 `LOAD` 条目，再查看相应目标旁的 `.d` 文件。驱动应独立于具体器件和应用头。协议层不应包含器件头或寄存器头。应用经 `device_code/devices.h` 使用器件服务。平台构建统一预包含 `FreeRTOS/config/FreeRTOSConfig.h`，内核 V11.1.0 源码和 GCC ARM_CM4F 移植层也从单板目录的 `FreeRTOS/Source` 编译。该板级集成使用 ARM 或 HIGHTEC GCC 工具链。

## 实板验收

实板验收建议按以下顺序进行。

1. 检查冷启动、串口 460800 8N1、心跳、LED 和 `ver` 输出。在允许复位的测试台上验证暖复位。
2. 用逻辑分析仪确认实际 SCK、低有效片选、复位脉宽、IRQ 下降沿和 SPI 超时后的片选释放。
3. 验证 CAN 回环或对端收发。网卡启用时测试 `net`、`plca`、默认地址 192.168.1.100 的 ping、UDP 5000 回显和 TCP 23 CLI。网卡禁用时验证串口 CLI 仍可用。
4. 存储启用时先读 ID，在专用测试区备份后验证跨 256 字节边界的写入和回读，恢复原数据。未启用时确认 `fram` 提示不可用。
5. Data Flash 原始服务：串口执行 `flash e 0` → `flash w 0x0 …` → `flash r 0x0 16` 回读一致；未擦除页写入返回失败；非对齐地址/长度写入正确；TCP 前端执行 `flash w/e` 被拒绝。`WITH_FLASH=1` 时验证 `fram r/w` 经统一接口回读一致、跨 16KB 块写入正确，擦写后掉电重启抽查数据保持。
6. UART 接管：无输入时控制台读取立即返回 0（不泄露陈旧缓冲），连续快速输入不丢行。
