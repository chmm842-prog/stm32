#include "unity.h"
#include "rtos_app.h"
#include "cmsis_os2.h"

#include <setjmp.h>
#include <stdlib.h>
#include <string.h>

#define TEST_STATION 0x01U
#define TEST_FC_READ 0x03U
#define TEST_FC_WRITE 0x06U
#define TEST_ADU_SIZE 8U

static struct {
    uint32_t now;
    uint32_t elapsed;
    unsigned delays;
    unsigned refusals;
    unsigned calls;
    unsigned publications;
    uint16_t published;
    bool delay_error;
    bool inject_read;
    bool rx_during_publish;
    bool wrong_task;
    uint8_t frames[4][TEST_ADU_SIZE];
    size_t lengths[4];
} mock;
/* Object index: queue=1, Control=2, Comm=3, Storage=4, Monitor=5. */
static unsigned fail_at;
static unsigned creation_count;
static unsigned irq_mask_calls;
static jmp_buf boot_fault_exit;
void mock_disable_irq(void) { ++irq_mask_calls; }
void Error_Handler(void)
{
    if (fail_at == 0U) abort(); /* unexpected fault in a normal boot */
    longjmp(boot_fault_exit, 1);
}
static osThreadId_t comm_id;
static uint32_t rejections_before;
static uint32_t drops_before;

static void queue_request(uint8_t station, uint8_t function, uint16_t value)
{
    uint8_t frame[TEST_ADU_SIZE] = {
        station, function, 0x00U, 0x00U, (uint8_t)(value >> 8U), (uint8_t)value
    };
    const uint16_t crc = mb_rtu_crc16(frame, sizeof(frame) - 2U);
    frame[6] = (uint8_t)crc;
    frame[7] = (uint8_t)(crc >> 8U);
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK, app_rtos_rx_append_from_isr(frame, sizeof(frame)));
    TEST_ASSERT_EQUAL(MB_RTU_RX_FRAME_READY, app_rtos_rx_gap_timeout_from_isr());
}

static bool try_tx(void *context, const uint8_t *adu, size_t length)
{
    const unsigned index = mock.calls++;
    (void)context;
    if ((index < 4U) && (length <= TEST_ADU_SIZE)) {
        mock.lengths[index] = length;
        memcpy(mock.frames[index], adu, length);
    }
    return index >= mock.refusals;
}

osKernelState_t osKernelGetState(void) { return osKernelReady; }
uint32_t osKernelGetTickFreq(void) { return 1000U; }
uint32_t osKernelGetTickCount(void) { return mock.now; }
osStatus_t osDelayUntil(uint32_t ticks) { (void)ticks; return osOK; }

osStatus_t osDelay(uint32_t ticks)
{
    ++mock.delays;
    mock.now += ticks + mock.elapsed;
    if (mock.inject_read) {
        mock.inject_read = false;
        queue_request(TEST_STATION, TEST_FC_READ, 1U);
    }
    return mock.delay_error ? osError : osOK;
}

osMessageQueueId_t osMessageQueueNew(uint32_t count, uint32_t size,
                                     const osMessageQueueAttr_t *attr)
{
    if (++creation_count == fail_at) return NULL;
    return ((count > 0U) && (size == sizeof(uint16_t))) ? attr->cb_mem : NULL;
}

osStatus_t osMessageQueuePut(osMessageQueueId_t queue, const void *message,
                              uint8_t priority, uint32_t timeout)
{
    (void)priority;
    if ((queue == NULL) || (timeout != 0U)) return osError;
    ++mock.publications;
    mock.published = *(const uint16_t *)message;
    if (mock.rx_during_publish) queue_request(TEST_STATION, TEST_FC_READ, 1U);
    return osOK;
}

osStatus_t osMessageQueueGet(osMessageQueueId_t queue, void *message,
                              uint8_t *priority, uint32_t timeout)
{
    (void)queue;
    (void)message;
    (void)priority;
    (void)timeout;
    return osError;
}

