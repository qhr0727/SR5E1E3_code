# libtc6 来源与许可说明

## 来源

- 仓库: https://github.com/MicrochipTech/oa-tc6-lib
- 内容: Microchip OPEN Alliance TC6 Protocol Driver for LAN8650/1 (V3.1.7)
- 拷贝文件: libtc6/src/tc6.c、tc6-regs.c、tc6-queue.h 与 libtc6/inc/tc6.h、tc6-regs.h
- 原版权头保留未改动；tc6-conf.h 为本工程基于官方 cfg-example 的裁剪配置。

## 许可状态（重要）

该仓库**没有 LICENSE 文件**，源文件头为 Microchip 标准 "All rights reserved"
免责声明，未包含明确的开源授权条款。

- 当前用途：内部研发/评估。
- **商用发布前必须向 Microchip 确认授权条款**（通常此类驱动示例代码允许
  与 Microchip 器件配套使用，但需书面确认）。
- 若授权不满足要求，备选路线：抽离本工程已实测的 TC6 实现为自研通用模块。

## 集成说明

- 本工程以同步 SPI 模式集成：TC6_CB_OnSpiTransaction 内阻塞传输完成后
  立即调用 TC6_SpiBufferDone（tc6.h 官方注释明确允许同步实现）。
- TC6_CB_OnExtendedStatus 由 tc6-regs.c 实现，胶水层 oa_tc6_port.c 不重复定义。
- libtc6 回调为全局符号，当前配置 TC6_MAX_INSTANCES=1（单 MAC-PHY）。
