/*
 * oa_tc6_port.c
 *
 * libtc6 协议层胶水实现
 * SPI 回调采用同步模式: 传输完成立即 TC6_SpiBufferDone (官方文档允许)
 * 服务泵在互斥锁内执行 回调均在泵调用栈内触发 同步封装无死锁
 */

#include "oa_tc6_port.h"

#include <string.h>
#include <stdio.h>

#include "hal_board.h"

#include "FreeRTOS.h"
#include "semphr.h"
#include "queue.h"

/*------------------------------------------------------------------*/
/* 端口状态                                                          */
/*------------------------------------------------------------------*/
static const oa_tc6_spi_ops_t *port_ops;
static TC6_t *port_inst;
static uint8_t port_ready;

static SemaphoreHandle_t port_mutex;                                        // 保护服务泵与入队
static SemaphoreHandle_t port_irq_sem;                                      // IRQ 回调释放

static volatile uint8_t port_need_service;                                  // OnNeedService 置位

/* RX 重组与帧队列 */
static uint8_t  port_asm_buf[OA_TC6_MAX_FRAME_SIZE];
static uint16_t port_asm_len;
static uint8_t  port_asm_overflow;

typedef struct
{
    uint16_t len;
    uint8_t  data[OA_TC6_MAX_FRAME_SIZE];
} port_rx_item_t;

#define PORT_RX_QUEUE_DEPTH   4
static port_rx_item_t port_rx_pool[PORT_RX_QUEUE_DEPTH];
static StaticQueue_t  port_rx_queue_cb;
static QueueHandle_t  port_rx_queue;

/* TX 同步发送 */
static uint8_t port_tx_buf[OA_TC6_MAX_FRAME_SIZE];
static volatile uint8_t port_tx_busy;                                       // libtc6 仍持有缓冲引用
static volatile uint8_t port_tx_done;

/* 同步寄存器操作 (互斥锁串行化 单静态上下文) */
static volatile uint8_t port_reg_done;
static uint8_t  port_reg_ok;
static uint32_t port_reg_value;

/* 统计 */
static uint32_t port_tx_frames;
static uint32_t port_rx_frames;
static uint32_t port_rx_errors;
static uint32_t port_spi_errors;                                            // libtc6 释放发送缓冲早于 SPI 完成

/*------------------------------------------------------------------*/
/* 服务泵 须持锁调用 循环直至无待处理工作                             */
/*------------------------------------------------------------------*/
static void port_pump (void)
{
    uint32_t guard = 256;
    /* 中断只负责唤醒。超时轮询也必须采样 IRQ，低电平时 libtc6 才会主动读取首块。 */
    bool irq_level = port_ops->irq_level();

    do
    {
        port_need_service = 0;
        if(TC6_Service(port_inst, irq_level))
        {
            /* 本次中断已服务，继续处理队列和剩余接收块，避免 IRQ 常低时重复发送空块。 */
            irq_level = true;
        }
        TC6Regs_CheckTimers();                                              // 驱动初始化重试/PLCA 变更/扩展状态解锁
    } while(port_need_service && (--guard));
}

/*------------------------------------------------------------------*/
/* libtc6 强制回调                                                   */
/*------------------------------------------------------------------*/
bool TC6_CB_OnSpiTransaction (uint8_t tc6instance, uint8_t *pTx, uint8_t *pRx, uint16_t len, void *pGlobalTag)
{
    int ok;

    (void)pGlobalTag;
    if((NULL == port_ops) || (NULL == port_ops->spi_xfer))
    {
        return false;
    }
    ok = port_ops->spi_xfer(pTx, pRx, len);                                 // 阻塞传输 含片选
    if(0 != ok)
    {
        /* libtc6 在失败时仍处理 RX 缓冲，清除残留数据，避免重复解析旧帧或寄存器值。 */
        memset(pRx, 0, len);
        port_spi_errors ++;
    }
    /* 已接受的同步事务必须完成一次。返回 false 会使 libtc6 回退已经完成的队列。 */
    TC6_SpiBufferDone(tc6instance, (0 == ok));
    return true;
}

void TC6_CB_OnNeedService (TC6_t *pInst, void *pGlobalTag)
{
    (void)pInst; (void)pGlobalTag;
    port_need_service = 1;                                                  // 禁止回调内调 TC6_Service
}

void TC6_CB_OnRxEthernetSlice (TC6_t *pInst, const uint8_t *pRx, uint16_t offset, uint16_t len, void *pGlobalTag)
{
    (void)pInst; (void)pGlobalTag;
    if(0 == offset)
    {
        port_asm_len = 0;
        port_asm_overflow = 0;
    }
    if(((uint32_t)offset + len) > OA_TC6_MAX_FRAME_SIZE)
    {
        port_asm_overflow = 1;
        return;
    }
    memcpy(&port_asm_buf[offset], pRx, len);
    port_asm_len = (uint16_t)(offset + len);
}

