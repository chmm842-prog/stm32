#include "rs485_ll.h"

#include "rtos_app.h"

#include <string.h>

rs485_ll_t g_rs485_ll;

static bool rs485_ll_port_is_valid(const rs485_ll_port_t *port)
{
    return (port != NULL) &&
           (port->configure != NULL) &&
           (port->rx_enable != NULL) &&
           (port->rx_line_idle != NULL) &&
           (port->rx_dma_pending != NULL) &&
           (port->take_rx_dma_event != NULL) &&
           (port->recover_rx_dma != NULL) &&
           (port->start_tx_dma != NULL) &&
           (port->take_tx_dma_event != NULL) &&
           (port->stop_tx_dma != NULL) &&
           (port->set_tc_irq_enabled != NULL) &&
           (port->tc_pending != NULL) &&
           (port->clear_tc != NULL) &&
           (port->uart_error_pending != NULL) &&
           (port->clear_uart_errors != NULL) &&
           (port->set_de != NULL) &&
           (port->timer_start != NULL) &&
           (port->timer_stop != NULL) &&
           (port->timer_update_pending != NULL) &&
           (port->timer_update_clear != NULL) &&
           (port->timer_counter != NULL) &&
           (port->irq_save != NULL) &&
           (port->irq_restore != NULL);
}

static void rs485_ll_timer_restart(rs485_ll_t *driver)
{
    driver->port.timer_start(driver->port.context, RS485_LL_T3_5_US);
    driver->timer_phase = RS485_LL_TIMER_T3_5;
}

static void rs485_ll_complete_candidate(rs485_ll_t *driver)
{
    mb_rtu_rx_status_t status;

    driver->port.timer_stop(driver->port.context);
    driver->port.timer_update_clear(driver->port.context);
    driver->timer_phase = RS485_LL_TIMER_IDLE;
    status = app_rtos_rx_gap_timeout_from_isr();
    if (status == MB_RTU_RX_FRAME_READY) {
        ++driver->completed_frames;
    }
    driver->rx_active = false;
}

static void rs485_ll_discard_rx_candidate(rs485_ll_t *driver)
{
    /* Discard the current candidate and remain in discard mode until t3.5. */
    (void)app_rtos_rx_interchar_gap_from_isr(RS485_LL_T1_5_US + 1U);
    driver->rx_active = true;
    rs485_ll_timer_restart(driver);
}

static void rs485_ll_mark_rx_fault(rs485_ll_t *driver, bool dma_error)
{
    if (dma_error) {
        ++driver->rx_dma_errors;
    } else {
        ++driver->rx_overruns;
    }
    rs485_ll_discard_rx_candidate(driver);
    if (!driver->port.recover_rx_dma(driver->port.context)) {
        ++driver->rx_recovery_failures;
        driver->started = false;
    }
}

static void rs485_ll_process_rx_byte(rs485_ll_t *driver, uint8_t byte)
{
    uint32_t elapsed_us = 0U;
    uint32_t silence_us = 0U;

    /*
     * The DMA half/full flags timestamp each received byte (2-byte circular
     * buffer: HT and TC alternate once per byte). TIM3 measures from the
     * previous DMA service. The guard phase lets a byte completing at the
     * t3.5 boundary be classified before the candidate is published.
     */
    if (driver->timer_phase == RS485_LL_TIMER_T3_5) {
        if (driver->port.timer_update_pending(driver->port.context)) {
            driver->port.timer_update_clear(driver->port.context);
            driver->port.timer_start(driver->port.context, RS485_LL_T3_5_GUARD_US);
            driver->timer_phase = RS485_LL_TIMER_GUARD;
        }
    }

    if ((driver->timer_phase == RS485_LL_TIMER_GUARD) &&
        driver->port.timer_update_pending(driver->port.context)) {
        rs485_ll_complete_candidate(driver);
    }

    if (driver->timer_phase == RS485_LL_TIMER_T3_5) {
        elapsed_us = driver->port.timer_counter(driver->port.context);
    } else if (driver->timer_phase == RS485_LL_TIMER_GUARD) {
        elapsed_us = RS485_LL_T3_5_US +
                     driver->port.timer_counter(driver->port.context);
    }

    if ((driver->timer_phase != RS485_LL_TIMER_IDLE) &&
        (elapsed_us > RS485_LL_CHAR_TIME_US)) {
        silence_us = elapsed_us - RS485_LL_CHAR_TIME_US;
        if (silence_us >= RS485_LL_T3_5_US) {
            rs485_ll_complete_candidate(driver);
        } else if (silence_us > RS485_LL_T1_5_US) {
            (void)app_rtos_rx_interchar_gap_from_isr(silence_us);
        }
    }

    (void)app_rtos_rx_append_from_isr(&byte, 1U);
    ++driver->rx_bytes;
    driver->rx_active = true;
    rs485_ll_timer_restart(driver);
}

