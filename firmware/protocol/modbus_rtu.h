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
#define MB_RTU_NORMAL_WRITE_ADU_SIZE  8U
#define MB_RTU_MAX_COIL_QUANTITY      2000U

#define MB_FC_READ_COILS       0x01U
#define MB_FC_READ_HOLDING     0x03U
#define MB_FC_READ_INPUT       0x04U
#define MB_FC_WRITE_COIL       0x05U
#define MB_FC_WRITE_REGISTER   0x06U
#define MB_FC_WRITE_REGISTERS  0x10U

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
    MB_RTU_PARSE_BAD_BROADCAST,
    MB_RTU_PARSE_BAD_ADDRESS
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

typedef struct {
    const uint8_t *coil_bits;
    size_t coil_data_length;
    const uint16_t *register_values;
    size_t register_value_count;
} mb_rtu_response_data_t;

/**
 * Calculate Modbus RTU CRC-16 (initial value 0xFFFF, reflected polynomial 0xA001).
 * Length is in bytes. A null data pointer is valid only for an empty input.
 * Returns the numeric CRC; wire order is low byte followed by high byte.
 * Reentrant and ISR-callable with a stable, readable input buffer.
 */
uint16_t mb_rtu_crc16(const uint8_t *data, size_t length);

/**
 * Parse and validate one complete Modbus RTU request ADU.
 * Supported functions: 0x01, 0x03, 0x04, 0x05, 0x06 and 0x10.
 * The caller supplies the local slave address (1-247) and the implemented register
 * interval [register_start, register_start + register_count). A zero count
 * disables map-range checking. The interval does not apply to coils.
 * Length is in bytes. On success, write_data (FC10) borrows storage from adu.
 * On failure, request is unchanged. No register access or transmission.
 * Reentrant with stable input and separate output; call from task context.
 */
mb_rtu_parse_status_t mb_rtu_parse_request(
    const uint8_t *adu,
    size_t adu_length,
    uint8_t local_slave_address,
    uint16_t register_start,
    uint16_t register_count,
    mb_rtu_request_t *request);

/**
 * Build a five-byte RTU exception ADU for a parse or access error on this ADU.
 * Lengths and capacity are in bytes. The local slave address must be 1-247.
 * Only a CRC-valid request addressed to this slave can generate a reply.
 * The broadcast address is checked in the ADU, including on parse failure.
 * Returns zero without writing when there is no reply or insufficient space.
 * Reentrant with stable input and separate output; call from task context.
 */
size_t mb_rtu_build_exception_response(
    const uint8_t *request_adu,
    size_t request_length,
    uint8_t local_slave_address,
    mb_rtu_parse_status_t status,
    uint8_t *response_adu,
    size_t response_capacity);

/**
 * Build a normal Modbus RTU response for a successfully parsed and executed request.
 * FC01 uses LSB-first packed coil_bits; FC03/FC04 use register_values converted
 * to 16-bit big-endian wire order. FC05/FC06/FC10 echo the successful write request.
 * For write functions, call only after the application has validated and applied the
 * write. Broadcast requests never produce a response. Read-data buffers and the
 * response buffer must not overlap. Lengths/counts are in bytes or elements as named.
 * Returns the response ADU length, or zero on invalid input/insufficient capacity;
 * the response buffer remains unchanged on failure. No register access or transmission.
 * Reentrant with stable inputs and separate output; call from task context.
 */
size_t mb_rtu_build_response(
    const mb_rtu_request_t *request,
    const mb_rtu_response_data_t *response_data,
    uint8_t *response_adu,
    size_t response_capacity);

#ifdef __cplusplus
}
#endif

#endif
