/*
 * lan8651_t1s.h
 *
 * LAN8651 对 T1S 协议接口的适配 (器件模块内部实现)
 * 调用处通过 &lan8651_t1s_ops 选择本后端 协议层不感知器件
 */

#ifndef DEVICE_CODE_LAN8651_LAN8651_T1S_H_
#define DEVICE_CODE_LAN8651_LAN8651_T1S_H_

#include "t1s_protocol.h"

extern const t1s_ops_t lan8651_t1s_ops;                                     // LAN8651 后端操作表

#endif /* DEVICE_CODE_LAN8651_LAN8651_T1S_H_ */
