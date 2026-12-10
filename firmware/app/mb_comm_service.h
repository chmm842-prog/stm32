#ifndef MB_COMM_SERVICE_H
#define MB_COMM_SERVICE_H

#include "modbus_registers.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The callback is the Task_Comm-to-Task_Control publication boundary.
 * A FreeRTOS adapter should implement it with a non-blocking static-queue send
 * (for example, xQueueSend(queue, &setpoint, 0U)). Return true only if the
 * command was accepted by the queue. This callback runs in Task_Comm context,
 * never in an ISR, and must not block.
 */
typedef bool (*mb_comm_publish_sp_fn)(void *context, uint16_t setpoint);

typedef struct {
    uint8_t slave_address;
    uint16_t setpoint_snapshot;
    bool write_enabled;
    bool initialized;
    mb_comm_publish_sp_fn publish_setpoint;
    void *publish_context;
} mb_comm_service_t;

typedef struct {
    size_t response_length;
    bool write_accepted;
    bool setpoint_published;
    bool publish_blocked;
} mb_comm_result_t;

/*
 * Initialize the Task_Comm-owned Modbus service.
 * Slave address is 1..247; initial setpoint is 0..10000 in 0.01% units.
 * A publication callback is required when writes are enabled. No startup
 * setpoint is inferred or persisted. Task context only; not thread-safe.
 */
bool mb_comm_service_init(
    mb_comm_service_t *service,
    uint8_t slave_address,
    uint16_t initial_setpoint,
    bool write_enabled,
    mb_comm_publish_sp_fn publish_setpoint,
    void *publish_context);

/*
 * Change application-authorized SP write permission.
 * Enabling writes requires a valid publication callback. Task_Comm context
 * only; no FreeRTOS API is called by this portable module.
 */
bool mb_comm_service_set_write_enabled(
    mb_comm_service_t *service,
    bool write_enabled);

/*
 * Process one complete Modbus RTU ADU and prepare its response.
 * The service owns its SP snapshot exclusively; request/response buffers must
 * not overlap. Sizes are bytes. A changed SP is committed to the service only
 * after the publication callback accepts it. If publication is blocked, the
 * request is not acknowledged (response_length is zero) and the old SP remains.
 * An unchanged accepted SP is acknowledged without publishing a duplicate.
 * Broadcast SP writes remain silent and are not applied.
 * Task_Comm context only; not reentrant or ISR-callable.
 */
mb_comm_result_t mb_comm_service_process(
    mb_comm_service_t *service,
    const uint8_t *request_adu,
    size_t request_length,
    uint8_t *response_adu,
    size_t response_capacity);

/*
 * Read the Task_Comm-owned SP snapshot in 0.01% units.
 * Returns false for an uninitialized service or null output pointer.
 * Task_Comm context only; not thread-safe.
 */
bool mb_comm_service_get_setpoint(
    const mb_comm_service_t *service,
    uint16_t *setpoint);

#ifdef __cplusplus
}
#endif

#endif
