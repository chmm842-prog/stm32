#ifndef RS485_LL_STM32_PORT_H
#define RS485_LL_STM32_PORT_H

#include "rs485_ll_port.h"

#ifdef __cplusplus
extern "C" {
#endif

/* STM32F407VET6 / USART2 PA2-PA3 / DMA1 Stream5-6 / TIM3 / PD7. */
const rs485_ll_port_t *rs485_ll_stm32_port(void);

#ifdef __cplusplus
}
#endif

#endif
