/*
 * can_protocol.h
 *
 * CAN 通信协议层 (纯协议接口 不含任何控制器实现与后端选型)
 * 定义统一帧结构 canp_frame_t 与后端操作表 canp_ops_t (FD 预留)
 * 具体控制器适配由器件/驱动模块提供 (如 driver_code/can_config 的 CAN1 后端)
 * 后端选型在调用处: 调用 API 时传入所选后端的 ops 表
 * CANP_FD_ENABLE 置 1 开启 CAN FD (最大 64 字节 变速率) 接口不变
 */

#ifndef PROTOCOL_CODE_CAN_PROTOCOL_H_
#define PROTOCOL_CODE_CAN_PROTOCOL_H_

#include <stdint.h>

/*------------------------------------------------------------------*/
/* 协议配置                                                          */
/*------------------------------------------------------------------*/
#define CANP_FD_ENABLE          0                                           // 0=经典 CAN 1=CAN FD (编译期默认)
#define CANP_DEFAULT_BITRATE    1000000UL                                   // 默认波特率 1Mbit
#define CANP_RX_QUEUE_DEPTH     16                                          // 建议接收队列深度 帧 (后端实现参考)

#define CANP_MAX_DATA_LEN       64                                          // 数据段最大长度 (FD)

/*------------------------------------------------------------------*/
/* 统一帧结构 经典 CAN 用前 8 字节 FD 帧用满 64 字节                  */
/*------------------------------------------------------------------*/
typedef struct
{
    uint32_t id;                                                            // 11 位标准或 29 位扩展 ID
    uint8_t  ide;                                                           // 0 标准 ID 1 扩展 ID
    uint8_t  fd;                                                            // 0 经典帧 1 FD 帧 (需 FD 模式)
    uint8_t  brs;                                                           // FD 变速率标志 (发送生效 接收回填 0)
    uint8_t  dlc;                                                           // 数据长度 经典 0-8 FD 0-64
    uint8_t  data[CANP_MAX_DATA_LEN];
} canp_frame_t;

/*------------------------------------------------------------------*/
/* 后端操作表 由驱动模块实现 协议层只定义语义                         */
/*------------------------------------------------------------------*/
typedef struct
{
    int (*init)        (uint32_t bitrate);                                  // 初始化并启动 0 成功
    int (*transmit)    (const canp_frame_t *f);                             // 发送一帧 0 成功
    int (*receive)     (canp_frame_t *f, uint32_t timeout_ms);              // 取一帧 0 成功 -1 超时/未初始化
    int (*add_filter)  (uint32_t id, uint32_t mask, uint8_t ide);           // 追加经典掩码滤波器 0 成功
    int (*set_fd_mode) (uint8_t enable, uint8_t brs);                       // 运行时切换 FD/经典 0 成功
} canp_ops_t;

/*------------------------------------------------------------------*/
/* 协议 API ops 为调用处选定的后端 返回值统一 0 成功 -1 失败          */
/*------------------------------------------------------------------*/
int canp_init        (const canp_ops_t *ops, uint32_t bitrate);             // bitrate 0 用默认波特率
int canp_transmit    (const canp_ops_t *ops, const canp_frame_t *f);
int canp_receive     (const canp_ops_t *ops, canp_frame_t *f, uint32_t timeout_ms);
int canp_add_filter  (const canp_ops_t *ops, uint32_t id, uint32_t mask, uint8_t ide); // mask 为 1 的位须与 id 一致
int canp_set_fd_mode (const canp_ops_t *ops, uint8_t enable, uint8_t brs);

#endif /* PROTOCOL_CODE_CAN_PROTOCOL_H_ */