void TC6_CB_OnRxEthernetPacket (TC6_t *pInst, bool success, uint16_t len, uint64_t *rxTimestamp, void *pGlobalTag)
{
    port_rx_item_t item;

    (void)pInst; (void)rxTimestamp; (void)pGlobalTag;
    if(success && !port_asm_overflow && (len > 0) && (len <= OA_TC6_MAX_FRAME_SIZE) && (NULL != port_rx_queue))
    {
        item.len = len;
        memcpy(item.data, port_asm_buf, len);
        if(pdTRUE == xQueueSend(port_rx_queue, &item, 0))
        {
            port_rx_frames ++;
        }
        else
        {
            port_rx_errors ++;                                              // 队列满丢帧
        }
    }
    else
    {
        port_rx_errors ++;
    }
    port_asm_len = 0;
}

void TC6_CB_OnError (TC6_t *pInst, TC6_Error_t err, void *pGlobalTag)
{
    (void)pInst; (void)pGlobalTag;
    port_rx_errors ++;
    printf("[TC6] err: %s\r\n", TC6_GetErrorStr(err));
}

/* TC6_CB_OnExtendedStatus 由 tc6-regs.c 实现 此处不定义 */

uint32_t TC6Regs_CB_GetTicksMs (void)
{
    return (uint32_t)hal_time_ms();                                         // libtc6 使用 32 位毫秒计数
}

void TC6Regs_CB_OnEvent (TC6_t *pInst, TC6Regs_Event_t event, void *pTag)
{
    (void)pInst; (void)pTag;
    printf("[TC6] event: %s\r\n", TC6Regs_GetEventStr(event));
}

/*------------------------------------------------------------------*/
/* 发送/寄存器完成回调 (泵调用栈内触发)                               */
/*------------------------------------------------------------------*/
static void port_on_tx_done (TC6_t *pInst, const uint8_t *pTx, uint16_t len, void *pTag, void *pGlobalTag)
{
    (void)pInst; (void)pTx; (void)len; (void)pTag; (void)pGlobalTag;
    port_tx_done = 1;
    port_tx_busy = 0;                                                       // 缓冲引用释放
}

static void port_on_reg_done (TC6_t *pInst, bool success, uint32_t addr, uint32_t value, void *pTag, void *pGlobalTag)
{
    (void)pInst; (void)addr; (void)pTag; (void)pGlobalTag;
    port_reg_value = value;
    port_reg_ok = success ? 1 : 0;
    port_reg_done = 1;
}

/*------------------------------------------------------------------*/
/* 端口 API                                                          */
/*------------------------------------------------------------------*/
int oa_tc6_port_init (const oa_tc6_spi_ops_t *ops)
{
    if(port_ready)
    {
        return 0;
    }
    if((NULL == ops) || (NULL == ops->spi_xfer) || (NULL == ops->delay_ms) ||
       (NULL == ops->irq_level))
    {
        return -1;
    }
    port_ops = ops;

    if(NULL == port_mutex)
    {
        port_mutex = xSemaphoreCreateMutex();
    }
    if(NULL == port_irq_sem)
    {
        port_irq_sem = xSemaphoreCreateBinary();
    }
    /* 可重试的内存分配完成后，再占用唯一一个 TC6 实例。 */
    if((NULL == port_mutex) || (NULL == port_irq_sem))
    {
        return -1;
    }
    port_rx_queue = xQueueCreateStatic(PORT_RX_QUEUE_DEPTH, sizeof(port_rx_item_t),
                                       (uint8_t *)port_rx_pool, &port_rx_queue_cb);
    if(NULL == port_rx_queue)
    {
        return -1;
    }
    port_inst = TC6_Init(NULL);
    if(NULL == port_inst)
    {
        return -1;
    }
    port_ready = 1;
    return 0;
}

TC6_t *oa_tc6_instance (void)
{
    return port_inst;
}

int oa_tc6_regs_init (const uint8_t mac[6], uint8_t plca_enable, uint8_t node_id, uint8_t node_count)
{
    bool ok;
    uint32_t errors;

    if(!port_ready)
    {
        return -1;
    }
    xSemaphoreTake(port_mutex, portMAX_DELAY);
    errors = port_spi_errors;
    /* TC6Regs_Init 内部同步泵服务 完成软复位/ID校验/AN1760校准/MAC/PLCA/收发使能 */
    ok = TC6Regs_Init(port_inst, NULL, mac, plca_enable ? true : false,
                      node_id, node_count,
                      0, 0x80,                                              // burstCount=0 burstTimer=0x80
                      false, false, false, false);                          // 非混杂 非直通 关时间戳
    if(ok)
    {
        port_pump();
    }
    if((errors != port_spi_errors) || !TC6Regs_GetInitDone(port_inst))
    {
        TC6Regs_Reinit(port_inst);
        ok = false;
    }
    xSemaphoreGive(port_mutex);
    return ok ? 0 : -1;
}

