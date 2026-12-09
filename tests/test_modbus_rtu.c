#include "unity.h"
#include "modbus_rtu.h"

static mb_rtu_request_t request;

static size_t make_frame(uint8_t *frame, const uint8_t *payload, size_t payload_length)
{
    uint16_t crc;
    size_t index;

    for (index = 0U; index < payload_length; ++index) {
        frame[index] = payload[index];
    }
    crc = mb_rtu_crc16(frame, payload_length);
    frame[payload_length] = (uint8_t)(crc & 0xFFU);
    frame[payload_length + 1U] = (uint8_t)(crc >> 8U);
    return payload_length + 2U;
}

void setUp(void)
{
    request.slave_address = 0U;
    request.function_code = 0U;
    request.start_address = 0U;
    request.quantity = 0U;
    request.write_value = 0U;
    request.write_data = NULL;
    request.write_byte_count = 0U;
    request.is_broadcast = false;
}

void tearDown(void) { }

void test_crc16_known_vector(void)
{
    static const uint8_t payload[] = {0x01U, 0x03U, 0x00U, 0x00U, 0x00U, 0x0AU};
    TEST_ASSERT_EQUAL_HEX16(0xCDC5U, mb_rtu_crc16(payload, sizeof(payload)));
}

void test_parse_fc03_request(void)
{
    static const uint8_t payload[] = {0x01U, 0x03U, 0x00U, 0x10U, 0x00U, 0x02U};
    uint8_t frame[8];
    size_t length = make_frame(frame, payload, sizeof(payload));

    TEST_ASSERT_EQUAL(MB_RTU_PARSE_OK,
        mb_rtu_parse_request(frame, length, 1U, 0U, 0U, &request));
    TEST_ASSERT_EQUAL_HEX8(0x03U, request.function_code);
    TEST_ASSERT_EQUAL_HEX16(0x0010U, request.start_address);
    TEST_ASSERT_EQUAL_UINT16(2U, request.quantity);
}

void test_parse_fc01_quantity_boundaries(void)
{
    static const uint8_t valid_payload[] = {0x01U, 0x01U, 0x00U, 0x00U, 0x07U, 0xD0U};
    static const uint8_t invalid_payload[] = {0x01U, 0x01U, 0x00U, 0x00U, 0x07U, 0xD1U};
    uint8_t frame[8];
    size_t length = make_frame(frame, valid_payload, sizeof(valid_payload));

    TEST_ASSERT_EQUAL(MB_RTU_PARSE_OK,
        mb_rtu_parse_request(frame, length, 1U, 0U, 0U, &request));
    length = make_frame(frame, invalid_payload, sizeof(invalid_payload));
    TEST_ASSERT_EQUAL(MB_RTU_PARSE_BAD_QUANTITY,
        mb_rtu_parse_request(frame, length, 1U, 0U, 0U, &request));
}

void test_parse_fc10_byte_count_and_payload_length(void)
{
    static const uint8_t payload[] = {
        0x01U, 0x10U, 0x00U, 0x20U, 0x00U, 0x02U, 0x04U,
        0x12U, 0x34U, 0x56U, 0x78U
    };
    uint8_t frame[13];
    size_t length = make_frame(frame, payload, sizeof(payload));

    TEST_ASSERT_EQUAL(MB_RTU_PARSE_OK,
        mb_rtu_parse_request(frame, length, 1U, 0U, 0U, &request));
    TEST_ASSERT_EQUAL_UINT16(2U, request.quantity);
    TEST_ASSERT_EQUAL_UINT8(4U, request.write_byte_count);
    TEST_ASSERT_EQUAL_HEX8(0x12U, request.write_data[0]);

    frame[6] = 0x02U;
    length = make_frame(frame, frame, 7U);
    TEST_ASSERT_EQUAL(MB_RTU_PARSE_BAD_VALUE,
        mb_rtu_parse_request(frame, length, 1U, 0U, 0U, &request));
}

