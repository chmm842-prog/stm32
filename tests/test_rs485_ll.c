#include "unity.h"
#include "rs485_ll.h"
#include "rtos_app.h"

#include <string.h>

typedef struct {
    rs485_ll_rx_dma_event_t event;
    uint8_t byte;
} mock_rx_event_t;

typedef struct {
    uint8_t *rx_buffer;
    size_t rx_buffer_length;
    bool configure_ok;
    bool rx_enable_ok;
    bool tx_start_ok;
    bool rx_enabled;
    bool rx_line_high;
    bool rx_pending;
    bool rx_event_during_disable;
    bool uart_error_during_disable;
    bool de_high;
    bool timer_running;
    bool timer_update;
    uint16_t timer_duration;
    uint16_t timer_count;
    bool tx_event_pending;
    bool tx_event_error;
    bool tx_data_started;
    bool tc_irq_enabled;
    bool tc_flag;
    bool uart_error;
    uint32_t irq_save_count;
    uint32_t irq_restore_count;
    uint32_t rx_recover_count;
    uint32_t tx_stop_count;
    const uint8_t *tx_dma_pointer;
    size_t tx_dma_length;
    mock_rx_event_t rx_events[8];
    size_t rx_read;
    size_t rx_write;
} mock_port_t;

static rs485_ll_t driver;
static mock_port_t mock_port;
static uint8_t rx_candidate[RS485_LL_TX_BUFFER_SIZE];
static size_t rx_candidate_length;
static bool rx_candidate_invalid;
static uint8_t completed_frame[RS485_LL_TX_BUFFER_SIZE];
static size_t completed_frame_length;
static unsigned completed_frame_count;
unsigned test_count;

static bool mock_configure(void *context, uint8_t *buffer, size_t length)
{
    mock_port_t *mock = (mock_port_t *)context;
    mock->rx_buffer = buffer;
    mock->rx_buffer_length = length;
    return mock->configure_ok && (length == RS485_LL_RX_DMA_BUFFER_SIZE);
}

static bool mock_rx_enable(void *context, bool enabled)
{
    mock_port_t *mock = (mock_port_t *)context;
    if (!mock->rx_enable_ok) return false;
    mock->rx_enabled = enabled;
    if (!enabled && mock->rx_event_during_disable) {
        mock->rx_pending = true;
        mock->rx_events[mock->rx_write % 8U].event = RS485_LL_RX_DMA_BYTE;
        mock->rx_events[mock->rx_write % 8U].byte = 0x5AU;
        ++mock->rx_write;
    }
    if (!enabled && mock->uart_error_during_disable) {
        mock->uart_error = true;
        rs485_ll_usart2_irq_handler(&driver);
    }
    return true;
}

static bool mock_rx_line_idle(void *context)
{
    return ((mock_port_t *)context)->rx_line_high;
}

static bool mock_rx_dma_pending(void *context)
{
    mock_port_t *mock = (mock_port_t *)context;
    return mock->rx_pending || (mock->rx_read != mock->rx_write);
}

static rs485_ll_rx_dma_event_t mock_take_rx_dma_event(void *context, uint8_t *byte)
{
    mock_port_t *mock = (mock_port_t *)context;
    mock_rx_event_t event;
    if (mock->rx_read == mock->rx_write) return RS485_LL_RX_DMA_NONE;
    event = mock->rx_events[mock->rx_read % 8U];
    ++mock->rx_read;
    if (mock->rx_read == mock->rx_write) mock->rx_pending = false;
    if (event.event == RS485_LL_RX_DMA_BYTE) *byte = event.byte;
    return event.event;
}

static bool mock_recover_rx_dma(void *context)
{
    ++((mock_port_t *)context)->rx_recover_count;
    return true;
}

static bool mock_start_tx_dma(void *context, const uint8_t *data, size_t length)
{
    mock_port_t *mock = (mock_port_t *)context;
    if (!mock->tx_start_ok) return false;
    mock->tx_dma_pointer = data;
    mock->tx_dma_length = length;
    return true;
}

static bool mock_take_tx_dma_event(void *context, bool *transfer_error, bool *data_started)
{
    mock_port_t *mock = (mock_port_t *)context;
    if (!mock->tx_event_pending) return false;
    mock->tx_event_pending = false;
    *transfer_error = mock->tx_event_error;
    *data_started = mock->tx_data_started;
    return true;
}

static void mock_stop_tx_dma(void *context)
{
    ++((mock_port_t *)context)->tx_stop_count;
}

