#ifndef MODBUS_RTU_H
#define MODBUS_RTU_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MB_RTU_MAX_ADU_SIZE       256U
#define MB_RTU_BROADCAST_ADDRESS  0U

typedef enum {
    MB_RTU_PARSE_OK = 0,
    MB_RTU_PARSE_IGNORE,
    MB_RTU_PARSE_BAD_ARGUMENT,
    MB_RTU_PARSE_BAD_LENGTH,
    MB_RTU_PARSE_BAD_CRC,
    MB_RTU_PARSE_BAD_FUNCTION,
    MB_RTU_PARSE_BAD_VALUE,
    MB_RTU_PARSE_BAD_QUANTITY,
    MB_RTU_PARSE_ADDRESS_OVERFLOW,
    MB_RTU_PARSE_BAD_BROADCAST
} mb_rtu_parse_status_t;

typedef struct {
    uint8_t slave_address;
    uint8_t function_code;
    uint16_t start_address;
    uint16_t quantity;
    uint16_t write_value;
    const uint8_t *write_data;
    uint8_t write_byte_count;
    bool is_broadcast;
} mb_rtu_request_t;

/**
 * Calculate Modbus RTU CRC-16 (initial value 0xFFFF, reflected polynomial 0xA001).
 * Returns the numeric CRC; wire order is low byte followed by high byte.
 */
uint16_t mb_rtu_crc16(const uint8_t *data, size_t length);

/**
 * Parse and validate one complete Modbus RTU request ADU.
 * Supported functions: 0x01, 0x03, 0x04, 0x05, 0x06 and 0x10.
 * The caller supplies the local slave address and the implemented register
 * interval [register_start, register_start + register_count). A zero count
 * disables map-range checking. Does not perform register access or reply.
 * Safe for task or host-test context; no global state and no allocation.
 */
mb_rtu_parse_status_t mb_rtu_parse_request(
    const uint8_t *adu,
    size_t adu_length,
    uint8_t local_slave_address,
    uint16_t register_start,
    uint16_t register_count,
    mb_rtu_request_t *request);

#ifdef __cplusplus
}
#endif

#endif
