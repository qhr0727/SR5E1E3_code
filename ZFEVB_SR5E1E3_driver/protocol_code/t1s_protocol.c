/*
 * t1s_protocol.c
 *
 * 10BASE-T1S 协议层实现 纯接口分发 不含器件代码与后端选型
 * 后端 ops 由调用处传入 (器件模块提供 如 lan8651_t1s_ops)
 */

#include "t1s_protocol.h"

#include <stddef.h>

int t1s_init (const t1s_ops_t *ops, const t1s_config_t *cfg)
{
    if((NULL == ops) || (NULL == ops->init) || (NULL == cfg))
    {
        return -1;
    }
    return ops->init(cfg);
}

int t1s_transmit (const t1s_ops_t *ops, const uint8_t *frame, uint16_t len)
{
    if((NULL == ops) || (NULL == ops->transmit))
    {
        return -1;
    }
    return ops->transmit(frame, len);
}

int t1s_receive (const t1s_ops_t *ops, uint8_t *frame, uint16_t *len)
{
    if((NULL == ops) || (NULL == ops->receive))
    {
        return -1;
    }
    return ops->receive(frame, len);
}

int t1s_wait_event (const t1s_ops_t *ops, uint32_t timeout_ms)
{
    if((NULL == ops) || (NULL == ops->wait_event))
    {
        return -1;
    }
    return ops->wait_event(timeout_ms);
}

int t1s_link_state (const t1s_ops_t *ops, t1s_link_state_t *st)
{
    if((NULL == ops) || (NULL == ops->link_state) || (NULL == st))
    {
        return -1;
    }
    return ops->link_state(st);
}

int t1s_get_stats (const t1s_ops_t *ops, t1s_stats_t *st)
{
    if((NULL == ops) || (NULL == ops->get_stats) || (NULL == st))
    {
        return -1;
    }
    return ops->get_stats(st);
}

int t1s_set_plca (const t1s_ops_t *ops, uint8_t enable, uint8_t node_id, uint8_t node_count)
{
    if((NULL == ops) || (NULL == ops->set_plca))
    {
        return -1;
    }
    return ops->set_plca(enable, node_id, node_count);
}
