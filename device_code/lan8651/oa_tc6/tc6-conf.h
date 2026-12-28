/*
 * tc6-conf.h
 *
 * libtc6 (Microchip oa-tc6-lib) 工程配置 基于官方 cfg-example 裁剪
 * 官方源码位于 libtc6/ 子目录 版权头保留不改动
 */

#ifndef TC6_CONFIG_H_
#define TC6_CONFIG_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdio.h>

/* 平台断言: 打印后停机 不关中断 (避免与 FreeRTOS configASSERT 语义冲突) */
#ifndef TC6_ASSERT
#define TC6_ASSERT(condition) \
    do { if (!(condition)) { printf("[TC6] assert %s:%d\r\n", __FILE__, __LINE__); for (;;) {} } } while (0)
#endif

/* 单 MAC-PHY 实例 (libtc6 回调为全局符号 多实例需另行改造) */
#ifndef TC6_MAX_INSTANCES
#define TC6_MAX_INSTANCES       (1u)
#endif

/* TC6 协议固定开销 不可修改 */
#ifndef TC6_HEADER_SIZE
#define TC6_HEADER_SIZE         (4u)
#endif

/* 数据块 payload 64 字节 (与 LAN8651 OA_CONFIG0 BPS_64 对应) */
#ifndef TC6_CHUNK_SIZE
#define TC6_CHUNK_SIZE          (64u)
#endif

#ifndef TC6_CHUNK_BUF_SIZE
#define TC6_CHUNK_BUF_SIZE      (TC6_CHUNK_SIZE + TC6_HEADER_SIZE)
#endif

/* 控制事务队列深度 2^n (初始化序列批量入队需要足够深度) */
#ifndef REG_OP_ARRAY_SIZE
#define REG_OP_ARRAY_SIZE       (16u)
#endif

/* 每次片选最多传输 8 个 68 字节块，合计 544 字节。 */
#ifndef TC6_CHUNKS_XACT
#define TC6_CHUNKS_XACT         (8u)
#endif

/* 超过该帧长禁止块拼接 */
#ifndef TC6_CONCAT_THRESHOLD
#define TC6_CONCAT_THRESHOLD    (1024u)
#endif

/* 整事务 MOSI/MISO 缓冲队列深度 2^n */
#ifndef SPI_FULL_BUFFERS
#define SPI_FULL_BUFFERS        (2u)
#endif

/* 待发送以太网帧引用队列深度 2^n */
#ifndef TC6_TX_ETH_QSIZE
#define TC6_TX_ETH_QSIZE          (4u)
#endif

/* 不使用分段发送 API 置 1 即可 */
#ifndef TC6_TX_ETH_MAX_SEGMENTS
#define TC6_TX_ETH_MAX_SEGMENTS (1u)
#endif

/* 同时进行的控制寄存器操作数 不可修改 */
#ifndef TC6_MAX_CNTRL_VARS
#define TC6_MAX_CNTRL_VARS      (1u)
#endif

/* 控制事务保护 (原码+反码) 官方推荐开启 */
#ifndef CONTROL_PROTECTION
#define CONTROL_PROTECTION      (true)
#endif

/* 选择 DMA 时，由 SR5E1 SPI port 提供对齐的中转缓冲区。 */

#ifdef __cplusplus
}
#endif

#endif /* TC6_CONFIG_H_ */
