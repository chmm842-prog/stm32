#ifndef MODBUS_RTU_RX_H
#define MODBUS_RTU_RX_H

#include "modbus_rtu.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MB_RTU_RX_CAPACITY   MB_RTU_MAX_ADU_SIZE
#define MB_RTU_RX_SLOT_COUNT 3U
/* Fixed timing for the W1 115200 bit/s profile, not the low-baud rule. */
#define MB_RTU_RX_W1_T1_5_US 750U
#define MB_RTU_RX_W1_T3_5_US 1750U

typedef enum {
    MB_RTU_RX_OK = 0,
    MB_RTU_RX_FRAME_READY,
    MB_RTU_RX_NO_FRAME,
    MB_RTU_RX_OVERFLOW,
    MB_RTU_RX_BUSY,
    MB_RTU_RX_BAD_ARGUMENT,
    MB_RTU_RX_NO_CAPACITY,
    MB_RTU_RX_INTERCHAR_TIMEOUT
} mb_rtu_rx_status_t;

typedef struct {
    uint8_t data[MB_RTU_RX_SLOT_COUNT][MB_RTU_RX_CAPACITY];
    size_t length[MB_RTU_RX_SLOT_COUNT];
    volatile uint8_t read_index;
    volatile uint8_t write_index;
    volatile bool full;
    bool overflowed;
    bool drop_until_gap;
    bool interchar_timeout;
} mb_rtu_rx_t;

/*
 * Initialize before enabling USART2/DMA/TIM3 interrupts.
 * Task context only; no hardware or RTOS dependency.
 */
void mb_rtu_rx_init(mb_rtu_rx_t *receiver);

/*
 * Append newly received bytes copied from the USART2 circular-DMA buffer.
 * Call from the USART2 IDLE interrupt at the configured priority 6.
 * A frame is not complete until mb_rtu_rx_on_gap_timeout() reports t3.5.
 * Length is in bytes. A null data pointer is valid only for zero length.
 * A three-slot SPSC queue permits up to three completed frames to wait for
 * Task_Comm. If full, the entire next frame is discarded through its t3.5
 * gap, even if a queue slot becomes free during that frame. An oversized
 * candidate is likewise discarded until t3.5. ISR-callable; producer calls
 * must be serialized with the TIM3 timeout ISR.
 */
mb_rtu_rx_status_t mb_rtu_rx_append(
    mb_rtu_rx_t *receiver,
    const uint8_t *data,
    size_t length);

/*
 * Call when a new character starts, before appending it, with the measured
 * silence since the preceding character ended. A silence >t1.5 and <t3.5
 * invalidates the entire candidate until the next t3.5, even if DMA has not
 * yet delivered the preceding bytes. Idle reaching t1.5 without another
 * character is not a violation. At >=t3.5 the driver must first finish the
 * preceding candidate with on_gap_timeout(); this function does not do so.
 * All RX producer calls must be serialized.
 */
mb_rtu_rx_status_t mb_rtu_rx_note_interchar_gap(mb_rtu_rx_t *receiver, uint32_t silence_us);

/*
 * Mark the end of a frame after the TIM3 one-shot t3.5 interval expires.
 * Call from the TIM3 interrupt at priority 6. The caller must issue the
 * required data-memory barrier before notifying Task_Comm from ISR.
 * Returns FRAME_READY, NO_FRAME, OVERFLOW, BUSY, INTERCHAR_TIMEOUT or BAD_ARGUMENT.
 * ISR-callable; serialized with mb_rtu_rx_append().
 */
mb_rtu_rx_status_t mb_rtu_rx_on_gap_timeout(mb_rtu_rx_t *receiver);

/*
 * Copy the oldest completed frame to a Task_Comm-owned buffer and release its
 * queue slot. Call only after Task_Comm has received the ISR notification and
 * performed the target-specific data-memory barrier. Capacity and returned
 * length are in bytes. On insufficient capacity, the frame remains queued.
 * Task context only; exactly one consumer.
 */
mb_rtu_rx_status_t mb_rtu_rx_take(
    mb_rtu_rx_t *receiver,
    uint8_t *frame,
    size_t frame_capacity,
    size_t *frame_length);

#ifdef __cplusplus
}
#endif

#endif
