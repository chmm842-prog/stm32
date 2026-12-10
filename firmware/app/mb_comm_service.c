#include "mb_comm_service.h"

#include <string.h>

bool mb_comm_service_init(
    mb_comm_service_t *service,
    uint8_t slave_address,
    uint16_t initial_setpoint,
    bool write_enabled,
    mb_comm_publish_sp_fn publish_setpoint,
    void *publish_context)
{
    if (service == NULL) return false;

    (void)memset(service, 0, sizeof(*service));
    if ((slave_address == MB_RTU_BROADCAST_ADDRESS) ||
        (slave_address > 247U) ||
        (initial_setpoint > MB_SP_MAX) ||
        (write_enabled && (publish_setpoint == NULL))) {
        return false;
    }

    service->slave_address = slave_address;
    service->setpoint_snapshot = initial_setpoint;
    service->write_enabled = write_enabled;
    service->publish_setpoint = publish_setpoint;
    service->publish_context = publish_context;
    service->initialized = true;
    return true;
}

bool mb_comm_service_set_write_enabled(
    mb_comm_service_t *service,
    bool write_enabled)
{
    if ((service == NULL) || !service->initialized) return false;
    if (write_enabled && (service->publish_setpoint == NULL)) return false;

    service->write_enabled = write_enabled;
    return true;
}

mb_comm_result_t mb_comm_service_process(
    mb_comm_service_t *service,
    const uint8_t *request_adu,
    size_t request_length,
    uint8_t *response_adu,
    size_t response_capacity)
{
    mb_comm_result_t result = {0U, false, false, false};
    mb_register_map_t map;
    mb_register_result_t register_result;
    uint16_t candidate_setpoint;

    if ((service == NULL) || !service->initialized || (request_adu == NULL)) {
        return result;
    }

    candidate_setpoint = service->setpoint_snapshot;
    if (!mb_registers_init_sp(&map, &candidate_setpoint, service->write_enabled)) {
        return result;
    }

    register_result = mb_registers_process(
        &map,
        service->slave_address,
        request_adu,
        request_length,
        response_adu,
        response_capacity);

    if (register_result.write_applied) {
        if (register_result.response_length == 0U) return result;

        if (candidate_setpoint != service->setpoint_snapshot) {
            if ((service->publish_setpoint == NULL) ||
                !service->publish_setpoint(service->publish_context, candidate_setpoint)) {
                result.publish_blocked = true;
                return result;
            }

            service->setpoint_snapshot = candidate_setpoint;
            result.setpoint_published = true;
        }

        result.write_accepted = true;
    }

    result.response_length = register_result.response_length;
    return result;
}

bool mb_comm_service_get_setpoint(
    const mb_comm_service_t *service,
    uint16_t *setpoint)
{
    if ((service == NULL) || !service->initialized || (setpoint == NULL)) return false;

    *setpoint = service->setpoint_snapshot;
    return true;
}
