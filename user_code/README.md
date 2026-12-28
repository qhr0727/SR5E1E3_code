# 应用层开发与调试

[工程概览](../README.md) · [构建与移植](../PORTING.md)

## 当前固件入口

在父仓根目录执行 `make all BOARD=SR5E1E3`。单板产物固定在 `SR5E1E3/build/sr5e1/Config/core1/Debug/`。

父仓 [main.c](../../src/main.c) 显式调用两个独立的初始化入口。移除对应调用并重新构建即可停用该项。

- [Lan8651SpiTest_Init()](../../app/labs/lan8651_spi_test.c) 在调度前绑定逻辑 SPI 通道、创建静态任务。调度后，任务执行 MAC-PHY 复位、TC6 初始化和多次器件 ID 读取。此验证无需网络对端。
- [devices_storage_init()](../device_code/devices.c) 只准备片内 Data Flash 存储服务，独立于 LAN8651。

LAN8651 通过父仓 [SPI Driver](../../drivers/include/spi.h) 访问 [Board 表](../../bsp/board/zfevb_sr5e1e3/board_spi_config.h) 逻辑通道 0，对应 SPI4。TX 和 RX 默认都使用中断，可在板表中分别指定空闲 DMA2 通道。SDK 管理 DMA1，父仓 HAL 管理 DMA2。

静态任务 `LanSpi` 的优先级为 2，栈深度为 1024 字。TC6 初始化成功后，任务读取 3 次 DEVID，确认结果一致且非全零、非全一，通过 HOST 串口上报结果后退出。日志中的 `TC6 init failed`、`ID read failed` 和 `invalid or unstable ID` 分别表示初始化失败、寄存器读取失败和 ID 无效或不一致。

**默认入口不启动下文的单板演示任务、lwIP、串口 CLI 或 TCP CLI。** SPI 验收以 TC6 初始化结果、器件 ID 和总线波形为准。

## 板级演示任务

本目录保留 FreeRTOS 演示任务、lwIP 网络接口和命令行。网络演示从 [devices.h](../device_code/devices.h) 获取 T1S 操作表，通过 [hal_board.h](../protocol_code/hal_board.h) 访问控制台、LED、时间和 CAN 通道。

1. 集成完整演示时，先初始化演示所需的平台、串口、RGB PWM 和逻辑 SPI 通道，避免测试任务和网络任务重复初始化同一个 MAC-PHY。
2. [rtos_demo.c](rtos_demo.c) 中的 `rtos_demo_start()` 创建 LED 和日志任务，调用 `net_stack_start()` 后自行启动调度器。共用入口与板级演示只应由一方启动调度器。
3. [net_stack.c](net_stack.c) 创建 `net_task` 并接入 lwIP、UDP 回显和远程 CLI。网卡硬件初始化在调度器启动后执行，复位流程可以使用任务延时。

| 任务 | 优先级 | 栈深度（字） | 工作内容 |
| --- | --- | --- | --- |
| `led_task` | 2 | 512 | 每 500 ms 翻转红灯亮度 |
| `log_task` | 1 | 1024 | 每 5 s 通过串口打印心跳与毫秒计数 |
| `net_task` | 3 | 1024 | T1S 初始化、收帧、串口轮询及每 30 s 的网络状态日志 |
| lwIP 核心线程 | 3 | 1024 | 处理协议、定时器和投递到核心线程的回调 |
| `udp_echo` | 2 | 768 | 将收到的数据报原样发回来源地址和端口 |
| `cli_tcp` | 3 | 1024 | 监听 TCP 连接，逐个处理远程会话 |

当前移植每字 4 字节，系统节拍 1 ms。空闲和软件定时器任务的静态内存、栈溢出钩子位于 [rtos_demo.c](rtos_demo.c)。lwIP 线程参数见 [lwipopts.h](../protocol_code/lwip/port/lwipopts.h)。

## 网络路径

[net_stack.h](net_stack.h) 默认配置静态地址 `192.168.1.100/24`、网关 `192.168.1.1` 和 UDP 回显端口 `5000`。远程 CLI 端口由 [cli_tcp.h](cli_tcp.h) 中的 `CLI_TCP_PORT` 定义，默认值为 `23`。

- **初始化**　`devices_net()` 提供 T1S 操作表。初始化失败后等待 1 s 再试，等待期间继续轮询串口。成功后通过 `tcpip_callback()` 在 lwIP 核心线程设置链路，触发免费 ARP。
- **接收**　`net_task` 用 `t1s_wait_event()` 等待中断，超时 1 ms。`netif_rx_feed()` 循环调用 `t1s_receive()`，把帧复制到 `pbuf` 并交给 `tcpip_input()`。投递失败时释放缓冲，分配失败时累加 `rx_alloc_drop`。
- **发送**　lwIP 调用 `netif_linkoutput()`，把 `pbuf` 链复制到连续缓冲后调用 `t1s_transmit()`。接口 MTU 为 1500 字节，帧缓冲上限由 `T1S_MAX_FRAME_SIZE` 定义。
- **设备未就绪**　网络任务在重试间隔中轮询串口。初始化成功前，`net` 和 `plca` 返回 `network unavailable`。