static void mock_set_tc_irq_enabled(void *context, bool enabled)
{
    ((mock_port_t *)context)->tc_irq_enabled = enabled;
}

static bool mock_tc_pending(void *context)
{
    return ((mock_port_t *)context)->tc_flag;
}

static void mock_clear_tc(void *context)
{
    ((mock_port_t *)context)->tc_flag = false;
}

static bool mock_uart_error_pending(void *context)
{
    return ((mock_port_t *)context)->uart_error;
}

static void mock_clear_uart_errors(void *context)
{
    ((mock_port_t *)context)->uart_error = false;
}

static void mock_set_de(void *context, bool enabled)
{
    ((mock_port_t *)context)->de_high = enabled;
}

static void mock_timer_start(void *context, uint16_t duration_us)
{
    mock_port_t *mock = (mock_port_t *)context;
    mock->timer_running = true;
    mock->timer_update = false;
    mock->timer_duration = duration_us;
    mock->timer_count = 0U;
}

static void mock_timer_stop(void *context)
{
    mock_port_t *mock = (mock_port_t *)context;
    mock->timer_running = false;
    mock->timer_update = false;
    mock->timer_count = 0U;
}

static bool mock_timer_update_pending(void *context)
{
    return ((mock_port_t *)context)->timer_update;
}

static void mock_timer_update_clear(void *context)
{
    ((mock_port_t *)context)->timer_update = false;
}

static uint16_t mock_timer_counter(void *context)
{
    return ((mock_port_t *)context)->timer_count;
}

static uint32_t mock_irq_save(void *context)
{
    ++((mock_port_t *)context)->irq_save_count;
    return 0xA5U;
}

static void mock_irq_restore(void *context, uint32_t state)
{
    if (state == 0xA5U) ++((mock_port_t *)context)->irq_restore_count;
}

static const rs485_ll_port_t mock_port_ops = {
    .context = &mock_port,
    .configure = mock_configure,
    .rx_enable = mock_rx_enable,
    .rx_line_idle = mock_rx_line_idle,
    .rx_dma_pending = mock_rx_dma_pending,
    .take_rx_dma_event = mock_take_rx_dma_event,
    .recover_rx_dma = mock_recover_rx_dma,
    .start_tx_dma = mock_start_tx_dma,
    .take_tx_dma_event = mock_take_tx_dma_event,
    .stop_tx_dma = mock_stop_tx_dma,
    .set_tc_irq_enabled = mock_set_tc_irq_enabled,
    .tc_pending = mock_tc_pending,
    .clear_tc = mock_clear_tc,
    .uart_error_pending = mock_uart_error_pending,
    .clear_uart_errors = mock_clear_uart_errors,
    .set_de = mock_set_de,
    .timer_start = mock_timer_start,
    .timer_stop = mock_timer_stop,
    .timer_update_pending = mock_timer_update_pending,
    .timer_update_clear = mock_timer_update_clear,
    .timer_counter = mock_timer_counter,
    .irq_save = mock_irq_save,
    .irq_restore = mock_irq_restore
};

static void queue_rx_event(rs485_ll_rx_dma_event_t event, uint8_t byte)
{
    mock_port.rx_events[mock_port.rx_write % 8U].event = event;
    mock_port.rx_events[mock_port.rx_write % 8U].byte = byte;
    ++mock_port.rx_write;
}

static void deliver_rx_byte(uint8_t byte, uint16_t elapsed_since_previous_dma_irq)
{
    if (driver.timer_phase == RS485_LL_TIMER_T3_5) {
        if (elapsed_since_previous_dma_irq >= RS485_LL_T3_5_US) {
            mock_port.timer_update = true;
            mock_port.timer_count = 0U;
        } else {
            mock_port.timer_update = false;
            mock_port.timer_count = elapsed_since_previous_dma_irq;
        }
    } else if (driver.timer_phase == RS485_LL_TIMER_GUARD) {
        if (elapsed_since_previous_dma_irq >= RS485_LL_T3_5_US) {
            mock_port.timer_count = (uint16_t)(elapsed_since_previous_dma_irq - RS485_LL_T3_5_US);
        } else {
            mock_port.timer_count = 0U;
        }
        mock_port.timer_update = mock_port.timer_count >= RS485_LL_T3_5_GUARD_US;
    }
    queue_rx_event(RS485_LL_RX_DMA_BYTE, byte);
    rs485_ll_dma_rx_irq_handler(&driver);
}

