#ifndef TEST_MOCK_CMSIS_OS2_H
#define TEST_MOCK_CMSIS_OS2_H

#include <stdint.h>

typedef void *osThreadId_t;
typedef void *osMessageQueueId_t;

typedef enum {
    osOK = 0,
    osError = -1
} osStatus_t;

typedef enum {
    osPriorityLow = 8,
    osPriorityBelowNormal = 16,
    osPriorityAboveNormal = 32,
    osPriorityHigh = 40
} osPriority_t;

typedef enum {
    osKernelInactive = 0,
    osKernelReady = 1,
    osKernelRunning = 2
} osKernelState_t;

typedef struct {
    const char *name;
    uint32_t attr_bits;
    void *cb_mem;
    uint32_t cb_size;
    void *mq_mem;
    uint32_t mq_size;
} osMessageQueueAttr_t;

typedef struct {
    const char *name;
    uint32_t attr_bits;
    void *cb_mem;
    uint32_t cb_size;
    void *stack_mem;
    uint32_t stack_size;
    osPriority_t priority;
    uint32_t tz_module;
    uint32_t reserved;
} osThreadAttr_t;

#define osFlagsWaitAny 0U
#define osFlagsError 0x80000000UL

osKernelState_t osKernelGetState(void);
uint32_t osKernelGetTickFreq(void);
uint32_t osKernelGetTickCount(void);
osStatus_t osDelay(uint32_t ticks);
osStatus_t osDelayUntil(uint32_t ticks);

osMessageQueueId_t osMessageQueueNew(
    uint32_t message_count,
    uint32_t message_size,
    const osMessageQueueAttr_t *attributes);
osStatus_t osMessageQueuePut(
    osMessageQueueId_t queue,
    const void *message,
    uint8_t message_priority,
    uint32_t timeout);
osStatus_t osMessageQueueGet(
    osMessageQueueId_t queue,
    void *message,
    uint8_t *message_priority,
    uint32_t timeout);

osThreadId_t osThreadNew(
    void (*thread_function)(void *argument),
    void *argument,
    const osThreadAttr_t *attributes);
osThreadId_t osThreadGetId(void);
uint32_t osThreadFlagsWait(uint32_t flags, uint32_t options, uint32_t timeout);
uint32_t osThreadFlagsSet(osThreadId_t thread, uint32_t flags);

#endif
