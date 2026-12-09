#include "modbus_rtu.h"

#define MB_FC_READ_COILS       0x01U
#define MB_FC_READ_HOLDING     0x03U
#define MB_FC_READ_INPUT       0x04U
#define MB_FC_WRITE_COIL       0x05U
#define MB_FC_WRITE_REGISTER   0x06U
#define MB_FC_WRITE_REGISTERS  0x10U
#define MB_RTU_MAX_SLAVE_ADDRESS  247U
#define MB_RTU_MIN_ADU_SIZE       4U
#define MB_RTU_EXCEPTION_ADU_SIZE 5U
#define MB_EXCEPTION_FLAG        0x80U
#define MB_EXCEPTION_FUNCTION    0x01U
#define MB_EXCEPTION_ADDRESS     0x02U
#define MB_EXCEPTION_VALUE       0x03U
#define MB_RTU_NORMAL_READ_OVERHEAD   5U
#define MB_RTU_NORMAL_WRITE_ADU_SIZE  8U
#define MB_RTU_MAX_COIL_QUANTITY      2000U
#define MB_RTU_MAX_READ_REG_QUANTITY  125U
#define MB_RTU_MAX_WRITE_REG_QUANTITY 123U
#define MB_RTU_ADDRESS_SPACE_SIZE     65536UL

static uint16_t mb_read_u16_be(const uint8_t *data)
{
    return (uint16_t)(((uint16_t)data[0] << 8U) | (uint16_t)data[1]);
}

static void mb_write_u16_be(uint8_t *data, uint16_t value)
{
    data[0] = (uint8_t)(value >> 8U);
    data[1] = (uint8_t)(value & 0x00FFU);
}

static bool mb_function_is_write(uint8_t function_code)
{
    return (function_code == MB_FC_WRITE_COIL) ||
           (function_code == MB_FC_WRITE_REGISTER) ||
           (function_code == MB_FC_WRITE_REGISTERS);
}

static bool mb_rtu_is_unicast_address(uint8_t address)
{
    return (address != MB_RTU_BROADCAST_ADDRESS) && (address <= MB_RTU_MAX_SLAVE_ADDRESS);
}

uint16_t mb_rtu_crc16(const uint8_t *data, size_t length)
{
    uint16_t crc = 0xFFFFU;
    size_t index;
    uint8_t bit;

    if ((data == NULL) && (length != 0U)) return 0U;
    for (index = 0U; index < length; ++index) {
        crc ^= (uint16_t)data[index];
        for (bit = 0U; bit < 8U; ++bit) {
            crc = ((crc & 1U) != 0U)
                ? (uint16_t)((crc >> 1U) ^ 0xA001U)
                : (uint16_t)(crc >> 1U);
        }
    }
    return crc;
}

static bool mb_rtu_has_valid_crc(const uint8_t *adu, size_t adu_length)
{
    const size_t payload_length = adu_length - 2U;
    const uint16_t received_crc = (uint16_t)((uint16_t)adu[payload_length] |
                                        ((uint16_t)adu[payload_length + 1U] << 8U));
    return received_crc == mb_rtu_crc16(adu, payload_length);
}

