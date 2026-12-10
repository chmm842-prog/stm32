#ifndef TEST_MOCK_FREERTOS_H
#define TEST_MOCK_FREERTOS_H

#include <stdint.h>

#define configSUPPORT_STATIC_ALLOCATION 1

typedef uint32_t StackType_t;
typedef struct { uint32_t opaque[16]; } StaticTask_t;
typedef struct { uint32_t opaque[16]; } StaticQueue_t;

#endif
