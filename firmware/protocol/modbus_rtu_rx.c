#include "modbus_rtu_rx.h"

#include <string.h>

void mb_rtu_rx_init(mb_rtu_rx_t *receiver)
{
    if (receiver == NULL) return;

    receiver->length = 0U;
    receiver->frame_ready = false;
    receiver->overflowed = false;
}

mb_rtu_rx_status_t mb_rtu_rx_append(
    mb_rtu_rx_t *receiver,
    const uint8_t *data,
    size_t length)
{
    if (receiver == NULL) return MB_RTU_RX_BAD_ARGUMENT;
    if (length == 0U) return MB_RTU_RX_OK;
    if (data == NULL) return MB_RTU_RX_BAD_ARGUMENT;
    if (receiver->frame_ready) return MB_RTU_RX_BUSY;
    if (receiver->overflowed) return MB_RTU_RX_OVERFLOW;

    if (length > (MB_RTU_RX_CAPACITY - receiver->length)) {
        receiver->length = 0U;
        receiver->overflowed = true;
        return MB_RTU_RX_OVERFLOW;
    }

    (void)memcpy(&receiver->data[receiver->length], data, length);
    receiver->length += length;
    return MB_RTU_RX_OK;
}

mb_rtu_rx_status_t mb_rtu_rx_on_gap_timeout(mb_rtu_rx_t *receiver)
{
    if (receiver == NULL) return MB_RTU_RX_BAD_ARGUMENT;
    if (receiver->frame_ready) return MB_RTU_RX_BUSY;

    if (receiver->overflowed) {
        receiver->overflowed = false;
        receiver->length = 0U;
        return MB_RTU_RX_OVERFLOW;
    }

    if (receiver->length == 0U) return MB_RTU_RX_NO_FRAME;

    receiver->frame_ready = true;
    return MB_RTU_RX_FRAME_READY;
}

mb_rtu_rx_status_t mb_rtu_rx_take(
    mb_rtu_rx_t *receiver,
    uint8_t *frame,
    size_t frame_capacity,
    size_t *frame_length)
{
    size_t length;

    if ((receiver == NULL) || (frame_length == NULL)) return MB_RTU_RX_BAD_ARGUMENT;
    if (!receiver->frame_ready) return MB_RTU_RX_NO_FRAME;

    length = receiver->length;
    if ((frame == NULL) || (frame_capacity < length)) return MB_RTU_RX_NO_CAPACITY;

    (void)memcpy(frame, receiver->data, length);
    *frame_length = length;
    receiver->length = 0U;
    receiver->frame_ready = false;
    return MB_RTU_RX_OK;
}
