/*
 * can_protocol.c
 *
 * CAN 协议层实现 纯接口分发 不含控制器代码与后端选型
 * 后端 ops 由调用处传入 (驱动模块提供 如 can_config 的 canp_can1_ops)
 */

#include "can_protocol.h"

#include <stddef.h>

int canp_init (const canp_ops_t *ops, uint32_t bitrate)
{
    if((NULL == ops) || (NULL == ops->init))
    {
        return -1;
    }
    return ops->init(bitrate);
}

int canp_transmit (const canp_ops_t *ops, const canp_frame_t *f)
{
    if((NULL == ops) || (NULL == ops->transmit))
    {
        return -1;
    }
    return ops->transmit(f);
}

int canp_receive (const canp_ops_t *ops, canp_frame_t *f, uint32_t timeout_ms)
{
    if((NULL == ops) || (NULL == ops->receive))
    {
        return -1;
    }
    return ops->receive(f, timeout_ms);
}

int canp_add_filter (const canp_ops_t *ops, uint32_t id, uint32_t mask, uint8_t ide)
{
    if((NULL == ops) || (NULL == ops->add_filter))
    {
        return -1;
    }
    return ops->add_filter(id, mask, ide);
}

int canp_set_fd_mode (const canp_ops_t *ops, uint8_t enable, uint8_t brs)
{
    if((NULL == ops) || (NULL == ops->set_fd_mode))
    {
        return -1;
    }
    return ops->set_fd_mode(enable, brs);
}
