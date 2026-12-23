/*
 * can_config.c
 *
 * SR5E1 CAN1 驱动模块 实现 CAN 协议层的 canp_ops_t 后端 (canp_can1_ops)
 * 接收中断回调经 FreeRTOS 静态队列缓存 canp_receive 带超时取帧
 * 同时保留旧接口 can_module_init / can_send_frame 兼容层
 * 由板级代码 hal_can() 选择此后端
 */

#include <string.h>
#include "can_config.h"
#include "bsp_board_pinmux.h"

#include "FreeRTOS.h"
#include "queue.h"

/*------------------------------------------------------------------*/
/* CAN1 后端状态                                                     */
/*------------------------------------------------------------------*/
static uint8_t  canp_fd_on  = CANP_FD_ENABLE;                               // 当前 FD 模式
static uint8_t  canp_brs_on = CANP_FD_ENABLE;                               // 当前变速率
static uint32_t canp_bitrate = CANP_DEFAULT_BITRATE;

static QueueHandle_t canp_rx_queue;                                         // 接收帧队列
static StaticQueue_t canp_rx_queue_cb;
static uint8_t canp_rx_pool[CANP_RX_QUEUE_DEPTH * sizeof(canp_frame_t)];

bool        can_rx_flag = 0;                                                // 兼容保留 不再由中断更新
uint16_t    can_remote_id = 0;                                              // 兼容保留 新代码勿用
uint8_t     can_receive_buffer[8];                                          // 兼容保留 取帧请用 canp_receive

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     CAN 接收中断回调 帧入队列 队列满则丢弃最新帧
//-------------------------------------------------------------------------------------------------------------------
static void canp_receive_cb (can_driver_t *cdp, can_frame_t frame, can_evt_t event)
{
    BaseType_t woken = pdFALSE;
    canp_frame_t f;
    uint8_t len;

    (void)cdp;
    if((CAN_CB_RX == event) && (NULL != canp_rx_queue))
    {
        memset(&f, 0, sizeof(f));
        f.id  = frame.ID;
        f.ide = (CAN_ID_XTD == frame.TYPE) ? 1 : 0;
        f.fd  = (CAN_OPERATION_CANFD == frame.OPERATION) ? 1 : 0;
        len   = (frame.DLC > CANP_MAX_DATA_LEN) ? CANP_MAX_DATA_LEN : frame.DLC;
        f.dlc = len;
        memcpy(f.data, frame.data8, len);
        xQueueSendFromISR(canp_rx_queue, &f, &woken);
        portYIELD_FROM_ISR(woken);
    }
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     应用当前 FD/波特率配置并启动控制器
// 备注信息     配置类接口需 can_start 后生效 运行时重配会短暂中断收发
//-------------------------------------------------------------------------------------------------------------------
static void canp_apply_config (void)
{
    can_set_fd_mode     (&DRV_CAN1, canp_fd_on ? true : false);
    can_set_fd_brs_mode (&DRV_CAN1, canp_brs_on ? true : false);
    can_set_datasize    (&DRV_CAN1, canp_fd_on ? CAN_DATASIZE_64BYTE : CAN_DATASIZE_8BYTE);
    can_set_baudrate    (&DRV_CAN1, (can_baudrate_t)canp_bitrate);
    can_start           (&DRV_CAN1);
}

static int canp_can1_init (uint32_t bitrate)
{
    if(!bsp_board_can_instance_enabled(0U))
    {
        (void)bitrate;
        return -1;
    }
    bsp_board_enable_can1_pins();
    if(0 != bitrate)
    {
        canp_bitrate = bitrate;
    }
    if(NULL == canp_rx_queue)
    {
        canp_rx_queue = xQueueCreateStatic(CANP_RX_QUEUE_DEPTH, sizeof(canp_frame_t),
                                           canp_rx_pool, &canp_rx_queue_cb);
        if(NULL == canp_rx_queue)
        {
            return -1;
        }
    }

    can_init            (&DRV_CAN1);                                        // 初始化实例配置
    can_set_irq_line    (&DRV_CAN1, CAN_IRQ_LINE0);
    can_set_irq_mask    (&DRV_CAN1, CAN_IRQ_ALL_ENABLED);
    can_set_loopback    (&DRV_CAN1, CAN_NO_LOOPBACK);
    can_set_dmu_mode    (&DRV_CAN1, false);

    /* 默认全通过滤器 标准/扩展各一条 掩码 0 表示不关心任何位 */
    /* 应用层可用 canp_add_filter 追加精确滤波 (非匹配帧默认被全局过滤拒绝) */
    can_set_filter      (&DRV_CAN1, 0, 0, CAN_STD_FILTER_TYPE, CAN_FILTER_CLASSIC, CAN_FEC_RX_BUF);
    can_set_filter      (&DRV_CAN1, 0, 0, CAN_XTD_FILTER_TYPE, CAN_FILTER_CLASSIC, CAN_FEC_RX_BUF);

    can_set_buffers     (&DRV_CAN1, 8, 8, 1, 1, 1);
    can_set_rx_polling_mode (&DRV_CAN1, false);
    can_set_tx_mode     (&DRV_CAN1, CAN_TX_MODE_DEDICATED_BUFF);
    can_set_prio        (&DRV_CAN1, IRQ_PRIORITY_4);                        // >=4 才允许 FromISR API
    can_set_cb          (&DRV_CAN1, canp_receive_cb);

    canp_apply_config();
    return 0;
}

static int canp_can1_transmit (const canp_frame_t *f)
{
    can_frame_t frame;

    if((NULL == f) || (f->dlc > CANP_MAX_DATA_LEN))
    {
        return -1;
    }
    if(!canp_fd_on && (f->fd || (f->dlc > 8)))                              // 经典模式拒绝 FD 帧/超长帧
    {
        return -1;
    }
    memset(&frame, 0, sizeof(frame));
    frame.TYPE      = f->ide ? CAN_ID_XTD : CAN_ID_STD;
    frame.OPERATION = f->fd ? CAN_OPERATION_CANFD : CAN_OPERATION_NORMAL;   // BRS 跟随全局 can_set_fd_brs_mode
    frame.ID        = f->id;
    frame.DLC       = f->dlc;
    memcpy(frame.data8, f->data, f->dlc);
    return can_transmit(&DRV_CAN1, CAN_TX_ANY_BUFFER, &frame) ? 0 : -1;
}

static int canp_can1_receive (canp_frame_t *f, uint32_t timeout_ms)
{
    if((NULL == f) || (NULL == canp_rx_queue))
    {
        return -1;
    }
    return (pdTRUE == xQueueReceive(canp_rx_queue, f, pdMS_TO_TICKS(timeout_ms))) ? 0 : -1;
}

static int canp_can1_add_filter (uint32_t id, uint32_t mask, uint8_t ide)
{
    if(!can_set_filter(&DRV_CAN1, id, mask,
                       ide ? CAN_XTD_FILTER_TYPE : CAN_STD_FILTER_TYPE,
                       CAN_FILTER_CLASSIC, CAN_FEC_RX_BUF))
    {
        return -1;
    }
    can_start(&DRV_CAN1);                                                   // 滤波器重配后重启生效
    return 0;
}

static int canp_can1_set_fd_mode (uint8_t enable, uint8_t brs)
{
    canp_fd_on  = enable ? 1 : 0;
    canp_brs_on = (enable && brs) ? 1 : 0;
    canp_apply_config();
    return 0;
}

const canp_ops_t canp_can1_ops =
{
    .init        = canp_can1_init,
    .transmit    = canp_can1_transmit,
    .receive     = canp_can1_receive,
    .add_filter  = canp_can1_add_filter,
    .set_fd_mode = canp_can1_set_fd_mode,
};

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     CAN 发送标准帧 (兼容旧接口 转调协议层 CAN1 后端)
// 参数说明     id              目标 ID
// 参数说明     data[8]         数据
// 返回参数     void            无返回值
// 使用示例     can_send_frame(0x7F0, buf);
// 备注信息     发送失败不重试 需要结果请直接用 canp_transmit
//-------------------------------------------------------------------------------------------------------------------
void can_send_frame (uint16_t id, uint8_t data[8])
{
    canp_frame_t frame;

    memset(&frame, 0, sizeof(frame));
    frame.id  = id;
    frame.dlc = CAN_MESSAGE_SIZE;
    memcpy(frame.data, data, CAN_MESSAGE_SIZE);
    canp_transmit(&canp_can1_ops, &frame);
}

//-------------------------------------------------------------------------------------------------------------------
// 函数简介     CAN 模块初始化 (兼容旧接口 默认 1Mbit)
// 参数说明     void            无参数
// 返回参数     void            无返回值
// 使用示例     can_module_init();
// 备注信息     默认全通过滤 精确滤波用 canp_add_filter
//-------------------------------------------------------------------------------------------------------------------
void can_module_init (void)
{
    canp_init(&canp_can1_ops, CANP_DEFAULT_BITRATE);
}