osThreadId_t osThreadNew(void (*fn)(void *), void *arg, const osThreadAttr_t *attr)
{
    (void)fn;
    (void)arg;
    if (++creation_count == fail_at) return NULL;
    if (attr->priority == osPriorityAboveNormal) comm_id = attr->cb_mem;
    return attr->cb_mem;
}

osThreadId_t osThreadGetId(void) { return mock.wrong_task ? NULL : comm_id; }
uint32_t osThreadFlagsSet(osThreadId_t id, uint32_t flags)
{
    return (id == comm_id) ? flags : osFlagsError;
}

uint32_t osThreadFlagsWait(uint32_t flags, uint32_t options, uint32_t timeout)
{
    (void)flags;
    (void)options;
    (void)timeout;
    return osFlagsError;
}

void setUp(void)
{
    memset(&mock, 0, sizeof(mock));
    rejections_before = g_app_tx_start_rejections;
    drops_before = g_app_tx_dropped_responses;
}

void tearDown(void)
{
    TEST_ASSERT_FALSE(app_rtos_comm_step());
}

static void test_busy_then_ready_reuses_identical_reply_and_publishes_once(void)
{
    mock.refusals = 1U;
    queue_request(TEST_STATION, TEST_FC_WRITE, 6000U);
    TEST_ASSERT_TRUE(app_rtos_comm_step());
    TEST_ASSERT_EQUAL_UINT(2U, mock.calls);
    TEST_ASSERT_EQUAL_UINT(1U, mock.delays);
    TEST_ASSERT_EQUAL_UINT(1U, mock.publications);
    TEST_ASSERT_EQUAL_UINT16(6000U, mock.published);
    TEST_ASSERT_EQUAL_UINT(TEST_ADU_SIZE, mock.lengths[0]);
    TEST_ASSERT_EQUAL_UINT(TEST_ADU_SIZE, mock.lengths[1]);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(mock.frames[0], mock.frames[1], TEST_ADU_SIZE);
    TEST_ASSERT_EQUAL_UINT32(1U, g_app_tx_start_rejections - rejections_before);
    TEST_ASSERT_EQUAL_UINT32(0U, g_app_tx_dropped_responses - drops_before);
}

static void test_permanent_refusal_is_bounded_and_readback_retains_accepted_sp(void)
{
    mock.refusals = 3U;
    queue_request(TEST_STATION, TEST_FC_WRITE, 1234U);
    TEST_ASSERT_TRUE(app_rtos_comm_step());
    TEST_ASSERT_EQUAL_UINT(3U, mock.calls);
    TEST_ASSERT_EQUAL_UINT(2U, mock.delays);
    TEST_ASSERT_EQUAL_UINT(1U, mock.publications);
    TEST_ASSERT_EQUAL_UINT32(3U, g_app_tx_start_rejections - rejections_before);
    TEST_ASSERT_EQUAL_UINT32(1U, g_app_tx_dropped_responses - drops_before);
    queue_request(TEST_STATION, TEST_FC_READ, 1U);
    TEST_ASSERT_TRUE(app_rtos_comm_step());
    TEST_ASSERT_EQUAL_UINT(4U, mock.calls);
    TEST_ASSERT_EQUAL_UINT(7U, mock.lengths[3]);
    TEST_ASSERT_EQUAL_HEX8(0x04U, mock.frames[3][3]);
    TEST_ASSERT_EQUAL_HEX8(0xD2U, mock.frames[3][4]);
}

static void test_new_rx_cancels_old_reply_without_losing_next_request(void)
{
    mock.refusals = 1U;
    mock.inject_read = true;
    queue_request(TEST_STATION, TEST_FC_WRITE, 2345U);
    TEST_ASSERT_TRUE(app_rtos_comm_step());
    TEST_ASSERT_EQUAL_UINT(1U, mock.calls);
    TEST_ASSERT_EQUAL_UINT32(1U, g_app_tx_dropped_responses - drops_before);
    TEST_ASSERT_TRUE(app_rtos_comm_step());
    TEST_ASSERT_EQUAL_UINT(2U, mock.calls);
    TEST_ASSERT_EQUAL_HEX8(TEST_FC_READ, mock.frames[1][1]);
    TEST_ASSERT_EQUAL_UINT(1U, mock.publications);
}

