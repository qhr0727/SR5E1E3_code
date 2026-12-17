/*
 * cli.c
 *
 * RTOS 命令行核心与内置命令 + 串口本地前端
 * 命令: help ps free uptime net led echo ver reboot can fram
 * 远程 TCP 前端见 cli_tcp.c 两者共用 cli_execute
 */

#include "cli.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "FreeRTOS.h"
#include "task.h"

#include "driver_headfile.h"
#include "net_stack.h"
#include "cli_tcp.h"

#include <platform.h>

#define CLI_MAX_ARGS    8
#define CLI_LINE_MAX    128

/* ST SR5E1_MCTK 1.3.0 的 mc_interface.c 中 MCI_Reset_Motor 使用的功能复位请求值。 */
#define SR5E1_FSWRR_KEY         0xF41B84D1UL
#define REBOOT_TIMEOUT_MS       100U

static char fmt_buf[256];                                                       // 格式化输出暂存

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     格式化输出到当前前端
//-------------------------------------------------------------------------------------------------------------------
static void cli_printf (cli_out_fn out, void *ctx, const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(fmt_buf, sizeof(fmt_buf), fmt, ap);
    va_end(ap);
    out(fmt_buf, ctx);
}

//-------------------------------------------------------------------------------------------------------------------
// 内置命令
//-------------------------------------------------------------------------------------------------------------------
static void cmd_help (int argc, char **argv, cli_out_fn out, void *ctx)
{
    (void)argc; (void)argv;
    out("commands:\r\n", ctx);
    out("  help            show this list\r\n", ctx);
    out("  ps              task list (state/prio/stack)\r\n", ctx);
    out("  free            heap free / min-ever\r\n", ctx);
    out("  uptime          system up time\r\n", ctx);
    out("  net             link / ip / counters\r\n", ctx);
    out("  led <r|g|b> <0-100>  set RGB brightness\r\n", ctx);
    out("  echo <text>     print text\r\n", ctx);
    out("  ver             firmware build info\r\n", ctx);
    out("  plca [off|on id count]  show/set PLCA mode\r\n", ctx);
    out("  can send <id> <b0..b7>  send CAN frame (hex/dec)\r\n", ctx);
    out("  can rx [timeout_ms]     receive one CAN frame\r\n", ctx);
    out("  fram w <addr> <b0..b5>  write FRAM bytes\r\n", ctx);
    out("  fram r <addr> <len>     read FRAM bytes\r\n", ctx);
    out("  reboot          system reset\r\n", ctx);
    out("  exit/quit       close remote session\r\n", ctx);
}

static void cmd_ps (int argc, char **argv, cli_out_fn out, void *ctx)
{
    static char ps_buf[512];

    (void)argc; (void)argv;
    vTaskList(ps_buf);                                                          // 需 configUSE_TRACE_FACILITY=1
    out(ps_buf, ctx);
}

static void cmd_free (int argc, char **argv, cli_out_fn out, void *ctx)
{
    (void)argc; (void)argv;
    cli_printf(out, ctx, "heap free=%u min-ever=%u (total=%u)\r\n",
               (unsigned)xPortGetFreeHeapSize(),
               (unsigned)xPortGetMinimumEverFreeHeapSize(),
               (unsigned)configTOTAL_HEAP_SIZE);
}

static void cmd_uptime (int argc, char **argv, cli_out_fn out, void *ctx)
{
    uint64_t ms = osal_get_tick();

    (void)argc; (void)argv;
    cli_printf(out, ctx, "up %lu s (%lu ms tick)\r\n",
               (unsigned long)(ms / 1000ULL), (unsigned long)ms);
}

