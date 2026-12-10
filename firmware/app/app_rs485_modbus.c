#include "app_rs485_modbus.h"

#include "rtos_app.h"
#include "rs485_ll.h"
#include "rs485_ll_stm32_port.h"

bool app_rs485_modbus_init(uint8_t slave_address,
                           uint16_t initial_setpoint,
                           bool allow_sp_write)
{
    if (!rs485_ll_init(&g_rs485_ll, rs485_ll_stm32_port())) return false;

    if (!app_rtos_init(slave_address,
                       initial_setpoint,
                       allow_sp_write,
                       rs485_ll_tx_start,
                       &g_rs485_ll)) {
        return false;
    }

    return rs485_ll_start(&g_rs485_ll);
}