static void rs485_ll_finish_tx(rs485_ll_t *driver)
{
    driver->port.set_tc_irq_enabled(driver->port.context, false);
    driver->port.clear_tc(driver->port.context);
    driver->port.set_de(driver->port.context, false);
    if (!driver->port.rx_enable(driver->port.context, true)) {
        ++driver->rx_recovery_failures;
        driver->started = false;
    }
    driver->tx_state = RS485_LL_TX_IDLE;
    driver->rx_active = false;
    ++driver->tx_completed;
}

bool rs485_ll_init(rs485_ll_t *driver, const rs485_ll_port_t *port)
{
    if ((driver == NULL) || !rs485_ll_port_is_valid(port)) return false;

    (void)memset(driver, 0, sizeof(*driver));
    driver->port = *port;
    driver->tx_state = RS485_LL_TX_IDLE;
    driver->timer_phase = RS485_LL_TIMER_IDLE;
    driver->port.set_de(driver->port.context, false);

    if (!driver->port.configure(driver->port.context,
                                driver->rx_dma_buffer,
                                sizeof(driver->rx_dma_buffer))) {
        driver->port.set_de(driver->port.context, false);
        return false;
    }

    driver->initialized = true;
    return true;
}

bool rs485_ll_start(rs485_ll_t *driver)
{
    if ((driver == NULL) || !driver->initialized || driver->started) return false;

    driver->port.set_de(driver->port.context, false);
    driver->port.timer_stop(driver->port.context);
    driver->port.timer_update_clear(driver->port.context);
    driver->timer_phase = RS485_LL_TIMER_IDLE;
    driver->rx_active = false;

    if (!driver->port.rx_enable(driver->port.context, true)) return false;
    driver->started = true;
    return true;
}

bool rs485_ll_tx_start(void *context, const uint8_t *adu, size_t adu_length)
{
    rs485_ll_t *driver = (rs485_ll_t *)context;
    uint32_t irq_state;

    if ((driver == NULL) || (adu == NULL) || (adu_length == 0U) ||
        (adu_length > RS485_LL_TX_BUFFER_SIZE) || !driver->initialized ||
        !driver->started) {
        return false;
    }

    irq_state = driver->port.irq_save(driver->port.context);
    if ((driver->tx_state != RS485_LL_TX_IDLE) || driver->rx_active ||
        !driver->port.rx_line_idle(driver->port.context) ||
        driver->port.rx_dma_pending(driver->port.context)) {
        ++driver->tx_start_rejections;
        driver->port.irq_restore(driver->port.context, irq_state);
        return false;
    }
    driver->tx_state = RS485_LL_TX_PREPARING;
    driver->port.irq_restore(driver->port.context, irq_state);

    (void)memcpy(driver->tx_buffer, adu, adu_length);

    /* Recheck after copying; do not hold PRIMASK while stopping RX DMA. */
    irq_state = driver->port.irq_save(driver->port.context);
    if ((driver->tx_state != RS485_LL_TX_PREPARING) || driver->rx_active ||
        !driver->port.rx_line_idle(driver->port.context) ||
        driver->port.rx_dma_pending(driver->port.context)) {
        driver->tx_state = RS485_LL_TX_IDLE;
        ++driver->tx_start_rejections;
        driver->port.irq_restore(driver->port.context, irq_state);
        return false;
    }
    driver->port.irq_restore(driver->port.context, irq_state);

    /* The hardware adapter may need a bounded stream-disable wait; keep IRQs on. */
    if (!driver->port.rx_enable(driver->port.context, false)) {
        ++driver->tx_start_rejections;
        if (!driver->port.rx_enable(driver->port.context, true)) {
            ++driver->rx_recovery_failures;
            driver->started = false;
        }
        driver->tx_state = RS485_LL_TX_IDLE;
        return false;
    }

    irq_state = driver->port.irq_save(driver->port.context);
    if ((driver->tx_state != RS485_LL_TX_PREPARING) || driver->rx_active ||
        !driver->port.rx_line_idle(driver->port.context) ||
        driver->port.rx_dma_pending(driver->port.context)) {
        driver->tx_state = RS485_LL_TX_IDLE;
        ++driver->tx_start_rejections;
        driver->port.irq_restore(driver->port.context, irq_state);
        if (!driver->port.rx_enable(driver->port.context, true)) {
            ++driver->rx_recovery_failures;
            driver->started = false;
        }
        return false;
    }

    driver->port.timer_stop(driver->port.context);
    driver->port.timer_update_clear(driver->port.context);
    driver->timer_phase = RS485_LL_TIMER_IDLE;
    driver->port.set_de(driver->port.context, true);
    driver->tx_state = RS485_LL_TX_DMA_ACTIVE;
    if (!driver->port.start_tx_dma(driver->port.context,
                                   driver->tx_buffer,
                                   adu_length)) {
        driver->port.set_de(driver->port.context, false);
        driver->tx_state = RS485_LL_TX_IDLE;
        ++driver->tx_start_rejections;
        driver->port.irq_restore(driver->port.context, irq_state);
        if (!driver->port.rx_enable(driver->port.context, true)) {
            ++driver->rx_recovery_failures;
            driver->started = false;
        }
        return false;
    }

    driver->port.irq_restore(driver->port.context, irq_state);
    return true;
}

