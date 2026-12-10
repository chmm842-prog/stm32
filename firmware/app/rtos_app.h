#ifndef RTOS_APP_H
#define RTOS_APP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "modbus_rtu_rx.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    APP_TASK_CONTROL = 0,
    APP_TASK_COMM,
    APP_TASK_STORAGE,
    APP_TASK_MONITOR,
    APP_TASK_COUNT
} app_task_id_t;

/*
 * Non-blocking RS485 transmit-start adapter.
 * If true is returned, the adapter must copy the ADU into driver-owned stable
 * storage before returning; the supplied pointer is owned by Task_Comm and may
 * be reused immediately. False means no bytes started or queued and no
 * pointer retained. The adapter must refuse a busy bus or active RX. Never
 * report false after accepting a frame, since Task_Comm may retry it.
 * Task context only; never call from an ISR.
 */
typedef bool (*app_rs485_tx_start_fn)(
    void *context,
    const uint8_t *adu,
    size_t adu_length);

/* Startup diagnostic for the debugger; nonzero means reset is required. */
typedef enum {
    APP_BOOT_OK = 0,
    APP_BOOT_SP_QUEUE,
    APP_BOOT_COMM_SERVICE,
    APP_BOOT_TASK_CONTROL,
    APP_BOOT_TASK_COMM,
    APP_BOOT_TASK_STORAGE,
    APP_BOOT_TASK_MONITOR
} app_boot_fault_t;
extern volatile app_boot_fault_t g_app_boot_fault;

/* Heartbeat counters are 32-bit, single-writer values read by Task_Monitor. */
extern volatile uint32_t g_app_task_heartbeat[APP_TASK_COUNT];

/* Task_Comm is the only writer. Debug counters wrap modulo 2^32. */
extern volatile uint32_t g_app_tx_start_rejections;
extern volatile uint32_t g_app_tx_dropped_responses;

/* Task_Control is the sole writer; other tasks may read this 16-bit SP snapshot. */
extern volatile uint16_t g_app_control_setpoint;

/*
 * Create the four static CMSIS_V2 tasks, static SP queue, RTU receiver and
 * Task_Comm protocol service. Call after osKernelInitialize() and before
 * osKernelStart(). Slave address is 1..247; initial SP is 0..10000 in 0.01%.
 * A valid non-blocking TX adapter is required. All RTOS objects use static
 * storage; this function is one-shot and task-context only. Before calling,
 * keep outputs safe (drive disabled, STEP inactive, DE low) and communication
 * IRQs/DMA disabled. Never enable them or start the scheduler on false.
 * Invalid preconditions return false without allocating objects. An object
 * creation or service setup failure after a valid attempt does not return:
 * it records the cause, masks interrupts and enters the board Error_Handler.
 * Reset is required. Do not reuse partial static FreeRTOS objects in place.
 */
bool app_rtos_init(
    uint8_t slave_address,
    uint16_t initial_setpoint,
    bool allow_sp_write,
    app_rs485_tx_start_fn tx_start,
    void *tx_context);

/*
 * Consume at most one complete frame. True means consumed, not transmitted.
 * A refused response may be retried twice, a tick apart, within three kernel
 * ticks. The request itself is executed once. Task_Comm only, non-reentrant,
 * never from an ISR. False if not initialized, wrong task or no queued frame.
 */
bool app_rtos_comm_step(void);

/*
 * Append newly copied DMA bytes from the USART2 IDLE ISR.
 * Call at NVIC priority 6; no FreeRTOS API is called here.
 */
mb_rtu_rx_status_t app_rtos_rx_append_from_isr(
    const uint8_t *data,
    size_t length);

/*
 * Report measured silence on RX resumption, not just a USART IDLE interrupt.
 * Serialize with append and t3.5 handling at NVIC priority 6. Call before
 * appending resumed bytes. At >=t3.5 finish the previous frame first.
 */
mb_rtu_rx_status_t app_rtos_rx_interchar_gap_from_isr(uint32_t silence_us);

/*
 * Complete an RTU candidate from the TIM3 t3.5 ISR.
 * Call at NVIC priority 6. On a complete frame this function executes a DMB
 * and notifies Task_Comm using an ISR-safe CMSIS thread flag.
 */
mb_rtu_rx_status_t app_rtos_rx_gap_timeout_from_isr(void);

/*
 * Change SP write authorization. Task_Comm only; not ISR-callable.
 */
bool app_rtos_set_sp_write_enabled(bool enabled);

/*
 * Notify Task_Storage that queued storage work is available.
 * Task context only; no storage operation is performed in the caller.
 */
bool app_rtos_notify_storage(void);

#ifdef __cplusplus
}
#endif

#endif
