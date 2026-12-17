# lwIP 来源与许可说明

## 来源

- 仓库: https://github.com/lwip-tcpip/lwip
- 版本: STABLE-2_2_0_RELEASE (lwIP 2.2.0)
- 许可证: BSD 风格 (见各源文件版权头, 已原样保留), 可闭源商用。
- 拷贝范围: src/core (含 ipv4) 与 src/include；src/apps 未使用。
  未参与编译的文件 (dns/altcp 等) 随源码保留, 不加入 Makefile。

## 本工程移植层 (port/)

- lwipopts.h: NO_SYS=0 + netconn (无 socket), 静态 IP, MEM 走 FreeRTOS heap_4。
- arch/cc.h、arch/sys_arch.h、arch/perf.h: GCC/Cortex-M7 + FreeRTOS 抽象。
- sys_arch.c: 信号量/互斥/邮箱/线程/时间的 FreeRTOS 实现, 参照官方
  FreeRTOS port 语义精简编写。

## 集成位置

- netif 胶水与任务组织: user_code/net_stack.c (对接 t1s_protocol)。
- 远程 CLI (telnet 23): user_code/cli_tcp.c (netconn)。
- UDP 回显 (5000): user_code/net_stack.c udp_echo_task (netconn)。
