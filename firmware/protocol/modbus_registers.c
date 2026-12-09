#include "modbus_registers.h"

#define MB_BITS_PER_BYTE 8U
#define MB_COIL_BYTES ((MB_RTU_MAX_COIL_QUANTITY + MB_BITS_PER_BYTE - 1U) / MB_BITS_PER_BYTE)
#define MB_COIL_ON 0xFF00U

bool mb_registers_init_sp(mb_register_map_t *map, uint16_t *setpoint, bool allow_write)
{
    static const mb_register_rule_t sp_rule = {MB_WRITE_UNICAST, 0U, MB_SP_MAX};

    if (map == NULL) return false;
    *map = (mb_register_map_t){0};
    if ((setpoint == NULL) || (*setpoint > MB_SP_MAX)) return false;
    map->holding.start = MB_SP_ADDRESS;
    map->holding.count = 1U;
    map->holding.values = setpoint;
    map->holding.rules = allow_write ? &sp_rule : NULL;
    return true;
}

/* The parser has checked the protocol address space, not the device window. */
static bool mb_window_offset(const mb_rtu_request_t *request, uint16_t start,
                             uint16_t count, size_t *offset)
{
    if (request->start_address < start) return false;
    *offset = (size_t)(request->start_address - start);
    return (*offset < count) && (request->quantity <= count - *offset);
}

static bool mb_can_write(mb_write_access_t access, bool broadcast)
{
    return (access == MB_WRITE_UNICAST_AND_BROADCAST) ||
           ((access == MB_WRITE_UNICAST) && !broadcast);
}

static uint16_t mb_requested_word(const mb_rtu_request_t *request, size_t index)
{
    if (request->function_code == MB_FC_WRITE_REGISTER) return request->write_value;
    /* FC10 payload length and byte count were validated by the parser. */
    const uint8_t *word = &request->write_data[index * 2U];
    return (uint16_t)(((uint16_t)word[0] << 8U) | word[1]);
}

static mb_rtu_parse_status_t mb_access(
    const mb_register_map_t *map, const mb_rtu_request_t *request,
    mb_rtu_response_data_t *data, uint8_t *bits, bool can_acknowledge,
    bool *write_applied)
{
    size_t offset;
    size_t index;

    switch (request->function_code) {
    case MB_FC_READ_COILS:
    case MB_FC_WRITE_COIL:
        if ((map->coils.values == NULL) ||
            !mb_window_offset(request, map->coils.start, map->coils.count, &offset)) {
            return MB_RTU_PARSE_BAD_ADDRESS;
        }
        if (request->function_code == MB_FC_READ_COILS) {
            for (index = 0U; index < request->quantity; ++index) {
                if (map->coils.values[offset + index]) {
                    bits[index / MB_BITS_PER_BYTE] |= (uint8_t)(1U << (index % MB_BITS_PER_BYTE));
                }
            }
            data->coil_bits = bits;
            data->coil_data_length = (request->quantity + MB_BITS_PER_BYTE - 1U) / MB_BITS_PER_BYTE;
            return MB_RTU_PARSE_OK;
        }
        if ((map->coils.access == NULL) ||
            !mb_can_write(map->coils.access[offset], request->is_broadcast)) {
            return MB_RTU_PARSE_BAD_ADDRESS;
        }
        if (!can_acknowledge) return MB_RTU_PARSE_BAD_ARGUMENT;
        map->coils.values[offset] = (request->write_value == MB_COIL_ON);
        *write_applied = true;
        return MB_RTU_PARSE_OK;

    case MB_FC_READ_INPUT:
        if ((map->inputs.values == NULL) ||
            !mb_window_offset(request, map->inputs.start, map->inputs.count, &offset)) {
            return MB_RTU_PARSE_BAD_ADDRESS;
        }
        data->register_values = &map->inputs.values[offset];
        data->register_value_count = request->quantity;
        return MB_RTU_PARSE_OK;

    case MB_FC_READ_HOLDING:
    case MB_FC_WRITE_REGISTER:
    case MB_FC_WRITE_REGISTERS:
        if ((map->holding.values == NULL) ||
            !mb_window_offset(request, map->holding.start, map->holding.count, &offset)) {
            return MB_RTU_PARSE_BAD_ADDRESS;
        }
        if (request->function_code == MB_FC_READ_HOLDING) {
            data->register_values = &map->holding.values[offset];
            data->register_value_count = request->quantity;
            return MB_RTU_PARSE_OK;
        }
        if (map->holding.rules == NULL) return MB_RTU_PARSE_BAD_ADDRESS;
        /* Check every destination and value before changing the first word. */
        for (index = 0U; index < request->quantity; ++index) {
            const mb_register_rule_t *rule = &map->holding.rules[offset + index];
            const uint16_t value = mb_requested_word(request, index);
            if (!mb_can_write(rule->access, request->is_broadcast)) return MB_RTU_PARSE_BAD_ADDRESS;
            if ((value < rule->minimum) || (value > rule->maximum)) return MB_RTU_PARSE_BAD_VALUE;
        }
        if (!can_acknowledge) return MB_RTU_PARSE_BAD_ARGUMENT;
        for (index = 0U; index < request->quantity; ++index) {
            map->holding.values[offset + index] = mb_requested_word(request, index);
        }
        *write_applied = true;
        return MB_RTU_PARSE_OK;

    default:
        return MB_RTU_PARSE_BAD_FUNCTION;
    }
}

mb_register_result_t mb_registers_process(
    const mb_register_map_t *map, uint8_t local_slave_address,
    const uint8_t *request_adu, size_t request_length,
    uint8_t *response_adu, size_t response_capacity)
{
    mb_register_result_t result = {0U, false};
    mb_rtu_request_t request;
    mb_rtu_response_data_t data = {0};
    uint8_t bits[MB_COIL_BYTES] = {0U};
    mb_rtu_parse_status_t status;

    if (map == NULL) return result;
    /* Each function selects its own map. Disable the parser's common interval. */
    status = mb_rtu_parse_request(request_adu, request_length, local_slave_address,
                                  0U, 0U, &request);
    if (status == MB_RTU_PARSE_OK) {
        const bool can_acknowledge = request.is_broadcast ||
            ((response_adu != NULL) && (response_capacity >= MB_RTU_NORMAL_WRITE_ADU_SIZE));
        status = mb_access(map, &request, &data, bits, can_acknowledge, &result.write_applied);
    }

    /* A parse failure leaves request uninitialized. Gate both replies on the wire address. */
    if ((request_adu == NULL) || (request_length == 0U) ||
        (request_adu[0] == MB_RTU_BROADCAST_ADDRESS)) return result;
    if (status == MB_RTU_PARSE_OK) {
        result.response_length = mb_rtu_build_response(&request, &data, response_adu, response_capacity);
    } else {
        result.response_length = mb_rtu_build_exception_response(
            request_adu, request_length, local_slave_address, status, response_adu, response_capacity);
    }
    return result;
}