mb_rtu_parse_status_t mb_rtu_parse_request(
    const uint8_t *adu, size_t adu_length, uint8_t local_slave_address,
    uint16_t register_start, uint16_t register_count, mb_rtu_request_t *request)
{
    uint32_t end_address;
    uint8_t function_code, byte_count = 0U;
    uint16_t start_address, quantity = 1U, write_value = 0U;
    const uint8_t *write_data = NULL;
    bool broadcast;

    if ((adu == NULL) || (request == NULL) || !mb_rtu_is_unicast_address(local_slave_address)) {
        return MB_RTU_PARSE_BAD_ARGUMENT;
    }
    if ((adu_length < MB_RTU_MIN_ADU_SIZE) || (adu_length > MB_RTU_MAX_ADU_SIZE)) {
        return MB_RTU_PARSE_BAD_LENGTH;
    }
    if (!mb_rtu_has_valid_crc(adu, adu_length)) return MB_RTU_PARSE_BAD_CRC;

    broadcast = (adu[0] == MB_RTU_BROADCAST_ADDRESS);
    if (!broadcast && (adu[0] != local_slave_address)) return MB_RTU_PARSE_IGNORE;

    function_code = adu[1];
    if ((function_code == MB_FC_READ_COILS) ||
        (function_code == MB_FC_READ_HOLDING) ||
        (function_code == MB_FC_READ_INPUT)) {
        if (adu_length != 8U) return MB_RTU_PARSE_BAD_LENGTH;
        start_address = mb_read_u16_be(&adu[2]);
        quantity = mb_read_u16_be(&adu[4]);
        if (function_code == MB_FC_READ_COILS) {
            if ((quantity == 0U) || (quantity > 2000U)) return MB_RTU_PARSE_BAD_QUANTITY;
        } else if ((quantity == 0U) || (quantity > 125U)) {
            return MB_RTU_PARSE_BAD_QUANTITY;
        }
    } else if ((function_code == MB_FC_WRITE_COIL) ||
               (function_code == MB_FC_WRITE_REGISTER)) {
        if (adu_length != 8U) return MB_RTU_PARSE_BAD_LENGTH;
        start_address = mb_read_u16_be(&adu[2]);
        write_value = mb_read_u16_be(&adu[4]);
        if ((function_code == MB_FC_WRITE_COIL) &&
            (write_value != 0x0000U) && (write_value != 0xFF00U)) {
            return MB_RTU_PARSE_BAD_VALUE;
        }
    } else if (function_code == MB_FC_WRITE_REGISTERS) {
        if (adu_length < 9U) return MB_RTU_PARSE_BAD_LENGTH;
        start_address = mb_read_u16_be(&adu[2]);
        quantity = mb_read_u16_be(&adu[4]);
        byte_count = adu[6];
        if ((quantity == 0U) || (quantity > 123U)) return MB_RTU_PARSE_BAD_QUANTITY;
        if (byte_count != (uint8_t)(quantity * 2U)) return MB_RTU_PARSE_BAD_VALUE;
        if (adu_length != (size_t)byte_count + 9U) return MB_RTU_PARSE_BAD_LENGTH;
        write_data = &adu[7];
    } else {
        return MB_RTU_PARSE_BAD_FUNCTION;
    }

    if (broadcast && !mb_function_is_write(function_code)) return MB_RTU_PARSE_BAD_BROADCAST;

    end_address = (uint32_t)start_address + (uint32_t)quantity;
    if (end_address > 65536UL) return MB_RTU_PARSE_ADDRESS_OVERFLOW;

    /* Register and coil maps are separate; only check the register map here. */
    if ((register_count != 0U) &&
        (function_code != MB_FC_READ_COILS) &&
        (function_code != MB_FC_WRITE_COIL) &&
        ((start_address < register_start) ||
         (end_address > ((uint32_t)register_start + register_count)))) {
        return MB_RTU_PARSE_BAD_ADDRESS;
    }

    request->slave_address = adu[0];
    request->function_code = function_code;
    request->start_address = start_address;
    request->quantity = quantity;
    request->write_value = write_value;
    request->write_data = write_data;
    request->write_byte_count = byte_count;
    request->is_broadcast = broadcast;
    return MB_RTU_PARSE_OK;
}

size_t mb_rtu_build_exception_response(
    const uint8_t *request_adu, size_t request_length, uint8_t local_slave_address,
    mb_rtu_parse_status_t status, uint8_t *response_adu, size_t response_capacity)
{
    uint8_t exception_code;
    uint16_t crc;

    if ((request_adu == NULL) ||
        (request_length < MB_RTU_MIN_ADU_SIZE) || (request_length > MB_RTU_MAX_ADU_SIZE) ||
        !mb_rtu_is_unicast_address(local_slave_address) ||
        (request_adu[0] != local_slave_address)) {
        return 0U;
    }

    switch (status) {
    case MB_RTU_PARSE_BAD_FUNCTION:
        exception_code = MB_EXCEPTION_FUNCTION;
        break;
    case MB_RTU_PARSE_BAD_ADDRESS:
    case MB_RTU_PARSE_ADDRESS_OVERFLOW:
        exception_code = MB_EXCEPTION_ADDRESS;
        break;
    case MB_RTU_PARSE_BAD_LENGTH:
    case MB_RTU_PARSE_BAD_VALUE:
    case MB_RTU_PARSE_BAD_QUANTITY:
        exception_code = MB_EXCEPTION_VALUE;
        break;
    default:
        return 0U;
    }

    if ((response_adu == NULL) || (response_capacity < MB_RTU_EXCEPTION_ADU_SIZE) ||
        !mb_rtu_has_valid_crc(request_adu, request_length)) {
        return 0U;
    }

    response_adu[0] = request_adu[0];
    response_adu[1] = (uint8_t)(request_adu[1] | MB_EXCEPTION_FLAG);
    response_adu[2] = exception_code;
    crc = mb_rtu_crc16(response_adu, MB_RTU_EXCEPTION_ADU_SIZE - 2U);
    response_adu[3] = (uint8_t)(crc & 0xFFU);
    response_adu[4] = (uint8_t)(crc >> 8U);
    return MB_RTU_EXCEPTION_ADU_SIZE;
}