int oa_tc6_transmit (const uint8_t *frame, uint16_t len)
{
    uint32_t guard = 1000;                                                  // 约 1s 超时
    uint32_t errors;
    uint8_t sent;

    if(!port_ready || (NULL == frame) || (0 == len) || (len > OA_TC6_MAX_FRAME_SIZE))
    {
        return -1;
    }
    xSemaphoreTake(port_mutex, portMAX_DELAY);
    if(port_tx_busy)                                                        // 上一帧仍被 libtc6 引用
    {
        xSemaphoreGive(port_mutex);
        return -1;
    }
    memcpy(port_tx_buf, frame, len);
    errors = port_spi_errors;
    port_tx_busy = 1;
    port_tx_done = 0;
    if(!TC6_SendRawEthernetPacket(port_inst, port_tx_buf, len, 0, port_on_tx_done, NULL))
    {
        port_tx_busy = 0;
        xSemaphoreGive(port_mutex);
        return -1;
    }
    while(!port_tx_done && (--guard))
    {
        port_pump();
        if(!port_tx_done)
        {
            xSemaphoreGive(port_mutex);                                     // 锁不跨阻塞等待
            port_ops->delay_ms(1);
            xSemaphoreTake(port_mutex, portMAX_DELAY);
        }
    }
    sent = port_tx_done && (errors == port_spi_errors);
    if(sent)
    {
        port_tx_frames ++;
    }
    xSemaphoreGive(port_mutex);
    return sent ? 0 : -1;                                                   // 超时保持 busy 防缓冲复用
}

int oa_tc6_receive (uint8_t *frame, uint16_t *len)
{
    port_rx_item_t item;

    if(!port_ready || (NULL == frame) || (NULL == len))
    {
        return -1;
    }
    if(pdTRUE != xQueueReceive(port_rx_queue, &item, 0))
    {
        return -1;
    }
    memcpy(frame, item.data, item.len);
    *len = item.len;
    return 0;
}

void oa_tc6_service (void)
{
    if(!port_ready)
    {
        return;
    }
    xSemaphoreTake(port_mutex, portMAX_DELAY);
    port_pump();
    xSemaphoreGive(port_mutex);
}

int oa_tc6_wait_event (uint32_t timeout_ms)
{
    BaseType_t got;

    if(!port_ready)
    {
        return -1;
    }
    got = xSemaphoreTake(port_irq_sem, pdMS_TO_TICKS(timeout_ms));
    xSemaphoreTake(port_mutex, portMAX_DELAY);
    port_pump();
    xSemaphoreGive(port_mutex);
    return (pdTRUE == got) ? 0 : -1;
}

/*------------------------------------------------------------------*/
/* 同步寄存器访问 回调在泵栈内触发 纯泵循环无需延时                   */
/*------------------------------------------------------------------*/
static int port_reg_sync (uint8_t write, uint32_t addr, uint32_t value, uint32_t *out)
{
    uint32_t guard = 10000;
    uint8_t ok;

    if(!port_ready)
    {
        return -1;
    }
    xSemaphoreTake(port_mutex, portMAX_DELAY);
    port_reg_done = 0;
    ok = write
        ? TC6_WriteRegister(port_inst, addr, value, true, port_on_reg_done, NULL)
        : TC6_ReadRegister(port_inst, addr, true, port_on_reg_done, NULL);
    if(ok)
    {
        while(!port_reg_done && (--guard))
        {
            port_need_service = 0;
            TC6_Service(port_inst, port_ops->irq_level());
            TC6Regs_CheckTimers();
            if(!port_need_service && !port_reg_done)
            {
                break;                                                      // 无进展可能 防死循环
            }
        }
    }
    ok = (ok && port_reg_done && port_reg_ok);
    if(ok && (NULL != out))
    {
        *out = port_reg_value;
    }
    xSemaphoreGive(port_mutex);
    return ok ? 0 : -1;
}

int oa_tc6_read_reg (uint32_t addr, uint32_t *value)
{
    return port_reg_sync(0, addr, 0, value);
}

int oa_tc6_write_reg (uint32_t addr, uint32_t value)
{
    return port_reg_sync(1, addr, value, NULL);
}

void oa_tc6_get_stats (uint32_t *tx_frames, uint32_t *rx_frames, uint32_t *rx_errors)
{
    if(NULL != tx_frames)  *tx_frames = port_tx_frames;
    if(NULL != rx_frames)  *rx_frames = port_rx_frames;
    if(NULL != rx_errors)  *rx_errors = port_rx_errors;
}

void oa_tc6_irq_notify (void)
{
    BaseType_t woken = pdFALSE;

    if(NULL != port_irq_sem)
    {
        xSemaphoreGiveFromISR(port_irq_sem, &woken);
        portYIELD_FROM_ISR(woken);
    }
}
