#include "unity.h"
#include "modbus_rtu.h"

#define FC_READ_COILS       0x01U
#define FC_READ_HOLDING     0x03U
#define FC_READ_INPUT       0x04U
#define FC_WRITE_COIL       0x05U
#define FC_WRITE_REGISTER   0x06U
#define FC_WRITE_REGISTERS  0x10U

static mb_rtu_request_t request;

void setUp(void)
{
    request.slave_address = 1U;
    request.function_code = 0U;
    request.start_address = 0U;
    request.quantity = 0U;
    request.write_value = 0U;
    request.write_data = NULL;
    request.write_byte_count = 0U;
    request.is_broadcast = false;
}

void tearDown(void) { }

static void assert_crc_valid(const uint8_t *frame, size_t length)
{
    const uint16_t crc = mb_rtu_crc16(frame, length - 2U);
    TEST_ASSERT_EQUAL_HEX8((uint8_t)(crc & 0x00FFU), frame[length - 2U]);
    TEST_ASSERT_EQUAL_HEX8((uint8_t)(crc >> 8U), frame[length - 1U]);
}

void test_build_fc01_packs_bits_lsb_first_and_masks_unused_bits(void)
{
    static const uint8_t coil_bits[] = {0xD5U, 0xFFU};
    static const uint8_t expected[] = {0x01U, FC_READ_COILS, 0x02U, 0xD5U, 0x01U};
    const mb_rtu_response_data_t data = {coil_bits, sizeof(coil_bits), NULL, 0U};
    uint8_t response[MB_RTU_MAX_ADU_SIZE] = {0U};
    size_t length;

    request.function_code = FC_READ_COILS;
    request.start_address = 0x0010U;
    request.quantity = 9U;
    length = mb_rtu_build_response(&request, &data, response, sizeof(response));
    TEST_ASSERT_EQUAL_UINT(7U, length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, response, sizeof(expected));
    assert_crc_valid(response, length);
}

void test_build_fc03_and_fc04_registers_in_big_endian_order(void)
{
    static const uint16_t registers[] = {0x1234U, 0xABCDU};
    static const uint8_t expected_fc03[] = {0x01U, FC_READ_HOLDING, 0x04U,
                                            0x12U, 0x34U, 0xABU, 0xCDU};
    static const uint8_t expected_fc04[] = {0x01U, FC_READ_INPUT, 0x04U,
                                            0x12U, 0x34U, 0xABU, 0xCDU};
    const mb_rtu_response_data_t data = {NULL, 0U, registers, 2U};
    uint8_t response[MB_RTU_MAX_ADU_SIZE] = {0U};
    size_t length;

    request.function_code = FC_READ_HOLDING;
    request.start_address = 0x0020U;
    request.quantity = 2U;
    length = mb_rtu_build_response(&request, &data, response, sizeof(response));
    TEST_ASSERT_EQUAL_UINT(9U, length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected_fc03, response, sizeof(expected_fc03));
    assert_crc_valid(response, length);

    request.function_code = FC_READ_INPUT;
    length = mb_rtu_build_response(&request, &data, response, sizeof(response));
    TEST_ASSERT_EQUAL_UINT(9U, length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected_fc04, response, sizeof(expected_fc04));
    assert_crc_valid(response, length);
}

