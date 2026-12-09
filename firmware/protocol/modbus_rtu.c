#include "modbus_rtu.h"

#define MB_FC_READ_COILS       0x01U
#define MB_FC_READ_HOLDING     0x03U
#define MB_FC_READ_INPUT       0x04U
#define MB_FC_WRITE_COIL       0x05U
#define MB_FC_WRITE_REGISTER   0x06U
#define MB_FC_WRITE_REGISTERS  0x10U

static uint16_t mb_read_u16_be(const uint8_t *data)
{
    return (uint16_t)(((uint16_t)data[0] << 8U) | (uint16_t)data[1]);
}

static bool mb_function_is_write(uint8_t function_code)
{
    return (function_code == MB_FC_WRITE_COIL) ||
           (function_code == MB_FC_WRITE_REGISTER) ||
           (function_code == MB_FC_WRITE_REGISTERS);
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

mb_rtu_parse_status_t mb_rtu_parse_request(
    const uint8_t *adu, size_t adu_length, uint8_t local_slave_address,
    uint16_t register_start, uint16_t register_count, mb_rtu_request_t *request)
{
    uint16_t received_crc, calculated_crc;
    uint32_t end_address;
    uint8_t function_code, byte_count = 0U;
    uint16_t start_address, quantity = 1U, write_value = 0U;
    const uint8_t *write_data = NULL;
    bool broadcast;

    if ((adu == NULL) || (request == NULL) ||
        (local_slave_address == MB_RTU_BROADCAST_ADDRESS)) {
        return MB_RTU_PARSE_BAD_ARGUMENT;
    }
    if ((adu_length < 4U) || (adu_length > MB_RTU_MAX_ADU_SIZE)) {
        return MB_RTU_PARSE_BAD_LENGTH;
    }

    received_crc = (uint16_t)((uint16_t)adu[adu_length - 2U] |
                    ((uint16_t)adu[adu_length - 1U] << 8U));
    calculated_crc = mb_rtu_crc16(adu, adu_length - 2U);
    if (received_crc != calculated_crc) return MB_RTU_PARSE_BAD_CRC;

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
        return MB_RTU_PARSE_BAD_VALUE;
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
