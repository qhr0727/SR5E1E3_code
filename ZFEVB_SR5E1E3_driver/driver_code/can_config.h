/*
 * can_config.h
 *
 * SR5E1 CAN1 驱动模块 提供 CAN 协议层后端 canp_can1_ops 与旧接口兼容层
 * 新代码请用 protocol_code/can_protocol.h 协议 API + &canp_can1_ops
 */

#ifndef DRIVER_CODE_CAN_CONFIG_H_
#define DRIVER_CODE_CAN_CONFIG_H_

#include <platform.h>
#include <irq.h>
#include <can.h>

#include "can_protocol.h"

extern const canp_ops_t canp_can1_ops;                          // CAN1 后端操作表 调用处选型用

#define CAN_DEFAULT_FILTER_ID               0x7F0UL             // 历史默认过滤 ID 仅兼容保留
#define CAN_DEFAULT_FILTER_ID_RANGE         15                  // 历史默认过滤范围 现滤波用 canp_add_filter
#define CAN_MESSAGE_SIZE                    8U

#if (128 < CAN_DEFAULT_FILTER_ID_RANGE)
#error "CAN_DEFAULT_FILTER_ID_RANGE must be between 1 and 128."
#endif

extern bool        can_rx_flag;                                 // 兼容保留 不再由中断更新
extern uint16_t    can_remote_id;                               // 兼容保留
extern uint8_t     can_receive_buffer[8];                       // 兼容保留

void can_send_frame (uint16_t id, uint8_t data[8]);
void can_module_init (void);

#endif /* DRIVER_CODE_CAN_CONFIG_H_ */
