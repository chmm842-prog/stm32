#include "unity.h"
#include "modbus_registers.h"

#define STATION 0x01U
#define SENTINEL 0xA5U
#define SP_INITIAL 3000U

static mb_register_map_t map;
static uint16_t sp;
static uint8_t response[MB_RTU_MAX_ADU_SIZE];

void setUp(void)
{
    sp = SP_INITIAL;
    TEST_ASSERT_TRUE(mb_registers_init_sp(&map, &sp, true));
    for (size_t i = 0U; i < sizeof(response); ++i) response[i] = SENTINEL;
}

void tearDown(void) { }

static size_t make_frame(uint8_t *frame, const uint8_t *payload, size_t length)
{
    const uint16_t crc = mb_rtu_crc16(payload, length);
    for (size_t i = 0U; i < length; ++i) frame[i] = payload[i];
    frame[length] = (uint8_t)crc;
    frame[length + 1U] = (uint8_t)(crc >> 8U);
    return length + 2U;
}

static void exchange(const uint8_t *payload, size_t length, const uint8_t *expected,
                     size_t expected_length, bool applied)
{
    uint8_t frame[MB_RTU_MAX_ADU_SIZE];
    uint8_t reply[MB_RTU_MAX_ADU_SIZE];
    const size_t size = make_frame(frame, payload, length);
    const size_t reply_size = make_frame(reply, expected, expected_length);
    const mb_register_result_t result =
        mb_registers_process(&map, STATION, frame, size, response, sizeof(response));

    TEST_ASSERT_EQUAL(applied, result.write_applied);
    TEST_ASSERT_EQUAL_UINT(reply_size, result.response_length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(reply, response, reply_size);
}

#define EXCHANGE(payload, expected, applied) \
    exchange(payload, sizeof(payload), expected, sizeof(expected), applied)

static void expect_silence(const uint8_t *payload, size_t length, bool applied)
{
    uint8_t frame[MB_RTU_MAX_ADU_SIZE];
    const size_t size = make_frame(frame, payload, length);
    const mb_register_result_t result =
        mb_registers_process(&map, STATION, frame, size, response, sizeof(response));

    TEST_ASSERT_EQUAL(applied, result.write_applied);
    TEST_ASSERT_EQUAL_UINT(0U, result.response_length);
    TEST_ASSERT_EACH_EQUAL_HEX8(SENTINEL, response, sizeof(response));
}

static void test_sp_fc06_echo_and_fc03_readback(void)
{
    const uint8_t write[] = {STATION, 0x06U, 0x00U, 0x00U, 0x17U, 0x70U};
    const uint8_t read[] = {STATION, 0x03U, 0x00U, 0x00U, 0x00U, 0x01U};
    const uint8_t expected[] = {STATION, 0x03U, 0x02U, 0x17U, 0x70U};

    EXCHANGE(write, write, true);
    TEST_ASSERT_EQUAL_UINT16(6000U, sp);
    EXCHANGE(read, expected, false);
}

static void test_sp_inclusive_limits_and_illegal_value(void)
{
    const uint8_t low[] = {STATION, 0x06U, 0x00U, 0x00U, 0x00U, 0x00U};
    const uint8_t high[] = {STATION, 0x10U, 0x00U, 0x00U, 0x00U, 0x01U, 0x02U, 0x27U, 0x10U};
    const uint8_t ack[] = {STATION, 0x10U, 0x00U, 0x00U, 0x00U, 0x01U};
    const uint8_t invalid[] = {STATION, 0x06U, 0x00U, 0x00U, 0x27U, 0x11U};
    const uint8_t error[] = {STATION, 0x86U, 0x03U};

    EXCHANGE(low, low, true);
    TEST_ASSERT_EQUAL_UINT16(0U, sp);
    EXCHANGE(high, ack, true);
    TEST_ASSERT_EQUAL_UINT16(10000U, sp);
    EXCHANGE(invalid, error, false);
    TEST_ASSERT_EQUAL_UINT16(10000U, sp);
}

static void test_sp_revoked_permission_still_allows_reads(void)
{
    const uint8_t write[] = {STATION, 0x06U, 0x00U, 0x00U, 0x00U, 0x01U};
    const uint8_t multi[] = {STATION, 0x10U, 0x00U, 0x00U, 0x00U, 0x01U, 0x02U, 0x00U, 0x01U};
    const uint8_t denied[] = {STATION, 0x86U, 0x02U};
    const uint8_t denied_multi[] = {STATION, 0x90U, 0x02U};
    const uint8_t read[] = {STATION, 0x03U, 0x00U, 0x00U, 0x00U, 0x01U};
    const uint8_t expected[] = {STATION, 0x03U, 0x02U, 0x0BU, 0xB8U};

    TEST_ASSERT_TRUE(mb_registers_init_sp(&map, &sp, false));
    EXCHANGE(write, denied, false);
    EXCHANGE(multi, denied_multi, false);
    EXCHANGE(read, expected, false);
    TEST_ASSERT_EQUAL_UINT16(SP_INITIAL, sp);
}

static void test_sp_broadcast_writes_and_read_are_silent_and_ignored(void)
{
    const uint8_t single[] = {0x00U, 0x06U, 0x00U, 0x00U, 0x12U, 0x34U};
    const uint8_t multi[] = {0x00U, 0x10U, 0x00U, 0x00U, 0x00U, 0x01U, 0x02U, 0x11U, 0x11U};
    const uint8_t read[] = {0x00U, 0x03U, 0x00U, 0x00U, 0x00U, 0x01U};
    const uint8_t invalid[] = {0x00U, 0x05U, 0x00U, 0x00U, 0xABU, 0xCDU};

    expect_silence(single, sizeof(single), false);
    TEST_ASSERT_EQUAL_UINT16(SP_INITIAL, sp);
    expect_silence(multi, sizeof(multi), false);
    TEST_ASSERT_EQUAL_UINT16(SP_INITIAL, sp);
    expect_silence(read, sizeof(read), false);
    expect_silence(invalid, sizeof(invalid), false);
}

static void test_sp_rejects_cross_boundary_write_and_unmapped_spaces(void)
{
    const uint8_t multi[] = {STATION, 0x10U, 0x00U, 0x00U, 0x00U, 0x02U, 0x04U,
                             0x00U, 0x01U, 0x00U, 0x02U};
    const uint8_t coil[] = {STATION, 0x05U, 0x00U, 0x00U, 0xFFU, 0x00U};
    const uint8_t input[] = {STATION, 0x04U, 0x00U, 0x00U, 0x00U, 0x01U};
    const uint8_t multi_error[] = {STATION, 0x90U, 0x02U};
    const uint8_t coil_error[] = {STATION, 0x85U, 0x02U};
    const uint8_t input_error[] = {STATION, 0x84U, 0x02U};

    EXCHANGE(multi, multi_error, false);
    EXCHANGE(coil, coil_error, false);
    EXCHANGE(input, input_error, false);
    TEST_ASSERT_EQUAL_UINT16(SP_INITIAL, sp);
}

static void test_invalid_initial_sp_disables_previous_map(void)
{
    const uint8_t write[] = {STATION, 0x06U, 0x00U, 0x00U, 0x00U, 0x01U};
    const uint8_t denied[] = {STATION, 0x86U, 0x02U};
    uint16_t invalid = 10001U;

    TEST_ASSERT_FALSE(mb_registers_init_sp(NULL, &sp, true));
    TEST_ASSERT_FALSE(mb_registers_init_sp(&map, &invalid, true));
    EXCHANGE(write, denied, false);
    TEST_ASSERT_EQUAL_UINT16(SP_INITIAL, sp);
    TEST_ASSERT_EQUAL_UINT16(10001U, invalid);
    TEST_ASSERT_FALSE(mb_registers_init_sp(&map, NULL, true));
    TEST_ASSERT_NULL(map.holding.values);
}

static void test_bad_crc_wrong_station_and_short_frame_do_not_write(void)
{
    const uint8_t wrong[] = {0x02U, 0x06U, 0x00U, 0x00U, 0x00U, 0x01U};
    const uint8_t valid[] = {STATION, 0x06U, 0x00U, 0x00U, 0x00U, 0x01U};
    uint8_t frame[8];
    const size_t size = make_frame(frame, valid, sizeof(valid));

    expect_silence(wrong, sizeof(wrong), false);
    frame[size - 1U] ^= 0x01U;
    TEST_ASSERT_EQUAL_UINT(0U, mb_registers_process(&map, STATION, frame, size, response, sizeof(response)).response_length);
    TEST_ASSERT_EQUAL_UINT(0U, mb_registers_process(&map, STATION, frame, 1U, response, sizeof(response)).response_length);
    TEST_ASSERT_EQUAL_UINT(0U, mb_registers_process(&map, STATION, NULL, 0U, response, sizeof(response)).response_length);
    TEST_ASSERT_EQUAL_UINT16(SP_INITIAL, sp);
    TEST_ASSERT_EACH_EQUAL_HEX8(SENTINEL, response, sizeof(response));
}

static void test_unicast_write_needs_echo_capacity(void)
{
    const uint8_t write[] = {STATION, 0x06U, 0x00U, 0x00U, 0x00U, 0x01U};
    uint8_t frame[8];
    const size_t size = make_frame(frame, write, sizeof(write));
    mb_register_result_t result = mb_registers_process(&map, STATION, frame, size, response, 7U);

    TEST_ASSERT_FALSE(result.write_applied);
    TEST_ASSERT_EQUAL_UINT(0U, result.response_length);
    result = mb_registers_process(&map, STATION, frame, size, NULL, sizeof(response));
    TEST_ASSERT_FALSE(result.write_applied);
    TEST_ASSERT_EQUAL_UINT(0U, result.response_length);
    TEST_ASSERT_EQUAL_UINT16(SP_INITIAL, sp);
    TEST_ASSERT_EACH_EQUAL_HEX8(SENTINEL, response, sizeof(response));
}

/* The remaining windows are fixtures only. They do not assign device addresses. */
static void test_fc04_uses_separate_input_window_and_offset(void)
{
    const uint16_t inputs[] = {0x0001U, 0xABCDU, 0x2345U};
    const uint8_t read[] = {STATION, 0x04U, 0xFFU, 0xFEU, 0x00U, 0x02U};
    const uint8_t expected[] = {STATION, 0x04U, 0x04U, 0xABU, 0xCDU, 0x23U, 0x45U};
    const uint8_t below[] = {STATION, 0x04U, 0xFFU, 0xFCU, 0x00U, 0x01U};
    const uint8_t error[] = {STATION, 0x84U, 0x02U};

    map.inputs.start = 0xFFFDU;
    map.inputs.count = 3U;
    map.inputs.values = inputs;
    EXCHANGE(read, expected, false);
    EXCHANGE(below, error, false);
}

static void test_fc05_permission_and_fc01_unaligned_readback(void)
{
    bool coils[10] = {false, true};
    const mb_write_access_t access[10] = {[9] = MB_WRITE_UNICAST};
    const uint8_t write[] = {STATION, 0x05U, 0x00U, 0x19U, 0xFFU, 0x00U};
    const uint8_t clear[] = {STATION, 0x05U, 0x00U, 0x19U, 0x00U, 0x00U};
    const uint8_t denied[] = {STATION, 0x05U, 0x00U, 0x11U, 0x00U, 0x00U};
    const uint8_t error[] = {STATION, 0x85U, 0x02U};
    const uint8_t read[] = {STATION, 0x01U, 0x00U, 0x11U, 0x00U, 0x09U};
    const uint8_t expected[] = {STATION, 0x01U, 0x02U, 0x01U, 0x01U};

    map.coils.start = 0x0010U;
    map.coils.count = 10U;
    map.coils.values = coils;
    map.coils.access = access;
    EXCHANGE(denied, error, false);
    EXCHANGE(write, write, true);
    EXCHANGE(read, expected, false);
    EXCHANGE(clear, clear, true);
    TEST_ASSERT_FALSE(coils[9]);
}

static void test_fc10_checks_later_permission_and_range_before_first_write(void)
{
    uint16_t words[] = {0x1111U, 0x2222U};
    mb_register_rule_t rules[] = {{MB_WRITE_UNICAST, 0U, 500U}, {MB_READ_ONLY, 5U, 10U}};
    const uint8_t write[] = {STATION, 0x10U, 0x00U, 0x20U, 0x00U, 0x02U, 0x04U,
                             0x01U, 0x23U, 0x00U, 0x04U};
    const uint8_t denied[] = {STATION, 0x90U, 0x02U};
    const uint8_t invalid[] = {STATION, 0x90U, 0x03U};
    const uint8_t ack[] = {STATION, 0x10U, 0x00U, 0x20U, 0x00U, 0x02U};

    map.holding.start = 0x0020U;
    map.holding.count = 2U;
    map.holding.values = words;
    map.holding.rules = rules;
    EXCHANGE(write, denied, false);
    TEST_ASSERT_EQUAL_HEX16(0x1111U, words[0]);
    TEST_ASSERT_EQUAL_HEX16(0x2222U, words[1]);
    rules[1].access = MB_WRITE_UNICAST;
    EXCHANGE(write, invalid, false);
    TEST_ASSERT_EQUAL_HEX16(0x1111U, words[0]);
    TEST_ASSERT_EQUAL_HEX16(0x2222U, words[1]);
    rules[1].minimum = 4U;
    EXCHANGE(write, ack, true);
    TEST_ASSERT_EQUAL_HEX16(0x0123U, words[0]);
    TEST_ASSERT_EQUAL_HEX16(0x0004U, words[1]);
}

static void test_explicit_broadcast_permission_is_per_destination(void)
{
    uint16_t words[] = {0U, 0U};
    mb_register_rule_t rules[] = {{MB_WRITE_UNICAST_AND_BROADCAST, 0U, 10U},
                                  {MB_WRITE_UNICAST, 0U, 10U}};
    const uint8_t write[] = {0x00U, 0x10U, 0x00U, 0x30U, 0x00U, 0x02U, 0x04U,
                             0x00U, 0x01U, 0x00U, 0x02U};
    uint8_t frame[sizeof(write) + 2U];
    const size_t size = make_frame(frame, write, sizeof(write));
    mb_register_result_t result;

    map.holding.start = 0x0030U;
    map.holding.count = 2U;
    map.holding.values = words;
    map.holding.rules = rules;
    expect_silence(write, sizeof(write), false);
    TEST_ASSERT_EQUAL_UINT16(0U, words[0]);
    TEST_ASSERT_EQUAL_UINT16(0U, words[1]);
    rules[1].access = MB_WRITE_UNICAST_AND_BROADCAST;
    result = mb_registers_process(&map, STATION, frame, size, NULL, 0U);
    TEST_ASSERT_TRUE(result.write_applied);
    TEST_ASSERT_EQUAL_UINT(0U, result.response_length);
    TEST_ASSERT_EQUAL_UINT16(1U, words[0]);
    TEST_ASSERT_EQUAL_UINT16(2U, words[1]);
}

static void test_fc01_maximum_read_packs_the_last_bit(void)
{
    static bool coils[2000] = {true, [1999] = true};
    const uint8_t read[] = {STATION, 0x01U, 0x00U, 0x00U, 0x07U, 0xD0U};
    uint8_t expected[253] = {STATION, 0x01U, 0xFAU, 0x01U, [252] = 0x80U};

    map.coils.count = 2000U;
    map.coils.values = coils;
    EXCHANGE(read, expected, false);
    TEST_ASSERT_EQUAL_HEX8(SENTINEL, response[255]);
}

static void test_fc10_maximum_write_ends_at_last_mapped_word(void)
{
    uint16_t words[125] = {0xCAFEU, [124] = 0xBEEFU};
    mb_register_rule_t rules[125] = {0};
    uint8_t write[7U + 246U] = {STATION, 0x10U, 0x00U, 0x41U, 0x00U, 0x7BU, 0xF6U};
    const uint8_t ack[] = {STATION, 0x10U, 0x00U, 0x41U, 0x00U, 0x7BU};

    map.holding.start = 0x0040U;
    map.holding.count = 124U;
    map.holding.values = words;
    map.holding.rules = rules;
    for (size_t i = 1U; i <= 123U; ++i) {
        rules[i] = (mb_register_rule_t){MB_WRITE_UNICAST, 1U, 123U};
        write[7U + (2U * i) - 1U] = (uint8_t)i;
    }
    EXCHANGE(write, ack, true);
    TEST_ASSERT_EQUAL_HEX16(0xCAFEU, words[0]);
    for (size_t i = 1U; i <= 123U; ++i) TEST_ASSERT_EQUAL_UINT16(i, words[i]);
    TEST_ASSERT_EQUAL_HEX16(0xBEEFU, words[124]);
    TEST_ASSERT_EQUAL_HEX8(SENTINEL, response[8]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_sp_fc06_echo_and_fc03_readback);
    RUN_TEST(test_sp_inclusive_limits_and_illegal_value);
    RUN_TEST(test_sp_revoked_permission_still_allows_reads);
    RUN_TEST(test_sp_broadcast_writes_and_read_are_silent_and_ignored);
    RUN_TEST(test_sp_rejects_cross_boundary_write_and_unmapped_spaces);
    RUN_TEST(test_invalid_initial_sp_disables_previous_map);
    RUN_TEST(test_bad_crc_wrong_station_and_short_frame_do_not_write);
    RUN_TEST(test_unicast_write_needs_echo_capacity);
    RUN_TEST(test_fc04_uses_separate_input_window_and_offset);
    RUN_TEST(test_fc05_permission_and_fc01_unaligned_readback);
    RUN_TEST(test_fc10_checks_later_permission_and_range_before_first_write);
    RUN_TEST(test_explicit_broadcast_permission_is_per_destination);
    RUN_TEST(test_fc01_maximum_read_packs_the_last_bit);
    RUN_TEST(test_fc10_maximum_write_ends_at_last_mapped_word);
    return UNITY_END();
}
