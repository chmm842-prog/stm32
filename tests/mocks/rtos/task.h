#ifndef TEST_MOCK_TASK_H
#define TEST_MOCK_TASK_H

/* Syntax-only mock: the host does not emulate interrupt masking. */
#define taskENTER_CRITICAL() ((void)0)
#define taskEXIT_CRITICAL() ((void)0)

#endif
