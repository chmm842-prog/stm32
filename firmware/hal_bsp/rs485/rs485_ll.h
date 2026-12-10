#ifndef RS485_LL_H
#define RS485_LL_H

#include "rs485_ll_port.h"

#ifdef __cplusplus
extern "C" {
#endif

#define RS485_LL_RX_DMA_BUFFER_SIZE 2U
#define RS485_LL_TX_BUFFER_SIZE 256U
#define RS485_LL_T1_5_US 750U
#define RS485_LL_T3_5_US 1750U
/* 10 bits at 115200 bit/s = 86.806 us; round to the 1 MHz timer tick. */
#define RS485_LL_CHAR_TIME_US 87U
/* One character plus 38 us ISR-latency margin gives a t3.5 boundary guard. */
#define RS485_LL_T3_5_GUARD_US 125U
#define RS485_LL_T3_5_TIMEOUT_US (RS485_LL_T3_5_US + RS485_LL_T3_5_GUARD_US)

typedef enum {
    RS485_LL_TX_IDLE = 0,
    RS485_LL_TX_PREPARING,
    RS485_LL_TX_DMA_ACTIVE,
    RS485_LL_TX_WAIT_USART_TC
} rs485_ll_tx_state_t;

typedef enum {
    RS485_LL_TIMER_IDLE = 0,
    RS485_LL_TIMER_T3_5
} rs485_ll_timer_phase_t;

typedef struct {
    rs485_ll_port_t port;
    uint8_t rx_dma_buffer[RS485_LL_RX_DMA_BUFFER_SIZE];
    uint8_t tx_buffer[RS485_LL_TX_BUFFER_SIZE];
    volatile rs485_ll_tx_state_t tx_state;
    volatile rs485_ll_timer_phase_t timer_phase;
    volatile bool rx_active;
    bool initialized;
    bool started;

    volatile uint32_t rx_bytes;
    volatile uint32_t rx_overruns;
    volatile uint32_t rx_dma_errors;
    volatile uint32_t uart_errors;
    volatile uint32_t completed_frames;
    volatile uint32_t tx_start_rejections;
    volatile uint32_t tx_dma_errors;
    volatile uint32_t tx_completed;
    volatile uint32_t rx_recovery_failures;
} rs485_ll_t;

/* Default STM32F407 driver instance used by the application IRQ glue. */
extern rs485_ll_t g_rs485_ll;

/*
 * Bind a hardware port and configure USART2 / DMA1 / TIM3. Call after the
 * CubeMX peripheral initializers and before enabling communication IRQs.
 * No heap allocation; task context only.
 */
bool rs485_ll_init(rs485_ll_t *driver, const rs485_ll_port_t *port);

/*
 * Start circular RX DMA and the USART receiver. Call only after app_rtos_init
 * has succeeded, so a t3.5 ISR can safely notify Task_Comm. Task context only.
 */
bool rs485_ll_start(rs485_ll_t *driver);

/*
 * Task_Comm TX adapter. Copies the ADU into driver-owned storage before it
 * returns true. False guarantees no DMA was started and no pointer retained.
 * Task context only; safe against priority-6 RX/timer interrupts.
 */
bool rs485_ll_tx_start(void *context, const uint8_t *adu, size_t adu_length);

/* IRQ hooks to call from the CubeMX-generated vector handlers. */
void rs485_ll_dma_rx_irq_handler(rs485_ll_t *driver);
void rs485_ll_dma_tx_irq_handler(rs485_ll_t *driver);
void rs485_ll_usart2_irq_handler(rs485_ll_t *driver);
void rs485_ll_tim3_irq_handler(rs485_ll_t *driver);

#ifdef __cplusplus
}
#endif

#endif
