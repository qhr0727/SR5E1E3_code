/*
 * t1s_protocol.h
 *
 * 10BASE-T1S 以太网协议层 (纯协议接口 不含任何器件实现与后端选型)
 * 定义帧收发/链路/统计的统一语义与后端操作表 t1s_ops_t
 * 具体 MAC-PHY 的适配由器件模块提供 (如 device_code/lan8651/lan8651_t1s)
 * 后端选型在调用处: 调用 API 时传入所选器件的 ops 表
 * 帧缓冲不含 FCS (发送由 MAC 自动补 接收由 MAC 去除)
 */

#ifndef PROTOCOL_CODE_T1S_PROTOCOL_H_
#define PROTOCOL_CODE_T1S_PROTOCOL_H_

#include <stdint.h>

#define T1S_MAX_FRAME_SIZE      1536                                        // 最大以太网帧长 (不含 FCS)

/*------------------------------------------------------------------*/
/* 初始化配置 由板级代码填写                                          */
/*------------------------------------------------------------------*/
typedef struct
{
    uint8_t mac[6];                                                         // 本机 MAC 地址
    uint8_t plca_enable;                                                    // 0=CSMA/CD 1=PLCA 须与网段协调器一致
    uint8_t plca_node_id;                                                   // 本节点 ID 协调器为 0 全网唯一
    uint8_t plca_node_count;                                                // 网段节点总数
} t1s_config_t;

/*------------------------------------------------------------------*/
/* 链路状态与统计                                                    */
/*------------------------------------------------------------------*/
typedef struct
{
    uint8_t link_up;                                                        // PHY 链路 1 up
    uint8_t plca_synced;                                                    // PLCA 收到 beacon 1 是 (CSMA 网段恒 0 属正常)
} t1s_link_state_t;

typedef struct
{
    uint32_t tx_frames;                                                     // 发送成功帧数
    uint32_t rx_frames;                                                     // 接收成功帧数
    uint32_t rx_errors;                                                     // 接收错误计数
} t1s_stats_t;

/*------------------------------------------------------------------*/
/* 后端操作表 由器件模块实现 协议层只定义语义                         */
/*------------------------------------------------------------------*/
typedef struct
{
    int (*init)       (const t1s_config_t *cfg);                            // 复位 + 配置 + 启动收发 0 成功
    int (*transmit)   (const uint8_t *frame, uint16_t len);                 // 发送一帧 0 成功
    int (*receive)    (uint8_t *frame, uint16_t *len);                      // 接收一帧 0 成功 -1 无帧
    int (*wait_event) (uint32_t timeout_ms);                                // 等待中断事件 0 等到 -1 超时
    int (*link_state) (t1s_link_state_t *st);                               // 读链路状态 0 成功
    int (*get_stats)  (t1s_stats_t *st);                                    // 读统计计数 0 成功
    int (*set_plca)   (uint8_t enable, uint8_t node_id, uint8_t node_count);// 运行时切换 PLCA/CSMA 0 成功
} t1s_ops_t;

/*------------------------------------------------------------------*/
/* 协议 API ops 为调用处选定的后端 返回值统一 0 成功 -1 失败          */
/*------------------------------------------------------------------*/
int t1s_init       (const t1s_ops_t *ops, const t1s_config_t *cfg);
int t1s_transmit   (const t1s_ops_t *ops, const uint8_t *frame, uint16_t len);
int t1s_receive    (const t1s_ops_t *ops, uint8_t *frame, uint16_t *len);
int t1s_wait_event (const t1s_ops_t *ops, uint32_t timeout_ms);
int t1s_link_state (const t1s_ops_t *ops, t1s_link_state_t *st);
int t1s_get_stats  (const t1s_ops_t *ops, t1s_stats_t *st);
int t1s_set_plca   (const t1s_ops_t *ops, uint8_t enable, uint8_t node_id, uint8_t node_count);

#endif /* PROTOCOL_CODE_T1S_PROTOCOL_H_ */
