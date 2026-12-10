#ifndef TEST_RS485_RTOS_APP_H
#define TEST_RS485_RTOS_APP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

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

mb_rtu_rx_status_t app_rtos_rx_append_from_isr(const uint8_t *data, size_t length);
mb_rtu_rx_status_t app_rtos_rx_interchar_gap_from_isr(uint32_t silence_us);
mb_rtu_rx_status_t app_rtos_rx_gap_timeout_from_isr(void);

typedef bool (*app_rs485_tx_start_fn)(void *context, const uint8_t *adu, size_t adu_length);
bool app_rtos_init(uint8_t slave_address, uint16_t initial_setpoint, bool allow_sp_write,
                   app_rs485_tx_start_fn tx_start, void *tx_context);

#endif