void test_build_fc05_fc06_and_fc10_echo_successful_write(void)
{
    static const uint8_t multi_write_data[] = {0x12U, 0x34U, 0xABU, 0xCDU};
    static const uint8_t expected_fc05[] = {0x01U, FC_WRITE_COIL, 0x00U, 0x10U, 0xFFU, 0x00U};
    static const uint8_t expected_fc06[] = {0x01U, FC_WRITE_REGISTER, 0x00U, 0x20U, 0x12U, 0x34U};
    static const uint8_t expected_fc10[] = {0x01U, FC_WRITE_REGISTERS, 0x00U, 0x30U, 0x00U, 0x02U};
    uint8_t response[MB_RTU_MAX_ADU_SIZE] = {0U};
    size_t length;

    request.function_code = FC_WRITE_COIL;
    request.start_address = 0x0010U;
    request.quantity = 1U;
    request.write_value = 0xFF00U;
    length = mb_rtu_build_response(&request, NULL, response, sizeof(response));
    TEST_ASSERT_EQUAL_UINT(8U, length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected_fc05, response, sizeof(expected_fc05));
    assert_crc_valid(response, length);

    request.function_code = FC_WRITE_REGISTER;
    request.start_address = 0x0020U;
    request.write_value = 0x1234U;
    length = mb_rtu_build_response(&request, NULL, response, sizeof(response));
    TEST_ASSERT_EQUAL_UINT(8U, length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected_fc06, response, sizeof(expected_fc06));
    assert_crc_valid(response, length);

    request.function_code = FC_WRITE_REGISTERS;
    request.start_address = 0x0030U;
    request.quantity = 2U;
    request.write_data = multi_write_data;
    request.write_byte_count = sizeof(multi_write_data);
    length = mb_rtu_build_response(&request, NULL, response, sizeof(response));
    TEST_ASSERT_EQUAL_UINT(8U, length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected_fc10, response, sizeof(expected_fc10));
    assert_crc_valid(response, length);
}