static void test_rx_during_publication_prevents_stale_first_attempt(void)
{
    mock.rx_during_publish = true;
    queue_request(TEST_STATION, TEST_FC_WRITE, 3456U);
    TEST_ASSERT_TRUE(app_rtos_comm_step());
    TEST_ASSERT_EQUAL_UINT(0U, mock.calls);
    TEST_ASSERT_EQUAL_UINT32(1U, g_app_tx_dropped_responses - drops_before);
    TEST_ASSERT_TRUE(app_rtos_comm_step());
    TEST_ASSERT_EQUAL_UINT(1U, mock.calls);
    TEST_ASSERT_EQUAL_HEX8(TEST_FC_READ, mock.frames[0][1]);
    TEST_ASSERT_EQUAL_UINT(1U, mock.publications);
}

static void test_last_allowed_attempt_can_succeed_across_tick_wrap(void)
{
    mock.now = UINT32_MAX;
    mock.refusals = 2U;
    queue_request(TEST_STATION, TEST_FC_READ, 1U);
    TEST_ASSERT_TRUE(app_rtos_comm_step());
    TEST_ASSERT_EQUAL_UINT(3U, mock.calls);
    TEST_ASSERT_EQUAL_UINT32(1U, mock.now);
    TEST_ASSERT_EQUAL_UINT32(0U, g_app_tx_dropped_responses - drops_before);
}

static void test_expired_deadline_prevents_late_tx_across_tick_wrap(void)
{
    mock.now = UINT32_MAX - 1U;
    mock.elapsed = 2U;
    mock.refusals = 1U;
    queue_request(TEST_STATION, TEST_FC_READ, 1U);
    TEST_ASSERT_TRUE(app_rtos_comm_step());
    TEST_ASSERT_EQUAL_UINT(1U, mock.calls);
    TEST_ASSERT_EQUAL_UINT32(1U, g_app_tx_dropped_responses - drops_before);
}

static void test_delay_error_does_not_spin(void)
{
    mock.delay_error = true;
    mock.refusals = 1U;
    queue_request(TEST_STATION, TEST_FC_READ, 1U);
    TEST_ASSERT_TRUE(app_rtos_comm_step());
    TEST_ASSERT_EQUAL_UINT(1U, mock.calls);
    TEST_ASSERT_EQUAL_UINT(1U, mock.delays);
    TEST_ASSERT_EQUAL_UINT32(1U, g_app_tx_dropped_responses - drops_before);
}

static void test_broadcast_never_starts_tx_or_retries(void)
{
    queue_request(0x00U, TEST_FC_WRITE, 500U);
    TEST_ASSERT_TRUE(app_rtos_comm_step());
    TEST_ASSERT_EQUAL_UINT(0U, mock.calls);
    TEST_ASSERT_EQUAL_UINT(0U, mock.delays);
    TEST_ASSERT_EQUAL_UINT(0U, mock.publications);
}

static void test_only_comm_task_can_consume_and_success_needs_no_delay(void)
{
    queue_request(TEST_STATION, TEST_FC_READ, 1U);
    mock.wrong_task = true;
    TEST_ASSERT_FALSE(app_rtos_comm_step());
    mock.wrong_task = false;
    TEST_ASSERT_TRUE(app_rtos_comm_step());
    TEST_ASSERT_EQUAL_UINT(1U, mock.calls);
    TEST_ASSERT_EQUAL_UINT(0U, mock.delays);
}