static void fire_t3_5_and_guard(void)
{
    mock_port.timer_update = true;
    rs485_ll_tim3_irq_handler(&driver);
    TEST_ASSERT_EQUAL_UINT(RS485_LL_TIMER_GUARD, driver.timer_phase);
    mock_port.timer_update = true;
    rs485_ll_tim3_irq_handler(&driver);
    TEST_ASSERT_EQUAL_UINT(RS485_LL_TIMER_IDLE, driver.timer_phase);
}

static void reset_rx_collector(void)
{
    memset(rx_candidate, 0, sizeof(rx_candidate));
    memset(completed_frame, 0, sizeof(completed_frame));
    rx_candidate_length = 0U;
    rx_candidate_invalid = false;
    completed_frame_length = 0U;
    completed_frame_count = 0U;
}

mb_rtu_rx_status_t app_rtos_rx_append_from_isr(const uint8_t *data, size_t length)
{
    if ((data == NULL) && (length != 0U)) return MB_RTU_RX_BAD_ARGUMENT;
    if (rx_candidate_invalid) return MB_RTU_RX_INTERCHAR_TIMEOUT;
    if (length > (sizeof(rx_candidate) - rx_candidate_length)) {
        rx_candidate_invalid = true;
        rx_candidate_length = 0U;
        return MB_RTU_RX_OVERFLOW;
    }
    if (length != 0U) {
        memcpy(&rx_candidate[rx_candidate_length], data, length);
        rx_candidate_length += length;
    }
    return MB_RTU_RX_OK;
}

mb_rtu_rx_status_t app_rtos_rx_interchar_gap_from_isr(uint32_t silence_us)
{
    if (silence_us <= RS485_LL_T1_5_US || silence_us >= RS485_LL_T3_5_US) {
        return MB_RTU_RX_BAD_ARGUMENT;
    }
    rx_candidate_invalid = true;
    rx_candidate_length = 0U;
    return MB_RTU_RX_INTERCHAR_TIMEOUT;
}

mb_rtu_rx_status_t app_rtos_rx_gap_timeout_from_isr(void)
{
    if (rx_candidate_invalid) {
        rx_candidate_invalid = false;
        rx_candidate_length = 0U;
        return MB_RTU_RX_INTERCHAR_TIMEOUT;
    }
    if (rx_candidate_length == 0U) return MB_RTU_RX_NO_FRAME;
    memcpy(completed_frame, rx_candidate, rx_candidate_length);
    completed_frame_length = rx_candidate_length;
    ++completed_frame_count;
    rx_candidate_length = 0U;
    return MB_RTU_RX_FRAME_READY;
}

void setUp(void)
{
    memset(&driver, 0, sizeof(driver));
    memset(&mock_port, 0, sizeof(mock_port));
    reset_rx_collector();
    mock_port.configure_ok = true;
    mock_port.rx_enable_ok = true;
    mock_port.tx_start_ok = true;
    mock_port.tx_data_started = true;
    mock_port.rx_line_high = true;
    TEST_ASSERT_TRUE(rs485_ll_init(&driver, &mock_port_ops));
    TEST_ASSERT_TRUE(rs485_ll_start(&driver));
}

void tearDown(void) { }

static void test_init_rejects_invalid_port_and_config_failure(void)
{
    rs485_ll_t local;
    rs485_ll_port_t invalid = mock_port_ops;
    invalid.timer_start = NULL;
    TEST_ASSERT_FALSE(rs485_ll_init(&local, &invalid));

    mock_port.configure_ok = false;
    TEST_ASSERT_FALSE(rs485_ll_init(&local, &mock_port_ops));
    TEST_ASSERT_FALSE(local.initialized);
    TEST_ASSERT_FALSE(mock_port.de_high);
}

static void test_start_enables_rx_and_keeps_de_low(void)
{
    TEST_ASSERT_TRUE(mock_port.rx_enabled);
    TEST_ASSERT_FALSE(mock_port.de_high);
    TEST_ASSERT_TRUE(driver.started);
    TEST_ASSERT_EQUAL_UINT(RS485_LL_TIMER_IDLE, driver.timer_phase);
}

static void test_t1_5_exact_boundary_is_accepted_and_one_microsecond_over_is_discarded(void)
{
    deliver_rx_byte(0x11U, 0U);
    deliver_rx_byte(0x22U, 837U); /* 837 - 87 character time = 750 us. */
    TEST_ASSERT_FALSE(rx_candidate_invalid);
    TEST_ASSERT_EQUAL_UINT(2U, rx_candidate_length);

    deliver_rx_byte(0x33U, 838U); /* 838 - 87 = 751 us: invalidate whole ADU. */
    TEST_ASSERT_TRUE(rx_candidate_invalid);
    TEST_ASSERT_EQUAL_UINT(0U, rx_candidate_length);
    fire_t3_5_and_guard();
    TEST_ASSERT_EQUAL_UINT(0U, completed_frame_count);
    TEST_ASSERT_FALSE(rx_candidate_invalid);
}

