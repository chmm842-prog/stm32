#include "unity.h"
#include "mb_comm_service.h"

#include <string.h>

#define TEST_SLAVE_ADDRESS 0x01U
#define TEST_INITIAL_SP 3000U

typedef struct {
    bool accept;
    uint16_t last_setpoint;
    size_t calls;
} queue_mock_t;

static mb_comm_service_t service;
static queue_mock_t queue_mock;
static uint8_t response[MB_RTU_MAX_ADU_SIZE];

static bool mock_publish_setpoint(void *context, uint16_t setpoint)
{
    queue_mock_t *mock = (queue_mock_t *)context;

    if (mock == NULL) return false;
    mock->calls++;
    if (!mock->accept) return false;
    mock->last_setpoint = setpoint;
    return true;
}

void setUp(void)
{
    queue_mock.accept = true;
    queue_mock.last_setpoint = 0U;
    queue_mock.calls = 0U;
    (void)memset(response, 0xA5, sizeof(response));
    TEST_ASSERT_TRUE(mb_comm_service_init(
        &service, TEST_SLAVE_ADDRESS, TEST_INITIAL_SP, true,
        mock_publish_setpoint, &queue_mock));
}

void tearDown(void) { }

static size_t make_adu(uint8_t *adu, const uint8_t *payload, size_t payload_length)
{
    const uint16_t crc = mb_rtu_crc16(payload, payload_length);

    (void)memcpy(adu, payload, payload_length);
    adu[payload_length] = (uint8_t)(crc & 0x00FFU);
    adu[payload_length + 1U] = (uint8_t)(crc >> 8U);
    return payload_length + 2U;
}

static mb_comm_result_t process_payload(
    const uint8_t *payload,
    size_t payload_length,
    size_t response_capacity)
{
    uint8_t request[MB_RTU_MAX_ADU_SIZE];
    const size_t request_length = make_adu(request, payload, payload_length);

    return mb_comm_service_process(
        &service, request, request_length, response, response_capacity);
}

static void assert_response(const mb_comm_result_t *result, const uint8_t *payload,
                            size_t payload_length)
{
    uint8_t expected[MB_RTU_MAX_ADU_SIZE];
    const size_t expected_length = make_adu(expected, payload, payload_length);

    TEST_ASSERT_EQUAL_UINT(expected_length, result->response_length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, response, expected_length);
}

void test_comm_service_reads_application_supplied_startup_sp(void)
{
    static const uint8_t read[] = {TEST_SLAVE_ADDRESS, MB_FC_READ_HOLDING, 0x00U, 0x00U, 0x00U, 0x01U};
    static const uint8_t expected[] = {TEST_SLAVE_ADDRESS, MB_FC_READ_HOLDING, 0x02U, 0x0BU, 0xB8U};
    mb_comm_result_t result;
    uint16_t setpoint = 0U;

    result = process_payload(read, sizeof(read), sizeof(response));
    assert_response(&result, expected, sizeof(expected));
    TEST_ASSERT_FALSE(result.write_accepted);
    TEST_ASSERT_TRUE(mb_comm_service_get_setpoint(&service, &setpoint));
    TEST_ASSERT_EQUAL_UINT16(TEST_INITIAL_SP, setpoint);
    TEST_ASSERT_EQUAL_UINT(0U, queue_mock.calls);
}

void test_comm_service_publishes_fc06_before_acknowledging_write(void)
{
    static const uint8_t write[] = {TEST_SLAVE_ADDRESS, MB_FC_WRITE_REGISTER, 0x00U, 0x00U, 0x17U, 0x70U};
    mb_comm_result_t result;
    uint16_t setpoint = 0U;

    result = process_payload(write, sizeof(write), sizeof(response));
    assert_response(&result, write, sizeof(write));
    TEST_ASSERT_TRUE(result.write_accepted);
    TEST_ASSERT_TRUE(result.setpoint_published);
    TEST_ASSERT_FALSE(result.publish_blocked);
    TEST_ASSERT_EQUAL_UINT16(6000U, queue_mock.last_setpoint);
    TEST_ASSERT_EQUAL_UINT(1U, queue_mock.calls);
    TEST_ASSERT_TRUE(mb_comm_service_get_setpoint(&service, &setpoint));
    TEST_ASSERT_EQUAL_UINT16(6000U, setpoint);
}

