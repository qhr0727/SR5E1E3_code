/*
 * lan8651_t1s.c
 *
 * LAN8651 对 T1S 协议接口的适配 把芯片驱动包装成 t1s_ops_t
 * 换其他 MAC-PHY 时 在新器件模块内实现同样的 ops 表
 * 由调用处 (如 net_stack) 选择 协议层与上层协议栈无需改动
 */

#include "lan8651_t1s.h"

#include "zf_device_lan8651.h"
#include "oa_tc6_port.h"

/* 接口帧长与协议层能力一致性检查 */
typedef char lan8651_frame_size_check[(T1S_MAX_FRAME_SIZE == OA_TC6_MAX_FRAME_SIZE) ? 1 : -1];

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     初始化 板级配置经器件驱动传入 libtc6 官方序列
//-------------------------------------------------------------------------------------------------------------------
static int lan8651_t1s_init (const t1s_config_t *cfg)
{
    return lan8651_init(cfg->mac, cfg->plca_enable, cfg->plca_node_id, cfg->plca_node_count);
}

static int lan8651_t1s_link_state (t1s_link_state_t *st)
{
    st->link_up     = (uint8_t)lan8651_link_up();
    st->plca_synced = (uint8_t)lan8651_plca_synced();
    return 0;
}

static int lan8651_t1s_get_stats (t1s_stats_t *st)
{
    oa_tc6_get_stats(&st->tx_frames, &st->rx_frames, &st->rx_errors);
    return 0;
}

const t1s_ops_t lan8651_t1s_ops =
{
    .init       = lan8651_t1s_init,
    .transmit   = lan8651_transmit,
    .receive    = lan8651_receive,
    .wait_event = lan8651_wait_event,
    .link_state = lan8651_t1s_link_state,
    .get_stats  = lan8651_t1s_get_stats,
    .set_plca   = lan8651_set_plca,
};
