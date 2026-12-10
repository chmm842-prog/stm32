#ifndef APP_RS485_MODBUS_H
#define APP_RS485_MODBUS_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Initialize the STM32F4 RS485 driver, Task_Comm / Task_Control services and
 * start RX DMA. Call after MX_GPIO_Init(), MX_DMA_Init(), MX_USART2_UART_Init(),
 * MX_TIM3_Init() and osKernelInitialize(), but before osKernelStart(). Keep the
 * master silent until the scheduler is running. On false, keep DE low and do
 * not start the scheduler.
 */
bool app_rs485_modbus_init(uint8_t slave_address,
                           uint16_t initial_setpoint,
                           bool allow_sp_write);

#ifdef __cplusplus
}
#endif

#endif