static void test_t3_5_boundary_guard_distinguishes_1749_from_1750_microseconds(void)
{
    deliver_rx_byte(0xA1U, 0U);
    mock_port.timer_update = true;
    rs485_ll_tim3_irq_handler(&driver);
    TEST_ASSERT_EQUAL_UINT(RS485_LL_TIMER_GUARD, driver.timer_phase);
    mock_port.timer_count = 86U; /* 1750 + 86 - 87 = 1749 us. */
    mock_port.timer_update = false;
    queue_rx_event(RS485_LL_RX_DMA_BYTE, 0xA2U);
    rs485_ll_dma_rx_irq_handler(&driver);
    TEST_ASSERT_TRUE(rx_candidate_invalid);
    TEST_ASSERT_EQUAL_UINT(0U, completed_frame_count);

    /* A fresh driver instance for the exact t3.5 boundary. */
    setUp();
    deliver_rx_byte(0xB1U, 0U);
    mock_port.timer_update = true;
    rs485_ll_tim3_irq_handler(&driver);
    mock_port.timer_count = 87U; /* 1750 + 87 - 87 = 1750 us. */
    mock_port.timer_update = false;
    queue_rx_event(RS485_LL_RX_DMA_BYTE, 0xB2U);
    rs485_ll_dma_rx_irq_handler(&driver);
    TEST_ASSERT_EQUAL_UINT(1U, completed_frame_count);
    TEST_ASSERT_EQUAL_UINT(1U, completed_frame_length);
    TEST_ASSERT_EQUAL_HEX8(0xB1U, completed_frame[0]);
    TEST_ASSERT_FALSE(rx_candidate_invalid);
    TEST_ASSERT_EQUAL_UINT(1U, rx_candidate_length);
    TEST_ASSERT_EQUAL_HEX8(0xB2U, rx_candidate[0]);
}

static void test_t3_5_timer_completes_frame_after_guard_if_no_more_bytes_arrive(void)
{
    deliver_rx_byte(0x01U, 0U);
    fire_t3_5_and_guard();
    TEST_ASSERT_EQUAL_UINT(1U, completed_frame_count);
    TEST_ASSERT_EQUAL_UINT(1U, completed_frame_length);
    TEST_ASSERT_EQUAL_HEX8(0x01U, completed_frame[0]);
    TEST_ASSERT_FALSE(driver.rx_active);
}

static void test_dma_overrun_discards_candidate_and_recovers_after_t3_5(void)
{
    deliver_rx_byte(0x01U, 0U);
    queue_rx_event(RS485_LL_RX_DMA_OVERRUN, 0U);
    rs485_ll_dma_rx_irq_handler(&driver);
    TEST_ASSERT_EQUAL_UINT32(1U, driver.rx_overruns);
    TEST_ASSERT_EQUAL_UINT32(1U, mock_port.rx_recover_count);
    TEST_ASSERT_TRUE(rx_candidate_invalid);
    fire_t3_5_and_guard();
    TEST_ASSERT_FALSE(rx_candidate_invalid);
    deliver_rx_byte(0x02U, 0U);
    TEST_ASSERT_EQUAL_UINT(1U, rx_candidate_length);
}

static void test_dma_and_uart_errors_drop_candidate_until_gap(void)
{
    deliver_rx_byte(0x01U, 0U);
    queue_rx_event(RS485_LL_RX_DMA_ERROR, 0U);
    rs485_ll_dma_rx_irq_handler(&driver);
    TEST_ASSERT_EQUAL_UINT32(1U, driver.rx_dma_errors);
    TEST_ASSERT_TRUE(rx_candidate_invalid);

    fire_t3_5_and_guard();
    deliver_rx_byte(0x02U, 0U);
    mock_port.uart_error = true;
    rs485_ll_usart2_irq_handler(&driver);
    TEST_ASSERT_EQUAL_UINT32(1U, driver.uart_errors);
    TEST_ASSERT_TRUE(rx_candidate_invalid);
}