static void cmd_net (int argc, char **argv, cli_out_fn out, void *ctx)
{
    const uint8_t *ip = net_stack_ip();
    const cli_tcp_stats_t *tcp = cli_tcp_get_stats();
    uint32_t arp, icmp, udp, drop;
    t1s_link_state_t link;
    t1s_stats_t eth;

    (void)argc; (void)argv;
    net_stack_get_stats(&arp, &icmp, &udp, &drop);
    t1s_link_state(net_stack_t1s_ops(), &link);
    t1s_get_stats(net_stack_t1s_ops(), &eth);
    cli_printf(out, ctx, "ip %u.%u.%u.%u  link=%d plca=%d\r\n",
               ip[0], ip[1], ip[2], ip[3], link.link_up, link.plca_synced);
    cli_printf(out, ctx, "eth rx=%lu tx=%lu err=%lu\r\n",
               (unsigned long)eth.rx_frames, (unsigned long)eth.tx_frames,
               (unsigned long)eth.rx_errors);
    cli_printf(out, ctx, "arp_tx=%lu icmp_tx=%lu udp_tx=%lu drop=%lu\r\n",
               (unsigned long)arp, (unsigned long)icmp, (unsigned long)udp, (unsigned long)drop);
    cli_printf(out, ctx, "tcp %s rxerr=%lu retry=%lu timeout=%lu rst=%lu\r\n",
               cli_tcp_state_name(), (unsigned long)tcp->rx_errors,
               (unsigned long)tcp->retransmits, (unsigned long)tcp->timeouts,
               (unsigned long)tcp->resets);
}

static void cmd_led (int argc, char **argv, cli_out_fn out, void *ctx)
{
    system_led_channle_enum ch;
    int val;

    if(argc < 3)
    {
        out("usage: led <r|g|b> <0-100>\r\n", ctx);
        return;
    }
    if('r' == argv[1][0])      ch = SYSTEM_LED_RED;
    else if('g' == argv[1][0]) ch = SYSTEM_LED_GREEN;
    else if('b' == argv[1][0]) ch = SYSTEM_LED_BLUE;
    else
    {
        out("bad channel\r\n", ctx);
        return;
    }
    val = atoi(argv[2]);
    if((val < 0) || (val > 100))
    {
        out("bad brightness\r\n", ctx);
        return;
    }
    system_rgb_control(ch, (uint8_t)val);
    out("ok\r\n", ctx);
}

static void cmd_echo (int argc, char **argv, cli_out_fn out, void *ctx)
{
    int i;

    for(i = 1; i < argc; i ++)
    {
        out(argv[i], ctx);
        out((i < (argc - 1)) ? " " : "\r\n", ctx);
    }
    if(1 == argc)
    {
        out("\r\n", ctx);
    }
}

static void cmd_ver (int argc, char **argv, cli_out_fn out, void *ctx)
{
    (void)argc; (void)argv;
    /* 复位标志可能累积，只读，保留故障现场。 */
    cli_printf(out, ctx, "SR5E1E3 FreeRTOS CLI  build " __DATE__ " " __TIME__ "\r\n"
               "RCC FESR=0x%08lX DESR=0x%08lX\r\n",
               (unsigned long)RCC->FESR, (unsigned long)RCC->DESR);
}

static void cmd_reboot (int argc, char **argv, cli_out_fn out, void *ctx)
{
    (void)argc; (void)argv;
    out("rebooting...\r\n", ctx);

    /* 直接请求 RCC 功能复位。IWDG1 超时会锁存 FCCU 通道 8 的故障。 */
    __DSB();
    RCC->FSWRR = SR5E1_FSWRR_KEY;
    __DSB();

    /* 请求未生效时让出 CPU，超时后返回 CLI，避免 net_task 饿死低优先级任务。 */
    vTaskDelay(pdMS_TO_TICKS(REBOOT_TIMEOUT_MS));
    out("reboot failed: RCC reset timed out\r\n", ctx);
}