void test_build_response_suppresses_broadcast_and_invalid_slave(void)
{
    static const uint8_t sentinel[] = {0xA5U, 0x5AU, 0xA5U, 0x5AU, 0xA5U, 0x5AU, 0xA5U, 0x5AU};
    uint8_t response[sizeof(sentinel)];
    size_t length;

    request.function_code = FC_WRITE_REGISTER;
    request.quantity = 1U;
    request.is_broadcast = true;
    request.slave_address = 0U;
    for (size_t index = 0U; index < sizeof(response); ++index) response[index] = sentinel[index];
    length = mb_rtu_build_response(&request, NULL, response, sizeof(response));
    TEST_ASSERT_EQUAL_UINT(0U, length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(sentinel, response, sizeof(sentinel));

    request.is_broadcast = false;
    request.slave_address = 248U;
    length = mb_rtu_build_response(&request, NULL, response, sizeof(response));
    TEST_ASSERT_EQUAL_UINT(0U, length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(sentinel, response, sizeof(sentinel));
}

void test_build_response_rejects_missing_data_and_short_capacity_without_writing(void)
{
    static const uint8_t sentinel[] = {0xA5U, 0x5AU, 0xA5U, 0x5AU, 0xA5U, 0x5AU, 0xA5U, 0x5AU};
    static const uint8_t coil_bits[] = {0xFFU};
    const mb_rtu_response_data_t no_coils = {NULL, 0U, NULL, 0U};
    const mb_rtu_response_data_t one_coil_byte = {coil_bits, sizeof(coil_bits), NULL, 0U};
    uint8_t response[sizeof(sentinel)];
    size_t length;

    for (size_t index = 0U; index < sizeof(response); ++index) response[index] = sentinel[index];
    request.function_code = FC_READ_COILS;
    request.quantity = 8U;
    length = mb_rtu_build_response(&request, &no_coils, response, sizeof(response));
    TEST_ASSERT_EQUAL_UINT(0U, length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(sentinel, response, sizeof(sentinel));

    length = mb_rtu_build_response(&request, &one_coil_byte, response, 5U);
    TEST_ASSERT_EQUAL_UINT(0U, length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(sentinel, response, sizeof(sentinel));
}

void test_build_response_rejects_invalid_function_address_range_and_coil_value(void)
{
    const uint16_t registers[] = {0x0001U, 0x0002U};
    const mb_rtu_response_data_t data = {NULL, 0U, registers, 2U};
    uint8_t response[MB_RTU_MAX_ADU_SIZE] = {0U};

    request.function_code = 0x02U;
    request.quantity = 1U;
    TEST_ASSERT_EQUAL_UINT(0U, mb_rtu_build_response(&request, &data, response, sizeof(response)));

    request.function_code = FC_READ_HOLDING;
    request.quantity = 2U;
    request.start_address = 0xFFFFU;
    TEST_ASSERT_EQUAL_UINT(0U, mb_rtu_build_response(&request, &data, response, sizeof(response)));

    request.function_code = FC_WRITE_COIL;
    request.quantity = 1U;
    request.write_value = 0x1234U;
    TEST_ASSERT_EQUAL_UINT(0U, mb_rtu_build_response(&request, NULL, response, sizeof(response)));
}

void test_fc01_quantity_limit_with_sufficient_input_and_output(void)
{
    /* A 2001-bit payload would still fit in a 256-byte ADU. */
    static const uint8_t coil_bits[251] = {0U};
    const mb_rtu_response_data_t data = {coil_bits, sizeof(coil_bits), NULL, 0U};
    uint8_t response[MB_RTU_MAX_ADU_SIZE];

    for (size_t index = 0U; index < sizeof(response); ++index) response[index] = 0xA5U;
    request.function_code = FC_READ_COILS;
    request.start_address = 0x0000U;
    request.quantity = 2001U;

    TEST_ASSERT_EQUAL_UINT(0U, mb_rtu_build_response(&request, &data, response, sizeof(response)));
    TEST_ASSERT_EACH_EQUAL_HEX8(0xA5U, response, sizeof(response));
}

void test_register_read_quantity_limit_with_sufficient_input_and_output(void)
{
    static const uint16_t registers[126] = {0U};
    const mb_rtu_response_data_t data = {NULL, 0U, registers, 126U};
    uint8_t response[MB_RTU_MAX_ADU_SIZE + 1U];

    for (size_t index = 0U; index < sizeof(response); ++index) response[index] = 0xA5U;
    request.start_address = 0x0000U;
    request.quantity = 126U;

    request.function_code = FC_READ_HOLDING;
    TEST_ASSERT_EQUAL_UINT(0U, mb_rtu_build_response(&request, &data, response, sizeof(response)));
    TEST_ASSERT_EACH_EQUAL_HEX8(0xA5U, response, sizeof(response));

    request.function_code = FC_READ_INPUT;
    TEST_ASSERT_EQUAL_UINT(0U, mb_rtu_build_response(&request, &data, response, sizeof(response)));
    TEST_ASSERT_EACH_EQUAL_HEX8(0xA5U, response, sizeof(response));
}

void test_build_maximum_read_responses_fit_modbus_adu(void)
{
    uint8_t coil_bits[250];
    uint16_t registers[125];
    const mb_rtu_response_data_t coil_data = {coil_bits, sizeof(coil_bits), NULL, 0U};
    const mb_rtu_response_data_t register_data = {NULL, 0U, registers, 125U};
    uint8_t response[MB_RTU_MAX_ADU_SIZE] = {0U};
    size_t length;

    for (size_t index = 0U; index < sizeof(coil_bits); ++index) coil_bits[index] = 0xFFU;
    for (size_t index = 0U; index < 125U; ++index) registers[index] = 0xA55AU;

    request.function_code = FC_READ_COILS;
    request.quantity = 2000U;
    length = mb_rtu_build_response(&request, &coil_data, response, sizeof(response));
    TEST_ASSERT_EQUAL_UINT(255U, length);
    TEST_ASSERT_EQUAL_HEX8(250U, response[2]);
    assert_crc_valid(response, length);

    request.function_code = FC_READ_HOLDING;
    request.quantity = 125U;
    length = mb_rtu_build_response(&request, &register_data, response, sizeof(response));
    TEST_ASSERT_EQUAL_UINT(255U, length);
    TEST_ASSERT_EQUAL_HEX8(250U, response[2]);
    TEST_ASSERT_EQUAL_HEX8(0xA5U, response[3]);
    TEST_ASSERT_EQUAL_HEX8(0x5AU, response[4]);
    assert_crc_valid(response, length);
}

void test_build_fc10_requires_consistent_write_metadata(void)
{
    static const uint8_t write_data[] = {0x00U, 0x01U};
    uint8_t response[MB_RTU_MAX_ADU_SIZE] = {0U};

    request.function_code = FC_WRITE_REGISTERS;
    request.quantity = 1U;
    request.write_data = NULL;
    request.write_byte_count = sizeof(write_data);
    TEST_ASSERT_EQUAL_UINT(0U, mb_rtu_build_response(&request, NULL, response, sizeof(response)));

    request.write_data = write_data;
    request.write_byte_count = 0U;
    TEST_ASSERT_EQUAL_UINT(0U, mb_rtu_build_response(&request, NULL, response, sizeof(response)));
}


void test_build_response_rejects_short_read_data_arrays(void)
{
    static const uint8_t sentinel[] = {0xA5U, 0x5AU, 0xA5U, 0x5AU, 0xA5U, 0x5AU, 0xA5U, 0x5AU};
    static const uint8_t coil_bits[] = {0xFFU};
    static const uint16_t registers[] = {0x1234U, 0x5678U};
    const mb_rtu_response_data_t short_coils = {coil_bits, 0U, NULL, 0U};
    const mb_rtu_response_data_t short_registers = {NULL, 0U, registers, 1U};
    uint8_t response[sizeof(sentinel)];
    size_t length;

    for (size_t index = 0U; index < sizeof(response); ++index) response[index] = sentinel[index];
    request.function_code = FC_READ_COILS;
    request.quantity = 8U;
    length = mb_rtu_build_response(&request, &short_coils, response, sizeof(response));
    TEST_ASSERT_EQUAL_UINT(0U, length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(sentinel, response, sizeof(sentinel));

    request.function_code = FC_READ_HOLDING;
    request.quantity = 2U;
    length = mb_rtu_build_response(&request, &short_registers, response, sizeof(response));
    TEST_ASSERT_EQUAL_UINT(0U, length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(sentinel, response, sizeof(sentinel));
}

void test_build_fc10_address_end_boundary(void)
{
    static const uint8_t expected[] = {0x01U, FC_WRITE_REGISTERS, 0xFFU, 0x85U, 0x00U, 0x7BU};
    uint8_t write_data[246] = {0U};
    uint8_t response[MB_RTU_MAX_ADU_SIZE] = {0U};
    size_t length;

    request.function_code = FC_WRITE_REGISTERS;
    request.start_address = 0xFF85U;
    request.quantity = 123U;
    request.write_data = write_data;
    request.write_byte_count = (uint8_t)sizeof(write_data);
    length = mb_rtu_build_response(&request, NULL, response, sizeof(response));
    TEST_ASSERT_EQUAL_UINT(8U, length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, response, sizeof(expected));
    assert_crc_valid(response, length);

    request.start_address = 0xFF86U;
    TEST_ASSERT_EQUAL_UINT(0U, mb_rtu_build_response(&request, NULL, response, sizeof(response)));
}

void test_build_fc10_quantity_limit_with_valid_address_and_complete_data(void)
{
    static const uint8_t write_data[248] = {0U};
    uint8_t response[] = {0xA5U, 0xA5U, 0xA5U, 0xA5U, 0xA5U, 0xA5U, 0xA5U, 0xA5U};

    request.function_code = FC_WRITE_REGISTERS;
    request.start_address = 0x0000U;
    request.quantity = 124U;
    request.write_data = write_data;
    request.write_byte_count = (uint8_t)sizeof(write_data);

    TEST_ASSERT_EQUAL_UINT(0U, mb_rtu_build_response(&request, NULL, response, sizeof(response)));
    TEST_ASSERT_EACH_EQUAL_HEX8(0xA5U, response, sizeof(response));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_build_fc01_packs_bits_lsb_first_and_masks_unused_bits);
    RUN_TEST(test_build_fc03_and_fc04_registers_in_big_endian_order);
    RUN_TEST(test_build_fc05_fc06_and_fc10_echo_successful_write);
    RUN_TEST(test_build_response_suppresses_broadcast_and_invalid_slave);
    RUN_TEST(test_build_response_rejects_missing_data_and_short_capacity_without_writing);
    RUN_TEST(test_build_response_rejects_invalid_function_address_range_and_coil_value);
    RUN_TEST(test_fc01_quantity_limit_with_sufficient_input_and_output);
    RUN_TEST(test_register_read_quantity_limit_with_sufficient_input_and_output);
    RUN_TEST(test_build_maximum_read_responses_fit_modbus_adu);
    RUN_TEST(test_build_fc10_requires_consistent_write_metadata);
    RUN_TEST(test_build_response_rejects_short_read_data_arrays);
    RUN_TEST(test_build_fc10_address_end_boundary);
    RUN_TEST(test_build_fc10_quantity_limit_with_valid_address_and_complete_data);
    return UNITY_END();
}