static void test_tx_refuses_active_rx_low_bus_or_pending_dma(void)
{
    const uint8_t response[] = {0x01U, 0x03U, 0x02U, 0x00U, 0x01U};
    deliver_rx_byte(0x01U, 0U);
    TEST_ASSERT_FALSE(rs485_ll_tx_start(&driver, response, sizeof(response)));

    fire_t3_5_and_guard();
    mock_port.rx_line_high = false;
    TEST_ASSERT_FALSE(rs485_ll_tx_start(&driver, response, sizeof(response)));
    mock_port.rx_line_high = true;
    mock_port.rx_pending = true;
    TEST_ASSERT_FALSE(rs485_ll_tx_start(&driver, response, sizeof(response)));
    TEST_ASSERT_EQUAL_UINT32(3U, driver.tx_start_rejections);
    TEST_ASSERT_FALSE(mock_port.de_high);
}

static void test_tx_refuses_rx_event_arriving_while_disabling_rx_dma(void)
{
    const uint8_t response[] = {0x01U, 0x03U, 0x00U, 0x00U};
    mock_port.rx_event_during_disable = true;
    TEST_ASSERT_FALSE(rs485_ll_tx_start(&driver, response, sizeof(response)));
    TEST_ASSERT_EQUAL_UINT(RS485_LL_TX_IDLE, driver.tx_state);
    TEST_ASSERT_FALSE(mock_port.de_high);
    TEST_ASSERT_TRUE(mock_port.rx_enabled);
    TEST_ASSERT_TRUE(mock_port.rx_pending);
    rs485_ll_dma_rx_irq_handler(&driver);
    TEST_ASSERT_FALSE(mock_port.rx_pending);
    TEST_ASSERT_EQUAL_UINT(1U, rx_candidate_length);
    TEST_ASSERT_EQUAL_HEX8(0x5AU, rx_candidate[0]);
}

static void test_tx_refuses_uart_error_during_rx_dma_disable(void)
{
    const uint8_t response[] = {0x01U, 0x03U, 0x00U, 0x00U};
    mock_port.uart_error_during_disable = true;
    TEST_ASSERT_FALSE(rs485_ll_tx_start(&driver, response, sizeof(response)));
    TEST_ASSERT_EQUAL_UINT(RS485_LL_TX_IDLE, driver.tx_state);
    TEST_ASSERT_TRUE(driver.rx_active);
    TEST_ASSERT_FALSE(mock_port.de_high);
    TEST_ASSERT_TRUE(mock_port.rx_enabled);
    TEST_ASSERT_EQUAL_UINT32(1U, driver.uart_errors);
}

static void test_tx_owns_copy_and_releases_de_only_after_usart_tc(void)
{
    uint8_t response[] = {0x01U, 0x03U, 0x02U, 0x12U, 0x34U};
    TEST_ASSERT_TRUE(rs485_ll_tx_start(&driver, response, sizeof(response)));
    TEST_ASSERT_EQUAL_UINT(RS485_LL_TX_DMA_ACTIVE, driver.tx_state);
    TEST_ASSERT_TRUE(mock_port.de_high);
    TEST_ASSERT_FALSE(mock_port.rx_enabled);
    TEST_ASSERT_EQUAL_UINT(sizeof(response), mock_port.tx_dma_length);
    TEST_ASSERT_TRUE(mock_port.tx_dma_pointer == driver.tx_buffer);

    memset(response, 0xEE, sizeof(response));
    TEST_ASSERT_EQUAL_HEX8(0x01U, mock_port.tx_dma_pointer[0]);
    TEST_ASSERT_EQUAL_HEX8(0x34U, mock_port.tx_dma_pointer[4]);

    mock_port.tx_event_pending = true;
    rs485_ll_dma_tx_irq_handler(&driver);
    TEST_ASSERT_EQUAL_UINT(RS485_LL_TX_WAIT_USART_TC, driver.tx_state);
    TEST_ASSERT_TRUE(mock_port.de_high);
    TEST_ASSERT_FALSE(mock_port.rx_enabled);
    TEST_ASSERT_TRUE(mock_port.tc_irq_enabled);

    mock_port.tc_flag = true;
    rs485_ll_usart2_irq_handler(&driver);
    TEST_ASSERT_EQUAL_UINT(RS485_LL_TX_IDLE, driver.tx_state);
    TEST_ASSERT_FALSE(mock_port.de_high);
    TEST_ASSERT_TRUE(mock_port.rx_enabled);
    TEST_ASSERT_FALSE(mock_port.tc_irq_enabled);
    TEST_ASSERT_EQUAL_UINT32(1U, driver.tx_completed);
}