static void test_interchar_timeout_drops_candidate_before_task_comm(void)
{
    static const uint8_t partial[] = {TEST_STATION, TEST_FC_READ};

    TEST_ASSERT_EQUAL(MB_RTU_RX_OK, app_rtos_rx_append_from_isr(partial, sizeof(partial)));
    TEST_ASSERT_EQUAL(MB_RTU_RX_INTERCHAR_TIMEOUT, app_rtos_rx_interchar_gap_from_isr(751U));
    TEST_ASSERT_EQUAL(MB_RTU_RX_INTERCHAR_TIMEOUT,
                      app_rtos_rx_append_from_isr(partial, sizeof(partial)));
    TEST_ASSERT_EQUAL(MB_RTU_RX_INTERCHAR_TIMEOUT, app_rtos_rx_gap_timeout_from_isr());
    TEST_ASSERT_FALSE(app_rtos_comm_step());
    TEST_ASSERT_EQUAL_UINT(0U, mock.calls);

    queue_request(TEST_STATION, TEST_FC_READ, 1U);
    TEST_ASSERT_TRUE(app_rtos_comm_step());
    TEST_ASSERT_EQUAL_UINT(1U, mock.calls);
}

static void test_creation_failure_cannot_fall_through_to_scheduler(void)
{
    static const app_boot_fault_t expected[] = {
        APP_BOOT_SP_QUEUE, APP_BOOT_TASK_CONTROL, APP_BOOT_TASK_COMM,
        APP_BOOT_TASK_STORAGE, APP_BOOT_TASK_MONITOR
    };
    const uint8_t one_byte = 1U;
    TEST_ASSERT_EQUAL_UINT(APP_BOOT_OK, g_app_boot_fault);
    if (setjmp(boot_fault_exit) == 0) {
        (void)app_rtos_init(TEST_STATION, 3000U, true, try_tx, NULL);
        TEST_FAIL_MESSAGE("Partial init returned to the boot caller");
    }
    TEST_ASSERT_EQUAL_UINT(expected[fail_at - 1U], g_app_boot_fault);
    TEST_ASSERT_EQUAL_UINT(1U, irq_mask_calls);
    TEST_ASSERT_EQUAL_UINT(fail_at, creation_count);
    TEST_ASSERT_EQUAL_UINT16(0U, g_app_control_setpoint); /* not published */
    TEST_ASSERT_FALSE(app_rtos_notify_storage());
    TEST_ASSERT_EQUAL(MB_RTU_RX_BAD_ARGUMENT,
                      app_rtos_rx_append_from_isr(&one_byte, 1U));
    TEST_ASSERT_FALSE(app_rtos_init(TEST_STATION, 3000U, true, try_tx, NULL));
    TEST_ASSERT_EQUAL_UINT(fail_at, creation_count); /* no static slot reused */
}

int main(int argc, char **argv)
{
    UNITY_BEGIN();
    if (argc != 1) {
        if ((argc != 2) || (strlen(argv[1]) != 1U) ||
            (argv[1][0] < '1') || (argv[1][0] > '5')) return 2;
        fail_at = (unsigned)(argv[1][0] - '0');
        RUN_TEST(test_creation_failure_cannot_fall_through_to_scheduler);
        return UNITY_END();
    }
    if (!app_rtos_init(TEST_STATION, 3000U, true, try_tx, NULL)) return 1;
    RUN_TEST(test_busy_then_ready_reuses_identical_reply_and_publishes_once);
    RUN_TEST(test_permanent_refusal_is_bounded_and_readback_retains_accepted_sp);
    RUN_TEST(test_new_rx_cancels_old_reply_without_losing_next_request);
    RUN_TEST(test_rx_during_publication_prevents_stale_first_attempt);
    RUN_TEST(test_last_allowed_attempt_can_succeed_across_tick_wrap);
    RUN_TEST(test_expired_deadline_prevents_late_tx_across_tick_wrap);
    RUN_TEST(test_delay_error_does_not_spin);
    RUN_TEST(test_broadcast_never_starts_tx_or_retries);
    RUN_TEST(test_only_comm_task_can_consume_and_success_needs_no_delay);
    RUN_TEST(test_interchar_timeout_drops_candidate_before_task_comm);
    return UNITY_END();
}