## CLI 输入与命令

串口和 TCP 都把完整命令行交给 [cli.c](cli.c) 的 `cli_execute()`。命令名区分大小写，参数之间使用空格。两个前端的行缓冲各容纳 127 字节有效输入，超出的字符会被忽略。

| 项目 | 调试串口 | TCP / Telnet |
| --- | --- | --- |
| 入口 | `cli_uart_poll()` 读取 `hal_console_read()` | [cli_tcp.c](cli_tcp.c) 的 `cli_tcp_input_byte()` |
| 回显 | 板端回显，终端关闭本地回显 | 客户端本地回显 |
| 提交 | CR 或 LF，建议只发一个 | CR 或 LF，CR LF 和 CR NUL 均合并为一次提交 |
| 退格 | BS（`08`）、DEL（`7F`） | BS、DEL、Telnet IAC EC（`FF F7`） |

TCP 服务一次处理一个会话，过滤 Telnet 选项协商和子协商。当前远程命令明文传输且没有认证，可执行复位及 CAN 发送等操作，建议仅在隔离的调试网络开放。原始 `flash` 命令要求片内存储已就绪。`flash w` 和 `flash e` 仅限本地串口，TCP 前端会拒绝。擦除会清空整个 16 KiB 块，请只在已备份的专用测试区操作。

| 输入 | 作用与限制 |
| --- | --- |
| `help`、`echo hello` | 查看帮助或检查终端输入 |
| `ver`、`uptime` | 查看编译时间、板级信息及运行时间 |
| `ps`、`free` | 查看任务状态、栈余量、当前及历史最小空闲堆 |
| `led g 50` | 设置 r、g、b 通道亮度，范围 0 到 100。红灯会被周期任务覆盖 |
| `net` | 查看 IP、链路、收发及丢包计数。TCP 的 `retry` 使用 lwIP 丢段计数近似 |
| `plca`、`plca on 1 8`、`plca off` | 查询诊断、按节点 ID 和节点数启用 PLCA、请求切回 CSMA/CD。关闭后按[器件指南](../device_code/README.md)核对使能位 |
| `can send 0x123 0x11 0x22` | 发送经典 CAN 标准帧，ID 和数据可用十进制或 `0x` 前缀 |
| `can rx 100` | 等待一帧，省略超时参数时默认 100 ms |
| `flash r <地址> <长度>` | 读 Data Flash 原始服务，1 到 32 字节，两个前端均可用 |
| `flash w <地址> <字节...>`、`flash e <块 0-3>` | 写/擦 Data Flash，**仅限本地串口**。写入须先擦除对应块，原始写入不自动擦除 |
| `exit`、`quit` | 断开当前 TCP 会话，串口保持打开 |
| `reboot` | 请求板级复位，执行前确认测试台允许复位 |

**参数上限**　`CLI_MAX_ARGS` 为 8，计入命令名、子命令和地址或 ID 后，`can send` 和 `flash w` 每次实际最多接收 5 个数据字节。当前帮助给出的上限偏高，多余参数会被忽略。

## 添加命令或任务

在 [cli.c](cli.c) 中定义处理函数并将它加入 `cli_cmds[]`。下面的命令可以用来检查两个前端的输出路由。

```c
#include "cli.h"

static void cmd_ping(int argc, char **argv, cli_out_fn out, void *ctx)
{
    (void)argc;
    (void)argv;
    out("pong\r\n", ctx);
}
```

1. 在注册表增加 `{"ping", cmd_ping},`，同步更新 `cmd_help()`。结果通过 `out()` 或 `cli_printf()` 返回到发起命令的终端。
2. 在处理函数中校验参数个数、数值范围和设备状态。串口命令在网络收帧任务执行，长耗时操作宜通过队列交给独立任务，入队时复制所需数据。
3. 新任务的源文件加入单板 [Makefile](../Makefile) 的 `APP_SRCS`。在 `rtos_demo_start()` 中创建任务并检查 `xTaskCreate()` 的返回值。周期任务可参考 `rtos_led_task()` 的 `vTaskDelayUntil()`。
4. 通过 `ps` 和 `free` 检查负载下的栈与堆余量。增加任务数量时留意 `cmd_ps()` 的固定 512 字节缓冲，`vTaskList()` 没有长度参数。

## 完整演示的联调检查

1. 串口设置为 460800、8N1。观察启动日志和心跳，用 `ver` 确认固件，再用 `uptime` 检查计时。
2. 在同一网段执行 `ping 192.168.1.100`。向 UDP 5000 发送短报文并核对回包，再用 Telnet 客户端连接 TCP 23。若失败，先从串口检查 `net`、`plca` 和初始化重试日志。
3. 在两个前端分别输入 `upto`、按一次退格、继续输入 `ime` 并回车。预期返回运行时间。若远程显示和执行结果不一致，抓取 TCP 载荷核对退格字节和客户端本地回显设置。
4. 串口与 TCP 的命令解析和格式化使用共享静态缓冲。并发执行可能相互覆盖，排查异常输出时先单独验证各前端。