static void test_tx_dma_error_still_waits_for_usart_tc_before_deasserting_de(void)
{
    const uint8_t response[] = {0x01U, 0x06U, 0x00U, 0x00U, 0x00U, 0x01U};
    TEST_ASSERT_TRUE(rs485_ll_tx_start(&driver, response, sizeof(response)));
    mock_port.tx_event_pending = true;
    mock_port.tx_event_error = true;
    rs485_ll_dma_tx_irq_handler(&driver);
    TEST_ASSERT_EQUAL_UINT32(1U, driver.tx_dma_errors);
    TEST_ASSERT_EQUAL_UINT(RS485_LL_TX_WAIT_USART_TC, driver.tx_state);
    TEST_ASSERT_TRUE(mock_port.de_high);

    mock_port.tc_flag = true;
    rs485_ll_usart2_irq_handler(&driver);
    TEST_ASSERT_FALSE(mock_port.de_high);
    TEST_ASSERT_TRUE(mock_port.rx_enabled);
}

static void test_tx_dma_error_before_first_byte_releases_de_without_waiting_for_tc(void)
{
    const uint8_t response[] = {0x01U, 0x03U, 0x00U, 0x00U};
    TEST_ASSERT_TRUE(rs485_ll_tx_start(&driver, response, sizeof(response)));
    mock_port.tx_event_pending = true;
    mock_port.tx_event_error = true;
    mock_port.tx_data_started = false;
    rs485_ll_dma_tx_irq_handler(&driver);
    TEST_ASSERT_EQUAL_UINT32(1U, driver.tx_dma_errors);
    TEST_ASSERT_EQUAL_UINT(RS485_LL_TX_IDLE, driver.tx_state);
    TEST_ASSERT_FALSE(mock_port.de_high);
    TEST_ASSERT_TRUE(mock_port.rx_enabled);
    TEST_ASSERT_FALSE(mock_port.tc_irq_enabled);
}

static void test_tx_start_failure_returns_false_without_leaving_de_high(void)
{
    const uint8_t response[] = {0x01U, 0x03U, 0x00U, 0x00U};
    mock_port.tx_start_ok = false;
    TEST_ASSERT_FALSE(rs485_ll_tx_start(&driver, response, sizeof(response)));
    TEST_ASSERT_FALSE(mock_port.de_high);
    TEST_ASSERT_TRUE(mock_port.rx_enabled);
    TEST_ASSERT_EQUAL_UINT(RS485_LL_TX_IDLE, driver.tx_state);
}

static void test_tx_rejects_second_start_while_first_is_in_flight(void)
{
    const uint8_t response[] = {0x01U, 0x03U, 0x00U, 0x00U};
    TEST_ASSERT_TRUE(rs485_ll_tx_start(&driver, response, sizeof(response)));
    TEST_ASSERT_FALSE(rs485_ll_tx_start(&driver, response, sizeof(response)));
    TEST_ASSERT_EQUAL_UINT32(1U, driver.tx_start_rejections);
    TEST_ASSERT_TRUE(mock_port.de_high);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_init_rejects_invalid_port_and_config_failure);
    RUN_TEST(test_start_enables_rx_and_keeps_de_low);
    RUN_TEST(test_t1_5_exact_boundary_is_accepted_and_one_microsecond_over_is_discarded);
    RUN_TEST(test_t3_5_boundary_guard_distinguishes_1749_from_1750_microseconds);
    RUN_TEST(test_t3_5_timer_completes_frame_after_guard_if_no_more_bytes_arrive);
    RUN_TEST(test_dma_overrun_discards_candidate_and_recovers_after_t3_5);
    RUN_TEST(test_dma_and_uart_errors_drop_candidate_until_gap);
    RUN_TEST(test_tx_refuses_active_rx_low_bus_or_pending_dma);
    RUN_TEST(test_tx_refuses_rx_event_arriving_while_disabling_rx_dma);
    RUN_TEST(test_tx_refuses_uart_error_during_rx_dma_disable);
    RUN_TEST(test_tx_owns_copy_and_releases_de_only_after_usart_tc);
    RUN_TEST(test_tx_dma_error_still_waits_for_usart_tc_before_deasserting_de);
    RUN_TEST(test_tx_dma_error_before_first_byte_releases_de_without_waiting_for_tc);
    RUN_TEST(test_tx_start_failure_returns_false_without_leaving_de_high);
    RUN_TEST(test_tx_rejects_second_start_while_first_is_in_flight);
    return UNITY_END();
}
