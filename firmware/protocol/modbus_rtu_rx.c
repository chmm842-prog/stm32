#include "modbus_rtu_rx.h"

#include <string.h>

static uint8_t mb_rtu_rx_next_index(uint8_t index)
{
    index++;
    if (index >= MB_RTU_RX_SLOT_COUNT) index = 0U;
    return index;
}

void mb_rtu_rx_init(mb_rtu_rx_t *receiver)
{
    if (receiver == NULL) return;

    (void)memset(receiver, 0, sizeof(*receiver));
}

mb_rtu_rx_status_t mb_rtu_rx_append(
    mb_rtu_rx_t *receiver,
    const uint8_t *data,
    size_t length)
{
    uint8_t write_index;
    size_t current_length;

    if (receiver == NULL) return MB_RTU_RX_BAD_ARGUMENT;
    if (length == 0U) return MB_RTU_RX_OK;
    if (data == NULL) return MB_RTU_RX_BAD_ARGUMENT;
    if (receiver->interchar_timeout) return MB_RTU_RX_INTERCHAR_TIMEOUT;
    if (receiver->drop_until_gap) return MB_RTU_RX_BUSY;
    if (receiver->full) {
        receiver->drop_until_gap = true;
        return MB_RTU_RX_BUSY;
    }
    if (receiver->overflowed) return MB_RTU_RX_OVERFLOW;

    write_index = receiver->write_index;
    current_length = receiver->length[write_index];
    if (current_length > MB_RTU_RX_CAPACITY) {
        receiver->length[write_index] = 0U;
        receiver->overflowed = true;
        return MB_RTU_RX_OVERFLOW;
    }

    if (length > (MB_RTU_RX_CAPACITY - current_length)) {
        receiver->length[write_index] = 0U;
        receiver->overflowed = true;
        return MB_RTU_RX_OVERFLOW;
    }

    (void)memcpy(&receiver->data[write_index][current_length], data, length);
    receiver->length[write_index] = current_length + length;
    return MB_RTU_RX_OK;
}

mb_rtu_rx_status_t mb_rtu_rx_note_interchar_gap(mb_rtu_rx_t *receiver, uint32_t silence_us)
{
    if (receiver == NULL) return MB_RTU_RX_BAD_ARGUMENT;
    if ((silence_us > MB_RTU_RX_W1_T1_5_US) && (silence_us < MB_RTU_RX_W1_T3_5_US)) {
        /* When full, write_index aliases the oldest completed frame. */
        if (!receiver->full) receiver->length[receiver->write_index] = 0U;
        receiver->interchar_timeout = true;
    }
    return receiver->interchar_timeout ? MB_RTU_RX_INTERCHAR_TIMEOUT : MB_RTU_RX_OK;
}

mb_rtu_rx_status_t mb_rtu_rx_on_gap_timeout(mb_rtu_rx_t *receiver)
{
    uint8_t next_write_index;

    if (receiver == NULL) return MB_RTU_RX_BAD_ARGUMENT;

    if (receiver->interchar_timeout) {
        receiver->interchar_timeout = false;
        receiver->drop_until_gap = false;
        receiver->overflowed = false;
        return MB_RTU_RX_INTERCHAR_TIMEOUT;
    }
    if (receiver->drop_until_gap) {
        receiver->drop_until_gap = false;
        return MB_RTU_RX_BUSY;
    }
    if (receiver->full) return MB_RTU_RX_BUSY;

    if (receiver->overflowed) {
        receiver->overflowed = false;
        receiver->length[receiver->write_index] = 0U;
        return MB_RTU_RX_OVERFLOW;
    }

    if (receiver->length[receiver->write_index] == 0U) return MB_RTU_RX_NO_FRAME;

    next_write_index = mb_rtu_rx_next_index(receiver->write_index);
    receiver->write_index = next_write_index;
    if (next_write_index == receiver->read_index) receiver->full = true;

    return MB_RTU_RX_FRAME_READY;
}

mb_rtu_rx_status_t mb_rtu_rx_take(
    mb_rtu_rx_t *receiver,
    uint8_t *frame,
    size_t frame_capacity,
    size_t *frame_length)
{
    uint8_t read_index;
    size_t length;

    if ((receiver == NULL) || (frame_length == NULL)) return MB_RTU_RX_BAD_ARGUMENT;
    if (!receiver->full && (receiver->read_index == receiver->write_index)) {
        return MB_RTU_RX_NO_FRAME;
    }

    read_index = receiver->read_index;
    length = receiver->length[read_index];
    if ((frame == NULL) || (frame_capacity < length)) return MB_RTU_RX_NO_CAPACITY;

    (void)memcpy(frame, receiver->data[read_index], length);
    *frame_length = length;
    receiver->length[read_index] = 0U;
    receiver->read_index = mb_rtu_rx_next_index(read_index);
    if (receiver->full) receiver->full = false;
    return MB_RTU_RX_OK;
}
