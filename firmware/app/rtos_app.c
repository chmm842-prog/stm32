#include "rtos_app.h"

#include "FreeRTOS.h"
#include "cmsis_os2.h"
#include "main.h"
#include "mb_comm_service.h"
#include "queue.h"
#include "task.h"

#if (configSUPPORT_STATIC_ALLOCATION != 1)
#error "The application requires FreeRTOS static allocation."
#endif

#define APP_SP_QUEUE_DEPTH                 4U
#define APP_COMM_EVENT_RX_FRAME            (1UL << 0U)
#define APP_TX_MAX_ATTEMPTS                3U
#define APP_TX_RETRY_TICKS                 1U
#define APP_TX_DEADLINE_TICKS              3U
#define APP_STORAGE_EVENT_REQUEST          (1UL << 0U)
#define APP_TASK_CONTROL_STACK_WORDS       512U
#define APP_TASK_COMM_STACK_WORDS          512U
#define APP_TASK_STORAGE_STACK_WORDS       384U
#define APP_TASK_MONITOR_STACK_WORDS       256U
#define APP_CONTROL_PERIOD_MS              10U
#define APP_COMM_WAIT_TIMEOUT_MS           50U
#define APP_STORAGE_WAIT_TIMEOUT_MS        50U
#define APP_MONITOR_PERIOD_MS              100U

volatile uint32_t g_app_task_heartbeat[APP_TASK_COUNT];
volatile uint16_t g_app_control_setpoint;
volatile app_boot_fault_t g_app_boot_fault;
volatile uint32_t g_app_tx_start_rejections;
volatile uint32_t g_app_tx_dropped_responses;

/* Single ISR writer. Any newly observed RX data invalidates a delayed reply. */
static volatile uint32_t s_rx_activity;

static StaticTask_t s_task_control_cb;
static StaticTask_t s_task_comm_cb;
static StaticTask_t s_task_storage_cb;
static StaticTask_t s_task_monitor_cb;

static StackType_t s_task_control_stack[APP_TASK_CONTROL_STACK_WORDS];
static StackType_t s_task_comm_stack[APP_TASK_COMM_STACK_WORDS];
static StackType_t s_task_storage_stack[APP_TASK_STORAGE_STACK_WORDS];
static StackType_t s_task_monitor_stack[APP_TASK_MONITOR_STACK_WORDS];

static StaticQueue_t s_sp_queue_cb;
/* uint64_t provides 8-byte alignment for the static FreeRTOS queue storage. */
static uint64_t s_sp_queue_storage[
    ((APP_SP_QUEUE_DEPTH * sizeof(uint16_t)) + sizeof(uint64_t) - 1U) / sizeof(uint64_t)];

static const osMessageQueueAttr_t s_sp_queue_attr = {
    .name = "sp_queue",
    .cb_mem = &s_sp_queue_cb,
    .cb_size = sizeof(s_sp_queue_cb),
    .mq_mem = s_sp_queue_storage,
    .mq_size = sizeof(s_sp_queue_storage)
};

static const osThreadAttr_t s_task_control_attr = {
    .name = "Task_Control",
    .cb_mem = &s_task_control_cb,
    .cb_size = sizeof(s_task_control_cb),
    .stack_mem = s_task_control_stack,
    .stack_size = sizeof(s_task_control_stack),
    .priority = osPriorityHigh
};

static const osThreadAttr_t s_task_comm_attr = {
    .name = "Task_Comm",
    .cb_mem = &s_task_comm_cb,
    .cb_size = sizeof(s_task_comm_cb),
    .stack_mem = s_task_comm_stack,
    .stack_size = sizeof(s_task_comm_stack),
    .priority = osPriorityAboveNormal
};

static const osThreadAttr_t s_task_storage_attr = {
    .name = "Task_Storage",
    .cb_mem = &s_task_storage_cb,
    .cb_size = sizeof(s_task_storage_cb),
    .stack_mem = s_task_storage_stack,
    .stack_size = sizeof(s_task_storage_stack),
    .priority = osPriorityBelowNormal
};

static const osThreadAttr_t s_task_monitor_attr = {
    .name = "Task_Monitor",
    .cb_mem = &s_task_monitor_cb,
    .cb_size = sizeof(s_task_monitor_cb),
    .stack_mem = s_task_monitor_stack,
    .stack_size = sizeof(s_task_monitor_stack),
    .priority = osPriorityLow
};

