#ifndef MODBUS_RTU_RX_H
#define MODBUS_RTU_RX_H

#include "modbus_rtu.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MB_RTU_RX_CAPACITY MB_RTU_MAX_ADU_SIZE

typedef enum {
    MB_RTU_RX_OK = 0,
    MB_RTU_RX_FRAME_READY,
    MB_RTU_RX_NO_FRAME,
    MB_RTU_RX_OVERFLOW,
    MB_RTU_RX_BUSY,
    MB_RTU_RX_BAD_ARGUMENT,
    MB_RTU_RX_NO_CAPACITY
} mb_rtu_rx_status_t;

typedef struct {
    uint8_t data[MB_RTU_RX_CAPACITY];
    size_t length;
    volatile bool frame_ready;
    bool overflowed;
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
 * If a previous frame is waiting for Task_Comm, returns BUSY and drops this
 * chunk. If the current candidate exceeds 256 bytes, the whole candidate is
 * discarded until the next t3.5 timeout. ISR-callable; producer calls must
 * be serialized with the TIM3 timeout ISR.
 */
mb_rtu_rx_status_t mb_rtu_rx_append(
    mb_rtu_rx_t *receiver,
    const uint8_t *data,
    size_t length);

/*
 * Mark the end of a frame after the TIM3 one-shot t3.5 interval expires.
 * Call from the TIM3 interrupt at priority 6. The caller must issue the
 * required data-memory barrier before notifying Task_Comm from ISR.
 * Returns FRAME_READY, NO_FRAME, OVERFLOW, BUSY, or BAD_ARGUMENT.
 * ISR-callable; serialized with mb_rtu_rx_append().
 */
mb_rtu_rx_status_t mb_rtu_rx_on_gap_timeout(mb_rtu_rx_t *receiver);

/*
 * Copy a completed frame to a Task_Comm-owned buffer and release the receiver.
 * Call only after Task_Comm has received the ISR notification and performed
 * the target-specific data-memory barrier. Capacity and returned length are
 * in bytes. On insufficient capacity, the pending frame remains available.
 * Task context only; not reentrant with another consumer.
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
