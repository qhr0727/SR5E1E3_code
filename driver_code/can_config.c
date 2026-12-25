/*
 * can_config.c
 *
 * SR5E1 CAN1 protocol adapter. The parent repository CAN Driver owns the
 * controller lifecycle, FreeRTOS task, software queue and callback dispatch.
 * This file only converts the sub-repository protocol frame to that driver.
 */

#include "can_config.h"

#include <string.h>

#include "FreeRTOS.h"
#include "can.h"
#include "task.h"

#define CANP_RX_TASK_PRIORITY       4U
#define CANP_FILTER_CAPACITY        32U

static uint8_t  canp_fd_on = CANP_FD_ENABLE;
static uint8_t  canp_brs_on = CANP_FD_ENABLE;
static uint32_t canp_bitrate = CANP_DEFAULT_BITRATE;
static bool     canp_initialized;
static bool     canp_all_filter_active;

static Can_Filter canp_hw_filters[2];
static Can_Filter canp_sw_filters[CANP_FILTER_CAPACITY];
static size_t canp_sw_filter_count;

CAN_SUBSCRIBER_DEFINE(canp_subscriber, CANP_RX_QUEUE_DEPTH);

bool        can_rx_flag = false;
uint16_t    can_remote_id = 0U;
uint8_t     can_receive_buffer[8];

static int canp_can1_init(uint32_t bitrate)
{
    if (canp_initialized)
    {
        return -1;
    }
    if (bitrate == 0U)
    {
        bitrate = CANP_DEFAULT_BITRATE;
    }
    if (bitrate != CANP_DEFAULT_BITRATE)
    {
        return -1;
    }

    canp_hw_filters[0] = (Can_Filter){
        .can_id = 0U,
        .can_mask = CAN_EFF_FLAG | CAN_RTR_FLAG
    };
    canp_hw_filters[1] = (Can_Filter){
        .can_id = CAN_EFF_FLAG,
        .can_mask = CAN_EFF_FLAG | CAN_RTR_FLAG
    };
    const Can_Config config = {
        .hwFilters = canp_hw_filters,
        .hwFilterCount = 2U,
        .rxTaskPriority = CANP_RX_TASK_PRIORITY
    };
    if (Can_Init(CAN_INSTANCE_0, &config) != CAN_OK)
    {
        return -1;
    }

    canp_sw_filters[0] = (Can_Filter){ .can_id = 0U, .can_mask = 0U };
    canp_sw_filter_count = 1U;
    canp_all_filter_active = true;
    const Can_SubscribeConfig subscription = {
        .canInstance = CAN_INSTANCE_0,
        .filters = canp_sw_filters,
        .filterCount = canp_sw_filter_count
    };
    if (Can_Subscribe(&canp_subscriber, &subscription) != CAN_OK)
    {
        (void)Can_Deinit(CAN_INSTANCE_0);
        return -1;
    }
    canp_bitrate = bitrate;
    canp_initialized = true;
    return 0;
}

static int canp_can1_transmit(const canp_frame_t *frame)
{
    if (!canp_initialized || (frame == NULL) || (frame->dlc > CAN_MAX_DLEN) ||
        (frame->fd != 0U) || (frame->brs != 0U) ||
        ((frame->ide == 0U) && (frame->id > CAN_SFF_MASK)) ||
        ((frame->ide != 0U) && (frame->id > CAN_EFF_MASK)))
    {
        return -1;
    }
    Can_Frame item;
    memset(&item, 0, sizeof(item));
    item.can_id = (frame->ide != 0U ? CAN_EFF_FLAG : 0U) | frame->id;
    item.len = frame->dlc;
    memcpy(item.data, frame->data, frame->dlc);
    return (Can_Write(CAN_INSTANCE_0, &item, 0U) == CAN_OK) ? 0 : -1;
}

static int canp_can1_receive(canp_frame_t *frame, uint32_t timeout_ms)
{
    if (!canp_initialized || (frame == NULL))
    {
        return -1;
    }
    Can_Frame item;
    if (Can_Read(&canp_subscriber, &item, pdMS_TO_TICKS(timeout_ms)) != CAN_OK)
    {
        return -1;
    }
    memset(frame, 0, sizeof(*frame));
    frame->ide = ((item.can_id & CAN_EFF_FLAG) != 0U) ? 1U : 0U;
    frame->id = item.can_id & ((frame->ide != 0U) ? CAN_EFF_MASK : CAN_SFF_MASK);
    frame->dlc = item.len;
    memcpy(frame->data, item.data, item.len);
    return 0;
}

static int canp_can1_add_filter(uint32_t id, uint32_t mask, uint8_t ide)
{
    if (!canp_initialized || (ide > 1U) ||
        ((ide == 0U) && ((id > CAN_SFF_MASK) || (mask > CAN_SFF_MASK))) ||
        ((ide != 0U) && ((id > CAN_EFF_MASK) || (mask > CAN_EFF_MASK))) ||
        (canp_sw_filter_count >= CANP_FILTER_CAPACITY))
    {
        return -1;
    }
    if (canp_all_filter_active)
    {
        canp_sw_filter_count = 0U;
        canp_all_filter_active = false;
    }
    canp_sw_filters[canp_sw_filter_count++] = (Can_Filter){
        .can_id = (ide != 0U ? CAN_EFF_FLAG : 0U) | (id & mask),
        .can_mask = (ide != 0U ? CAN_EFF_FLAG : 0U) | CAN_RTR_FLAG | mask
    };
    return (Can_SetFilters(&canp_subscriber, canp_sw_filters,
                           canp_sw_filter_count) == CAN_OK) ? 0 : -1;
}

static int canp_can1_set_fd_mode(uint8_t enable, uint8_t brs)
{
    if ((enable != 0U) || (brs != 0U))
    {
        return -1;
    }
    canp_fd_on = 0U;
    canp_brs_on = 0U;
    return 0;
}

const canp_ops_t canp_can1_ops = {
    .init = canp_can1_init,
    .transmit = canp_can1_transmit,
    .receive = canp_can1_receive,
    .add_filter = canp_can1_add_filter,
    .set_fd_mode = canp_can1_set_fd_mode
};

void can_send_frame(uint16_t id, uint8_t data[8])
{
    canp_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.id = id;
    frame.dlc = CAN_MESSAGE_SIZE;
    if (data != NULL)
    {
        memcpy(frame.data, data, CAN_MESSAGE_SIZE);
    }
    (void)canp_transmit(&canp_can1_ops, &frame);
}

void can_module_init(void)
{
    (void)canp_init(&canp_can1_ops, CANP_DEFAULT_BITRATE);
}
