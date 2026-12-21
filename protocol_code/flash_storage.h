/*
 * flash_storage.h
 *
 * 片内 Data Flash 存储服务 (纯接口 由平台在 driver_code 实现)
 * 目标区域为 SR5E1 专用 64KB Data Flash (0x08F00000 4x16KB 块) 与代码 Flash 隔离
 * addr 为 Data Flash 内字节偏移 (0..65535) 不是绝对地址
 *
 * 写语义: Flash 只能 1->0 写入 目标页须先擦除 (全 FF)
 *   write 支持任意地址/长度 对调用方 buf 无对齐要求
 *   内部按 16 字节编程页经对齐暂存缓冲拼整页 页内写入范围外的字节须仍为 0xFF 否则失败
 * 擦除粒度为 16KB 块 擦除/写入期间掉电不保证数据完整
 * 全部接口仅限任务上下文 (禁止 ISR) 递归互斥锁串行化 SSD 同步忙等 擦除耗时较长
 * 返回值约定 0 成功 -1 失败 (未初始化亦 -1) 容量未就绪返回 0
 */

#ifndef PROTOCOL_CODE_FLASH_STORAGE_H_
#define PROTOCOL_CODE_FLASH_STORAGE_H_

#include <stdint.h>

int      flash_storage_init        (void);                                    // 初始化并解锁全部数据块
int      flash_storage_read        (uint32_t addr, uint8_t *buf, uint32_t len);
int      flash_storage_write       (uint32_t addr, const uint8_t *buf, uint32_t len); // 目标页须已擦除
int      flash_storage_erase_block (uint32_t block);                          // block 0..3 每块 16KB
uint32_t flash_storage_capacity    (void);                                    // 就绪 65536 否则 0
uint32_t flash_storage_block_size  (void);                                    // 16384
uint32_t flash_storage_program_size(void);                                    // 16

/* 事务锁: 读-改-擦-写等复合操作整段持有 内部单次 API 递归重入
 * 须同任务成对 acquire/release 单次读写/擦除无需调用 (内部已加锁)
 * 原始接口与统一存储后端共用此锁 复合事务期间单次调用被串行化 */
int      flash_storage_acquire     (void);                                    // 0 成功 -1 未就绪
void     flash_storage_release     (void);

#endif /* PROTOCOL_CODE_FLASH_STORAGE_H_ */