static osMessageQueueId_t s_sp_queue;
static osThreadId_t s_task_comm;
static osThreadId_t s_task_storage;
static mb_rtu_rx_t s_rtu_receiver;
static mb_comm_service_t s_comm_service;
static app_rs485_tx_start_fn s_tx_start;
static void *s_tx_context;
static bool s_initialized;
static bool s_init_attempted;

static uint32_t app_ms_to_ticks(uint32_t milliseconds)
{
    const uint32_t tick_frequency = osKernelGetTickFreq();
    uint64_t ticks;

    if (tick_frequency == 0U) return 1U;

    ticks = (((uint64_t)tick_frequency * milliseconds) + 999U) / 1000U;
    if (ticks == 0U) ticks = 1U;
    if (ticks > UINT32_MAX) ticks = UINT32_MAX;
    return (uint32_t)ticks;
}

static bool app_publish_sp_to_control(void *context, uint16_t setpoint)
{
    osMessageQueueId_t queue = (osMessageQueueId_t)context;

    if (queue == NULL) return false;
    return osMessageQueuePut(queue, &setpoint, 0U, 0U) == osOK;
}

static void app_task_control(void *argument)
{
    uint32_t next_wake = osKernelGetTickCount();
    const uint32_t period_ticks = app_ms_to_ticks(APP_CONTROL_PERIOD_MS);

    (void)argument;
    for (;;) {
        uint16_t pending_setpoint;

        while (osMessageQueueGet(s_sp_queue, &pending_setpoint, NULL, 0U) == osOK) {
            g_app_control_setpoint = pending_setpoint;
        }

        g_app_task_heartbeat[APP_TASK_CONTROL]++;
        next_wake += period_ticks;
        (void)osDelayUntil(next_wake);
    }
}

/* Retry only a refused start. The adapter owns a copy after accepting it. */
static void app_start_response(const uint8_t *adu, size_t length, uint32_t rx_activity)
{
    const uint32_t start = osKernelGetTickCount();

    for (uint32_t attempt = 0U; attempt < APP_TX_MAX_ATTEMPTS; ++attempt) {
        if (attempt != 0U) {
            if ((s_rx_activity != rx_activity) ||
                (osDelay(APP_TX_RETRY_TICKS) != osOK) ||
                ((uint32_t)(osKernelGetTickCount() - start) >= APP_TX_DEADLINE_TICKS)) {
                break;
            }
        }
        if (s_rx_activity != rx_activity) break;
        if (s_tx_start(s_tx_context, adu, length)) return;
        ++g_app_tx_start_rejections;
    }
    ++g_app_tx_dropped_responses;
}

bool app_rtos_comm_step(void)
{
    uint8_t request_adu[MB_RTU_RX_CAPACITY];
    uint8_t response_adu[MB_RTU_MAX_ADU_SIZE];
    size_t request_length = 0U;
    mb_rtu_rx_status_t rx_status;
    mb_comm_result_t result;
    uint32_t rx_activity;

    if (!s_initialized || (osThreadGetId() != s_task_comm)) return false;

    /* Serialize only the bounded copy and slot release with the priority-6 ISRs. */
    taskENTER_CRITICAL();
    rx_status = mb_rtu_rx_take(&s_rtu_receiver, request_adu, sizeof(request_adu), &request_length);
    rx_activity = s_rx_activity;
    taskEXIT_CRITICAL();
    if (rx_status != MB_RTU_RX_OK) return false;

    result = mb_comm_service_process(&s_comm_service, request_adu, request_length,
                                     response_adu, sizeof(response_adu));
    if (result.response_length > 0U) {
        app_start_response(response_adu, result.response_length, rx_activity);
    }
    return true;
}

static void app_task_comm(void *argument)
{
    const uint32_t wait_ticks = app_ms_to_ticks(APP_COMM_WAIT_TIMEOUT_MS);

    (void)argument;
    for (;;) {
        (void)osThreadFlagsWait(APP_COMM_EVENT_RX_FRAME, osFlagsWaitAny, wait_ticks);
        __DMB();
        while (app_rtos_comm_step()) {
            /* Flags can coalesce. Drain all complete frames in order. */
        }
        g_app_task_heartbeat[APP_TASK_COMM]++;
    }
}

static void app_task_storage(void *argument)
{
    const uint32_t wait_ticks = app_ms_to_ticks(APP_STORAGE_WAIT_TIMEOUT_MS);

    (void)argument;
    for (;;) {
        (void)osThreadFlagsWait(APP_STORAGE_EVENT_REQUEST, osFlagsWaitAny, wait_ticks);
        g_app_task_heartbeat[APP_TASK_STORAGE]++;
    }
}

