#ifndef MODBUS_REGISTERS_H
#define MODBUS_REGISTERS_H

#include "modbus_rtu.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MB_SP_ADDRESS 0x0000U
#define MB_SP_MAX     10000U

typedef enum {
    MB_READ_ONLY = 0,
    MB_WRITE_UNICAST,
    MB_WRITE_UNICAST_AND_BROADCAST
} mb_write_access_t;

typedef struct {
    mb_write_access_t access;
    uint16_t minimum;
    uint16_t maximum;
} mb_register_rule_t;

/*
 * Each space is an independent contiguous window starting at a zero-based
 * protocol address. Counts are in elements, not bytes. Supply count values and
 * (if present) count permissions. A missing permission array denies all writes.
 * A zero count or missing values disables the window. No default device map.
 */
typedef struct {
    struct {
        uint16_t start;
        uint16_t count;
        bool *values;
        const mb_write_access_t *access;
    } coils;
    struct {
        uint16_t start;
        uint16_t count;
        uint16_t *values;
        const mb_register_rule_t *rules; /* Inclusive unsigned 16-bit bounds. */
    } holding;
    struct {
        uint16_t start;
        uint16_t count;
        const uint16_t *values;
    } inputs;
} mb_register_map_t;

typedef struct {
    size_t response_length;
    bool write_applied;
} mb_register_result_t;

/**
 * Initialize the W1 map with only the flow setpoint at holding address 0x0000.
 * The caller supplies a live RAM word in 0.01% units (0..10000), with no
 * implicit startup value. FC03 reads it. Set allow_write for authorized
 * unicast FC06/FC10 only. Rebuild the view when authorization changes.
 * Returns false for invalid arguments, leaving a supplied map empty.
 * Task context only. Reentrant with separate maps and RAM words.
 */
bool mb_registers_init_sp(mb_register_map_t *map, uint16_t *setpoint, bool allow_write);

/**
 * Process one complete RTU ADU (4-256 bytes) for local address 1-247.
 * FC01/03/04 read coils, holding or input words. FC05/06/10 write RAM only.
 * The caller supplies separate, non-overlapping request, response and map
 * storage. Sizes are bytes. A unicast write requires room for its 8-byte echo.
 * Broadcast writes may use NULL output and zero capacity. Zero response length
 * means do not transmit; write_applied also reports accepted broadcast writes.
 * Task context only. Reentrant with independent storage. The caller must own
 * the map exclusively throughout the call and publish changes after it returns.
 */
mb_register_result_t mb_registers_process(
    const mb_register_map_t *map,
    uint8_t local_slave_address,
    const uint8_t *request_adu,
    size_t request_length,
    uint8_t *response_adu,
    size_t response_capacity);

#ifdef __cplusplus
}
#endif

#endif