static void cmd_plca (int argc, char **argv, cli_out_fn out, void *ctx)
{
    uint32_t c0 = 0, c1 = 0, sts = 0;

    if((argc >= 2) && (0 == strcmp(argv[1], "off")))
    {
        t1s_set_plca(net_stack_t1s_ops(), 0, 0, 0);
        out("plca disabled (CSMA/CD)\r\n", ctx);
    }
    else if((argc >= 2) && (0 == strcmp(argv[1], "on")))
    {
        uint32_t id  = (argc > 2) ? (uint32_t)atoi(argv[2]) : LAN8651_PLCA_NODE_ID;
        uint32_t cnt = (argc > 3) ? (uint32_t)atoi(argv[3]) : LAN8651_PLCA_NODE_COUNT;

        t1s_set_plca(net_stack_t1s_ops(), 1, (uint8_t)id, (uint8_t)cnt);
        cli_printf(out, ctx, "plca on id=%lu count=%lu\r\n",
                   (unsigned long)id, (unsigned long)cnt);
    }
    /* 以下为芯片专有寄存器回读诊断 仅限 LAN8651 后端调试用 */
    lan8651_read_reg(LAN8651_MMS_PHY_VENDOR, PLCA_CTRL0_REG, &c0);
    lan8651_read_reg(LAN8651_MMS_PHY_VENDOR, PLCA_CTRL1_REG, &c1);
    lan8651_read_reg(LAN8651_MMS_PHY_VENDOR, PLCA_STS_REG, &sts);
    cli_printf(out, ctx, "ctrl0=0x%04lX ctrl1=0x%04lX sts=0x%04lX beacon=%d\r\n",
               (unsigned long)(c0 & 0xFFFF), (unsigned long)(c1 & 0xFFFF),
               (unsigned long)(sts & 0xFFFF), (sts & PLCA_STS_PST) ? 1 : 0);
}

static void cmd_exit (int argc, char **argv, cli_out_fn out, void *ctx)
{
    (void)argc; (void)argv;
    if(out == cli_tcp_out)
    {
        out("bye\r\n", ctx);
        cli_tcp_close();                                                        // 远程会话发 FIN 关闭
    }
    else
    {
        out("serial session stays open\r\n", ctx);
    }
}

//-------------------------------------------------------------------------------------------------------------------
// CAN 协议验证命令 can send <id> <b0..b7> / can rx [timeout_ms]
//-------------------------------------------------------------------------------------------------------------------
static void cmd_can (int argc, char **argv, cli_out_fn out, void *ctx)
{
    canp_frame_t frame;
    uint32_t timeout;
    int i;

    if((argc >= 3) && (0 == strcmp(argv[1], "send")))
    {
        memset(&frame, 0, sizeof(frame));
        frame.id  = strtoul(argv[2], NULL, 0);                                  // 支持 0x 十六进制
        frame.dlc = (uint8_t)(argc - 3);
        if((0 == frame.dlc) || (frame.dlc > 8))
        {
            out("usage: can send <id> <b0..b7>\r\n", ctx);
            return;
        }
        for(i = 0; i < frame.dlc; i ++)
        {
            frame.data[i] = (uint8_t)strtoul(argv[3 + i], NULL, 0);
        }
        if(0 == canp_transmit(&canp_can1_ops, &frame))                        // CAN 后端选型 本板用 CAN1
        {
            cli_printf(out, ctx, "sent id=0x%lX dlc=%u\r\n",
                       (unsigned long)frame.id, (unsigned)frame.dlc);
        }
        else
        {
            out("send failed (init? bus off?)\r\n", ctx);
        }
        return;
    }
    if((argc >= 2) && (0 == strcmp(argv[1], "rx")))
    {
        timeout = (argc > 2) ? (uint32_t)strtoul(argv[2], NULL, 0) : 100U;
        if(0 == canp_receive(&canp_can1_ops, &frame, timeout))
        {
            cli_printf(out, ctx, "id=0x%lX ide=%u dlc=%u data:",
                       (unsigned long)frame.id, (unsigned)frame.ide, (unsigned)frame.dlc);
            for(i = 0; i < frame.dlc; i ++)
            {
                cli_printf(out, ctx, " %02X", frame.data[i]);
            }
            out("\r\n", ctx);
        }
        else
        {
            out("no frame\r\n", ctx);
        }
        return;
    }
    out("usage: can send <id> <b0..b7> | can rx [timeout_ms]\r\n", ctx);
}