size_t mb_rtu_build_response(
    const mb_rtu_request_t *request,
    const mb_rtu_response_data_t *response_data,
    uint8_t *response_adu,
    size_t response_capacity)
{
    size_t byte_count = 0U;
    size_t response_length;
    uint32_t end_address;
    uint16_t crc;
    size_t index;

    if ((request == NULL) || (response_adu == NULL) || request->is_broadcast ||
        !mb_rtu_is_unicast_address(request->slave_address)) {
        return 0U;
    }

    switch (request->function_code) {
    case MB_FC_READ_COILS:
        if ((request->quantity == 0U) || (request->quantity > MB_RTU_MAX_COIL_QUANTITY) ||
            (response_data == NULL) || (response_data->coil_bits == NULL)) {
            return 0U;
        }
        byte_count = ((size_t)request->quantity + 7U) / 8U;
        if (response_data->coil_data_length < byte_count) return 0U;
        response_length = byte_count + MB_RTU_NORMAL_READ_OVERHEAD;
        break;

    case MB_FC_READ_HOLDING:
    case MB_FC_READ_INPUT:
        if ((request->quantity == 0U) || (request->quantity > MB_RTU_MAX_READ_REG_QUANTITY) ||
            (response_data == NULL) || (response_data->register_values == NULL) ||
            (response_data->register_value_count < request->quantity)) {
            return 0U;
        }
        byte_count = (size_t)request->quantity * 2U;
        response_length = byte_count + MB_RTU_NORMAL_READ_OVERHEAD;
        break;

    case MB_FC_WRITE_COIL:
        if ((request->quantity != 1U) ||
            ((request->write_value != 0x0000U) && (request->write_value != 0xFF00U))) {
            return 0U;
        }
        response_length = MB_RTU_NORMAL_WRITE_ADU_SIZE;
        break;

    case MB_FC_WRITE_REGISTER:
        if (request->quantity != 1U) return 0U;
        response_length = MB_RTU_NORMAL_WRITE_ADU_SIZE;
        break;

    case MB_FC_WRITE_REGISTERS:
        if ((request->quantity == 0U) || (request->quantity > MB_RTU_MAX_WRITE_REG_QUANTITY) ||
            (request->write_data == NULL) ||
            (request->write_byte_count != (uint8_t)(request->quantity * 2U))) {
            return 0U;
        }
        response_length = MB_RTU_NORMAL_WRITE_ADU_SIZE;
        break;

    default:
        return 0U;
    }

    if ((request->function_code == MB_FC_READ_COILS) ||
        (request->function_code == MB_FC_READ_HOLDING) ||
        (request->function_code == MB_FC_READ_INPUT) ||
        (request->function_code == MB_FC_WRITE_REGISTERS)) {
        end_address = (uint32_t)request->start_address + (uint32_t)request->quantity;
        if (end_address > MB_RTU_ADDRESS_SPACE_SIZE) return 0U;
    }
    if (response_capacity < response_length) return 0U;

    response_adu[0] = request->slave_address;
    response_adu[1] = request->function_code;

    switch (request->function_code) {
    case MB_FC_READ_COILS:
        response_adu[2] = (uint8_t)byte_count;
        for (index = 0U; index < byte_count; ++index) {
            response_adu[3U + index] = response_data->coil_bits[index];
        }
        if ((request->quantity % 8U) != 0U) {
            const uint8_t valid_bits = (uint8_t)(request->quantity % 8U);
            const uint8_t valid_mask = (uint8_t)((1U << valid_bits) - 1U);
            response_adu[2U + byte_count] &= valid_mask;
        }
        break;

    case MB_FC_READ_HOLDING:
    case MB_FC_READ_INPUT:
        response_adu[2] = (uint8_t)byte_count;
        for (index = 0U; index < request->quantity; ++index) {
            mb_write_u16_be(&response_adu[3U + (index * 2U)], response_data->register_values[index]);
        }
        break;

    case MB_FC_WRITE_COIL:
    case MB_FC_WRITE_REGISTER:
        mb_write_u16_be(&response_adu[2], request->start_address);
        mb_write_u16_be(&response_adu[4], request->write_value);
        break;

    case MB_FC_WRITE_REGISTERS:
        mb_write_u16_be(&response_adu[2], request->start_address);
        mb_write_u16_be(&response_adu[4], request->quantity);
        break;

    default:
        return 0U;
    }

    crc = mb_rtu_crc16(response_adu, response_length - 2U);
    response_adu[response_length - 2U] = (uint8_t)(crc & 0x00FFU);
    response_adu[response_length - 1U] = (uint8_t)(crc >> 8U);
    return response_length;
}