void rs485_ll_dma_rx_irq_handler(rs485_ll_t *driver)
{
    uint8_t byte;

    if ((driver == NULL) || !driver->started ||
        (driver->tx_state != RS485_LL_TX_IDLE)) return;

    /* At most two pending events can exist in the 2-byte circular DMA ring. */
    for (uint8_t count = 0U; count < 2U; ++count) {
        const rs485_ll_rx_dma_event_t event =
            driver->port.take_rx_dma_event(driver->port.context, &byte);
        if (event == RS485_LL_RX_DMA_NONE) break;
        if (event == RS485_LL_RX_DMA_BYTE) {
            rs485_ll_process_rx_byte(driver, byte);
        } else {
            rs485_ll_mark_rx_fault(driver, event == RS485_LL_RX_DMA_ERROR);
            break;
        }
    }
}

static void rs485_ll_release_tx_without_data(rs485_ll_t *driver)
{
    driver->port.set_tc_irq_enabled(driver->port.context, false);
    driver->port.clear_tc(driver->port.context);
    driver->port.set_de(driver->port.context, false);
    if (!driver->port.rx_enable(driver->port.context, true)) {
        ++driver->rx_recovery_failures;
        driver->started = false;
    }
    driver->tx_state = RS485_LL_TX_IDLE;
    driver->rx_active = false;
}

void rs485_ll_dma_tx_irq_handler(rs485_ll_t *driver)
{
    bool transfer_error = false;
    bool data_started = false;

    if ((driver == NULL) || (driver->tx_state != RS485_LL_TX_DMA_ACTIVE)) return;
    if (!driver->port.take_tx_dma_event(driver->port.context,
                                        &transfer_error,
                                        &data_started)) return;

    driver->port.stop_tx_dma(driver->port.context);
    if (transfer_error) ++driver->tx_dma_errors;

    /* If DMA failed before writing any byte, no USART TC edge can follow. */
    if (transfer_error && !data_started) {
        rs485_ll_release_tx_without_data(driver);
        return;
    }

    /* DMA TC means the final byte reached USART DR, not the end of the wire. */
    driver->tx_state = RS485_LL_TX_WAIT_USART_TC;
    driver->port.set_tc_irq_enabled(driver->port.context, true);
}

void rs485_ll_usart2_irq_handler(rs485_ll_t *driver)
{
    if (driver == NULL) return;

    if (driver->port.uart_error_pending(driver->port.context)) {
        driver->port.clear_uart_errors(driver->port.context);
        if (driver->tx_state == RS485_LL_TX_IDLE) {
            ++driver->uart_errors;
            rs485_ll_discard_rx_candidate(driver);
            if (!driver->port.recover_rx_dma(driver->port.context)) {
                ++driver->rx_recovery_failures;
                driver->started = false;
            }
        }
    }

    if ((driver->tx_state == RS485_LL_TX_WAIT_USART_TC) &&
        driver->port.tc_pending(driver->port.context)) {
        rs485_ll_finish_tx(driver);
    }
}

void rs485_ll_tim3_irq_handler(rs485_ll_t *driver)
{
    if ((driver == NULL) || !driver->started ||
        !driver->port.timer_update_pending(driver->port.context)) return;

    driver->port.timer_update_clear(driver->port.context);
    if (driver->timer_phase == RS485_LL_TIMER_T3_5) {
        driver->port.timer_start(driver->port.context, RS485_LL_T3_5_GUARD_US);
        driver->timer_phase = RS485_LL_TIMER_GUARD;
    } else if (driver->timer_phase == RS485_LL_TIMER_GUARD) {
        rs485_ll_complete_candidate(driver);
    }
}