static void app_task_monitor(void *argument)
{
    uint32_t next_wake = osKernelGetTickCount();
    const uint32_t period_ticks = app_ms_to_ticks(APP_MONITOR_PERIOD_MS);

    (void)argument;
    for (;;) {
        g_app_task_heartbeat[APP_TASK_MONITOR]++;
        next_wake += period_ticks;
        (void)osDelayUntil(next_wake);
    }
}

/* No task has run: startup is single-threaded and outputs must still be safe.
 * Partial static objects remain owned by the kernel until reset; do not try
 * to delete/reuse static TCBs before this FreeRTOS port starts scheduling.
 */
static void app_boot_fail_stop(app_boot_fault_t cause)
{
    g_app_boot_fault = cause;
    __disable_irq();
    Error_Handler();
    for (;;) { /* Even a returning board hook must not start the scheduler. */ }
}

bool app_rtos_init(
    uint8_t slave_address,
    uint16_t initial_setpoint,
    bool allow_sp_write,
    app_rs485_tx_start_fn tx_start,
    void *tx_context)
{
    if (s_init_attempted ||
        (osKernelGetState() != osKernelReady) ||
        (tx_start == NULL) ||
        (slave_address == MB_RTU_BROADCAST_ADDRESS) ||
        (slave_address > 247U) ||
        (initial_setpoint > MB_SP_MAX)) {
        return false;
    }
    s_init_attempted = true;

    s_sp_queue = osMessageQueueNew(APP_SP_QUEUE_DEPTH, sizeof(uint16_t), &s_sp_queue_attr);
    if (s_sp_queue == NULL) app_boot_fail_stop(APP_BOOT_SP_QUEUE);

    mb_rtu_rx_init(&s_rtu_receiver);
    if (!mb_comm_service_init(
            &s_comm_service,
            slave_address,
            initial_setpoint,
            allow_sp_write,
            app_publish_sp_to_control,
            s_sp_queue)) {
        app_boot_fail_stop(APP_BOOT_COMM_SERVICE);
    }

    if (osThreadNew(app_task_control, NULL, &s_task_control_attr) == NULL) {
        app_boot_fail_stop(APP_BOOT_TASK_CONTROL);
    }
    s_task_comm = osThreadNew(app_task_comm, NULL, &s_task_comm_attr);
    if (s_task_comm == NULL) app_boot_fail_stop(APP_BOOT_TASK_COMM);
    s_task_storage = osThreadNew(app_task_storage, NULL, &s_task_storage_attr);
    if (s_task_storage == NULL) app_boot_fail_stop(APP_BOOT_TASK_STORAGE);
    if (osThreadNew(app_task_monitor, NULL, &s_task_monitor_attr) == NULL) {
        app_boot_fail_stop(APP_BOOT_TASK_MONITOR);
    }

    g_app_control_setpoint = initial_setpoint;
    s_tx_start = tx_start;
    s_tx_context = tx_context;

    s_initialized = true;
    return true;
}

mb_rtu_rx_status_t app_rtos_rx_append_from_isr(const uint8_t *data, size_t length)
{
    if (!s_initialized) return MB_RTU_RX_BAD_ARGUMENT;
    if ((data != NULL) && (length != 0U)) ++s_rx_activity;
    return mb_rtu_rx_append(&s_rtu_receiver, data, length);
}

mb_rtu_rx_status_t app_rtos_rx_interchar_gap_from_isr(uint32_t silence_us)
{
    if (!s_initialized) return MB_RTU_RX_BAD_ARGUMENT;
    return mb_rtu_rx_note_interchar_gap(&s_rtu_receiver, silence_us);
}

mb_rtu_rx_status_t app_rtos_rx_gap_timeout_from_isr(void)
{
    mb_rtu_rx_status_t status;

    if (!s_initialized) return MB_RTU_RX_BAD_ARGUMENT;

    status = mb_rtu_rx_on_gap_timeout(&s_rtu_receiver);
    if (status == MB_RTU_RX_FRAME_READY) {
        __DMB();
        if (s_task_comm != NULL) {
            (void)osThreadFlagsSet(s_task_comm, APP_COMM_EVENT_RX_FRAME);
        }
    }

    return status;
}

bool app_rtos_set_sp_write_enabled(bool enabled)
{
    if (!s_initialized || (osThreadGetId() != s_task_comm)) return false;
    return mb_comm_service_set_write_enabled(&s_comm_service, enabled);
}

bool app_rtos_notify_storage(void)
{
    if (!s_initialized || (s_task_storage == NULL)) return false;
    return (osThreadFlagsSet(s_task_storage, APP_STORAGE_EVENT_REQUEST) & osFlagsError) == 0U;
}