void test_comm_service_publishes_fc10_single_sp_word(void)
{
    static const uint8_t write[] = {
        TEST_SLAVE_ADDRESS, MB_FC_WRITE_REGISTERS, 0x00U, 0x00U, 0x00U, 0x01U, 0x02U, 0x1DU, 0x4CU
    };
    static const uint8_t expected[] = {
        TEST_SLAVE_ADDRESS, MB_FC_WRITE_REGISTERS, 0x00U, 0x00U, 0x00U, 0x01U
    };
    mb_comm_result_t result;

    result = process_payload(write, sizeof(write), sizeof(response));
    assert_response(&result, expected, sizeof(expected));
    TEST_ASSERT_TRUE(result.write_accepted);
    TEST_ASSERT_TRUE(result.setpoint_published);
    TEST_ASSERT_EQUAL_UINT16(7500U, queue_mock.last_setpoint);
    TEST_ASSERT_EQUAL_UINT(1U, queue_mock.calls);
}

void test_comm_service_queue_backpressure_is_not_acknowledged_or_committed(void)
{
    static const uint8_t write[] = {TEST_SLAVE_ADDRESS, MB_FC_WRITE_REGISTER, 0x00U, 0x00U, 0x17U, 0x70U};
    mb_comm_result_t result;
    uint16_t setpoint = 0U;

    queue_mock.accept = false;
    result = process_payload(write, sizeof(write), sizeof(response));
    TEST_ASSERT_EQUAL_UINT(0U, result.response_length);
    TEST_ASSERT_TRUE(result.publish_blocked);
    TEST_ASSERT_FALSE(result.write_accepted);
    TEST_ASSERT_FALSE(result.setpoint_published);
    TEST_ASSERT_TRUE(mb_comm_service_get_setpoint(&service, &setpoint));
    TEST_ASSERT_EQUAL_UINT16(TEST_INITIAL_SP, setpoint);

    queue_mock.accept = true;
    result = process_payload(write, sizeof(write), sizeof(response));
    assert_response(&result, write, sizeof(write));
    TEST_ASSERT_TRUE(result.write_accepted);
    TEST_ASSERT_TRUE(result.setpoint_published);
    TEST_ASSERT_EQUAL_UINT16(6000U, queue_mock.last_setpoint);
}

void test_comm_service_revoked_permission_denies_writes_but_keeps_reads(void)
{
    static const uint8_t write[] = {TEST_SLAVE_ADDRESS, MB_FC_WRITE_REGISTER, 0x00U, 0x00U, 0x00U, 0x01U};
    static const uint8_t denied[] = {TEST_SLAVE_ADDRESS, (uint8_t)(MB_FC_WRITE_REGISTER | 0x80U), 0x02U};
    static const uint8_t read[] = {TEST_SLAVE_ADDRESS, MB_FC_READ_HOLDING, 0x00U, 0x00U, 0x00U, 0x01U};
    static const uint8_t read_expected[] = {TEST_SLAVE_ADDRESS, MB_FC_READ_HOLDING, 0x02U, 0x0BU, 0xB8U};
    mb_comm_result_t result;

    TEST_ASSERT_TRUE(mb_comm_service_set_write_enabled(&service, false));
    result = process_payload(write, sizeof(write), sizeof(response));
    assert_response(&result, denied, sizeof(denied));
    TEST_ASSERT_FALSE(result.write_accepted);
    TEST_ASSERT_EQUAL_UINT(0U, queue_mock.calls);

    result = process_payload(read, sizeof(read), sizeof(response));
    assert_response(&result, read_expected, sizeof(read_expected));
}

void test_comm_service_same_sp_write_is_accepted_without_duplicate_queue_item(void)
{
    static const uint8_t write[] = {TEST_SLAVE_ADDRESS, MB_FC_WRITE_REGISTER, 0x00U, 0x00U, 0x0BU, 0xB8U};
    mb_comm_result_t result;

    result = process_payload(write, sizeof(write), sizeof(response));
    assert_response(&result, write, sizeof(write));
    TEST_ASSERT_TRUE(result.write_accepted);
    TEST_ASSERT_FALSE(result.setpoint_published);
    TEST_ASSERT_EQUAL_UINT(0U, queue_mock.calls);
}

void test_comm_service_broadcast_cannot_change_sp_and_stays_silent(void)
{
    static const uint8_t write[] = {0x00U, MB_FC_WRITE_REGISTER, 0x00U, 0x00U, 0x17U, 0x70U};
    mb_comm_result_t result;
    uint16_t setpoint = 0U;

    result = process_payload(write, sizeof(write), sizeof(response));
    TEST_ASSERT_EQUAL_UINT(0U, result.response_length);
    TEST_ASSERT_FALSE(result.write_accepted);
    TEST_ASSERT_EQUAL_UINT(0U, queue_mock.calls);
    TEST_ASSERT_TRUE(mb_comm_service_get_setpoint(&service, &setpoint));
    TEST_ASSERT_EQUAL_UINT16(TEST_INITIAL_SP, setpoint);
}

