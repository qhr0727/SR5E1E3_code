/*
 * oa_tc6_port.h
 *
 * libtc6 (Microchip oa-tc6-lib) 协议层胶水 纯协议侧 不含器件代码
 * SPI 总线操作由器件驱动经 oa_tc6_spi_ops_t 注入 (MCU 无关)
 * 并发模型: 单互斥锁保护 TC6_Service 泵与入队 锁不跨长阻塞持有
 * 注意: TC6_CB_OnExtendedStatus 由 libtc6 的 tc6-regs.c 实现 此处不定义
 */

#ifndef PROTOCOL_CODE_OA_TC6_OA_TC6_PORT_H_
#define PROTOCOL_CODE_OA_TC6_OA_TC6_PORT_H_

#include <stdbool.h>
#include <stdint.h>

#include "tc6.h"
#include "tc6-regs.h"

#define OA_TC6_MAX_FRAME_SIZE     1536                                      // 与 T1S 协议接口帧长一致

/*------------------------------------------------------------------*/
/* 器件驱动注入的总线操作                                             */
/*------------------------------------------------------------------*/
typedef struct
{
    int  (*spi_xfer) (uint8_t *tx, uint8_t *rx, uint16_t len);              // 阻塞全双工 含片选管理 0 成功
    void (*delay_ms) (uint32_t ms);                                         // 任务上下文延时
    bool (*irq_level) (void);                                               // IRQ 引脚原始电平，低电平为有效中断
} oa_tc6_spi_ops_t;

/*------------------------------------------------------------------*/
/* 端口 API                                                          */
/*------------------------------------------------------------------*/
int    oa_tc6_port_init  (const oa_tc6_spi_ops_t *ops);                     // 创建实例与同步原语 幂等
TC6_t *oa_tc6_instance   (void);                                            // libtc6 实例 供器件驱动调 TC6Regs_*

int    oa_tc6_regs_init  (const uint8_t mac[6], uint8_t plca_enable,
                          uint8_t node_id, uint8_t node_count);             // 持锁执行官方初始化序列 0 成功

int    oa_tc6_transmit   (const uint8_t *frame, uint16_t len);              // 同步发送一帧 0 成功
int    oa_tc6_receive    (uint8_t *frame, uint16_t *len);                   // 取一帧 0 成功 -1 无帧
int    oa_tc6_wait_event (uint32_t timeout_ms);                             // 等 IRQ 后泵服务 0 等到
void   oa_tc6_service    (void);                                            // 显式泵服务 (含 TC6Regs_CheckTimers)

int    oa_tc6_read_reg   (uint32_t addr, uint32_t *value);                  // 同步寄存器读 地址 (MMS<<16)|addr
int    oa_tc6_write_reg  (uint32_t addr, uint32_t value);                   // 同步寄存器写

void   oa_tc6_get_stats  (uint32_t *tx_frames, uint32_t *rx_frames, uint32_t *rx_errors);
void   oa_tc6_irq_notify (void);                                            // EXTI 中断回调内调用 释放 IRQ 信号量

#endif /* PROTOCOL_CODE_OA_TC6_OA_TC6_PORT_H_ */