void test_reject_invalid_coil_value(void)
{
    static const uint8_t payload[] = {0x01U, 0x05U, 0x00U, 0x01U, 0x12U, 0x34U};
    uint8_t frame[8];
    size_t length = make_frame(frame, payload, sizeof(payload));

    TEST_ASSERT_EQUAL(MB_RTU_PARSE_BAD_VALUE,
        mb_rtu_parse_request(frame, length, 1U, 0U, 0U, &request));
}

void test_ignore_other_slave_and_reject_bad_crc(void)
{
    static const uint8_t payload[] = {0x02U, 0x03U, 0x00U, 0x00U, 0x00U, 0x01U};
    uint8_t frame[8];
    size_t length = make_frame(frame, payload, sizeof(payload));

    TEST_ASSERT_EQUAL(MB_RTU_PARSE_IGNORE,
        mb_rtu_parse_request(frame, length, 1U, 0U, 0U, &request));
    frame[7] ^= 0x01U;
    TEST_ASSERT_EQUAL(MB_RTU_PARSE_BAD_CRC,
        mb_rtu_parse_request(frame, length, 2U, 0U, 0U, &request));
}

void test_broadcast_write_allowed_broadcast_read_rejected(void)
{
    static const uint8_t write_payload[] = {0x00U, 0x06U, 0x00U, 0x01U, 0x00U, 0x03U};
    static const uint8_t read_payload[] = {0x00U, 0x03U, 0x00U, 0x01U, 0x00U, 0x01U};
    uint8_t frame[8];
    size_t length = make_frame(frame, write_payload, sizeof(write_payload));

    TEST_ASSERT_EQUAL(MB_RTU_PARSE_OK,
        mb_rtu_parse_request(frame, length, 1U, 0U, 0U, &request));
    TEST_ASSERT_TRUE(request.is_broadcast);

    length = make_frame(frame, read_payload, sizeof(read_payload));
    TEST_ASSERT_EQUAL(MB_RTU_PARSE_BAD_BROADCAST,
        mb_rtu_parse_request(frame, length, 1U, 0U, 0U, &request));
}

void test_reject_register_address_overflow_and_map_out_of_range(void)
{
    static const uint8_t overflow_payload[] = {0x01U, 0x03U, 0xFFU, 0xFFU, 0x00U, 0x02U};
    static const uint8_t map_payload[] = {0x01U, 0x03U, 0x00U, 0x10U, 0x00U, 0x02U};
    uint8_t frame[8];
    size_t length = make_frame(frame, overflow_payload, sizeof(overflow_payload));

    TEST_ASSERT_EQUAL(MB_RTU_PARSE_ADDRESS_OVERFLOW,
        mb_rtu_parse_request(frame, length, 1U, 0U, 0U, &request));
    length = make_frame(frame, map_payload, sizeof(map_payload));
    TEST_ASSERT_EQUAL(MB_RTU_PARSE_BAD_VALUE,
        mb_rtu_parse_request(frame, length, 0x01U, 0x0010U, 1U, &request));
}

void test_reject_short_and_oversized_frames(void)
{
    uint8_t frame[MB_RTU_MAX_ADU_SIZE + 1U] = {0U};

    TEST_ASSERT_EQUAL(MB_RTU_PARSE_BAD_LENGTH,
        mb_rtu_parse_request(frame, 3U, 1U, 0U, 0U, &request));
    TEST_ASSERT_EQUAL(MB_RTU_PARSE_BAD_LENGTH,
        mb_rtu_parse_request(frame, sizeof(frame), 1U, 0U, 0U, &request));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_crc16_known_vector);
    RUN_TEST(test_parse_fc03_request);
    RUN_TEST(test_parse_fc01_quantity_boundaries);
    RUN_TEST(test_parse_fc10_byte_count_and_payload_length);
    RUN_TEST(test_reject_invalid_coil_value);
    RUN_TEST(test_ignore_other_slave_and_reject_bad_crc);
    RUN_TEST(test_broadcast_write_allowed_broadcast_read_rejected);
    RUN_TEST(test_reject_register_address_overflow_and_map_out_of_range);
    RUN_TEST(test_reject_short_and_oversized_frames);
    return UNITY_END();
}