void test_comm_service_fc10_cannot_cross_the_single_sp_register(void)
{
    static const uint8_t write[] = {
        TEST_SLAVE_ADDRESS, MB_FC_WRITE_REGISTERS, 0x00U, 0x00U, 0x00U, 0x02U, 0x04U,
        0x17U, 0x70U, 0x00U, 0x01U
    };
    static const uint8_t denied[] = {
        TEST_SLAVE_ADDRESS, (uint8_t)(MB_FC_WRITE_REGISTERS | 0x80U), 0x02U
    };
    mb_comm_result_t result;

    result = process_payload(write, sizeof(write), sizeof(response));
    assert_response(&result, denied, sizeof(denied));
    TEST_ASSERT_FALSE(result.write_accepted);
    TEST_ASSERT_EQUAL_UINT(0U, queue_mock.calls);
}

void test_comm_service_fc04_remains_unmapped_until_register_review(void)
{
    static const uint8_t read[] = {TEST_SLAVE_ADDRESS, MB_FC_READ_INPUT, 0x00U, 0x00U, 0x00U, 0x01U};
    static const uint8_t denied[] = {TEST_SLAVE_ADDRESS, (uint8_t)(MB_FC_READ_INPUT | 0x80U), 0x02U};
    mb_comm_result_t result;

    result = process_payload(read, sizeof(read), sizeof(response));
    assert_response(&result, denied, sizeof(denied));
}

void test_comm_service_short_response_buffer_never_publishes_a_write(void)
{
    static const uint8_t write[] = {TEST_SLAVE_ADDRESS, MB_FC_WRITE_REGISTER, 0x00U, 0x00U, 0x17U, 0x70U};
    mb_comm_result_t result;
    uint16_t setpoint = 0U;

    result = process_payload(write, sizeof(write), MB_RTU_NORMAL_WRITE_ADU_SIZE - 1U);
    TEST_ASSERT_EQUAL_UINT(0U, result.response_length);
    TEST_ASSERT_FALSE(result.write_accepted);
    TEST_ASSERT_EQUAL_UINT(0U, queue_mock.calls);
    TEST_ASSERT_TRUE(mb_comm_service_get_setpoint(&service, &setpoint));
    TEST_ASSERT_EQUAL_UINT16(TEST_INITIAL_SP, setpoint);
}

void test_comm_service_invalid_configuration_is_rejected(void)
{
    mb_comm_service_t invalid;

    TEST_ASSERT_FALSE(mb_comm_service_init(&invalid, 0U, 1000U, false, NULL, NULL));
    TEST_ASSERT_FALSE(mb_comm_service_init(&invalid, 248U, 1000U, false, NULL, NULL));
    TEST_ASSERT_FALSE(mb_comm_service_init(&invalid, TEST_SLAVE_ADDRESS, 10001U, false, NULL, NULL));
    TEST_ASSERT_FALSE(mb_comm_service_init(&invalid, TEST_SLAVE_ADDRESS, 1000U, true, NULL, NULL));
    TEST_ASSERT_TRUE(mb_comm_service_init(&invalid, TEST_SLAVE_ADDRESS, 1000U, false, NULL, NULL));
    TEST_ASSERT_FALSE(mb_comm_service_set_write_enabled(&invalid, true));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_comm_service_reads_application_supplied_startup_sp);
    RUN_TEST(test_comm_service_publishes_fc06_before_acknowledging_write);
    RUN_TEST(test_comm_service_publishes_fc10_single_sp_word);
    RUN_TEST(test_comm_service_queue_backpressure_is_not_acknowledged_or_committed);
    RUN_TEST(test_comm_service_revoked_permission_denies_writes_but_keeps_reads);
    RUN_TEST(test_comm_service_same_sp_write_is_accepted_without_duplicate_queue_item);
    RUN_TEST(test_comm_service_broadcast_cannot_change_sp_and_stays_silent);
    RUN_TEST(test_comm_service_fc10_cannot_cross_the_single_sp_register);
    RUN_TEST(test_comm_service_fc04_remains_unmapped_until_register_review);
    RUN_TEST(test_comm_service_short_response_buffer_never_publishes_a_write);
    RUN_TEST(test_comm_service_invalid_configuration_is_rejected);
    return UNITY_END();
}