//-------------------------------------------------------------------------------------------------------------------
// FRAM 存储验证命令 fram w <addr> <b0..b5> / fram r <addr> <len>
//-------------------------------------------------------------------------------------------------------------------
static void cmd_fram (int argc, char **argv, cli_out_fn out, void *ctx)
{
    uint8_t buf[32];
    uint32_t addr, len;
    int i, n;

    if((argc >= 4) && (0 == strcmp(argv[1], "w")))
    {
        addr = strtoul(argv[2], NULL, 0);
        n = argc - 3;
        if(n > (int)sizeof(buf))
        {
            n = (int)sizeof(buf);
        }
        for(i = 0; i < n; i ++)
        {
            buf[i] = (uint8_t)strtoul(argv[3 + i], NULL, 0);
        }
        if(0 == fram_storage_write(addr, buf, (uint32_t)n))
        {
            cli_printf(out, ctx, "wrote %d byte(s) @0x%lX\r\n", n, (unsigned long)addr);
        }
        else
        {
            out("write failed (range/init?)\r\n", ctx);
        }
        return;
    }
    if((argc >= 4) && (0 == strcmp(argv[1], "r")))
    {
        addr = strtoul(argv[2], NULL, 0);
        len  = strtoul(argv[3], NULL, 0);
        if((0 == len) || (len > sizeof(buf)))
        {
            out("len must be 1-32\r\n", ctx);
            return;
        }
        if(0 == fram_storage_read(addr, buf, len))
        {
            cli_printf(out, ctx, "@0x%lX:", (unsigned long)addr);
            for(i = 0; i < (int)len; i ++)
            {
                cli_printf(out, ctx, " %02X", buf[i]);
            }
            out("\r\n", ctx);
        }
        else
        {
            out("read failed (range/init?)\r\n", ctx);
        }
        return;
    }
    out("usage: fram w <addr> <b0..b5> | fram r <addr> <len>\r\n", ctx);
}

//-------------------------------------------------------------------------------------------------------------------
// 命令注册表
//-------------------------------------------------------------------------------------------------------------------
typedef struct
{
    const char *name;
    void (*fn)(int argc, char **argv, cli_out_fn out, void *ctx);
} cli_cmd_t;

static const cli_cmd_t cli_cmds[] =
{
    {"help",   cmd_help},
    {"ps",     cmd_ps},
    {"free",   cmd_free},
    {"uptime", cmd_uptime},
    {"net",    cmd_net},
    {"led",    cmd_led},
    {"echo",   cmd_echo},
    {"ver",    cmd_ver},
    {"reboot", cmd_reboot},
    {"exit",   cmd_exit},
    {"quit",   cmd_exit},
    {"plca",   cmd_plca},
    {"can",    cmd_can},
    {"fram",   cmd_fram},
};

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     解析并执行一行命令
//-------------------------------------------------------------------------------------------------------------------
void cli_execute (const char *line, cli_out_fn out, void *ctx)
{
    static char work[CLI_LINE_MAX];
    char *argv[CLI_MAX_ARGS];
    int argc = 0;
    char *p;
    uint32_t i;

    strncpy(work, line, CLI_LINE_MAX - 1);
    work[CLI_LINE_MAX - 1] = 0;

    p = strtok(work, " \t");
    while((NULL != p) && (argc < CLI_MAX_ARGS))
    {
        argv[argc ++] = p;
        p = strtok(NULL, " \t");
    }
    if(0 == argc)
    {
        return;
    }

    for(i = 0; i < (sizeof(cli_cmds) / sizeof(cli_cmds[0])); i ++)
    {
        if(0 == strcmp(argv[0], cli_cmds[i].name))
        {
            cli_cmds[i].fn(argc, argv, out, ctx);
            return;
        }
    }
    cli_printf(out, ctx, "unknown command: %s (try help)\r\n", argv[0]);
}

//-------------------------------------------------------------------------------------------------------------------
// 串口前端
//-------------------------------------------------------------------------------------------------------------------
static void uart_out (const char *text, void *ctx)
{
    (void)ctx;
    printf("%s", text);
}

void cli_uart_poll (void)
{
    static char line[CLI_LINE_MAX];
    static uint16_t line_len = 0;
    uint8_t tmp[32];
    uint32_t n, i;
    uint8_t c;

    n = debug_uart_read_buffer(tmp, sizeof(tmp));
    for(i = 0; i < n; i ++)
    {
        c = tmp[i];
        if(('\r' == c) || ('\n' == c))
        {
            printf("\r\n");
            line[line_len] = 0;
            cli_execute(line, uart_out, NULL);
            line_len = 0;
            printf("cli> ");
        }
        else if((0x08 == c) || (0x7F == c))
        {
            if(line_len > 0)
            {
                line_len --;
                printf("\b \b");
            }
        }
        else if((c >= 0x20) && (line_len < (CLI_LINE_MAX - 1)))
        {
            line[line_len ++] = (char)c;
            printf("%c", c);
        }
    }
}
