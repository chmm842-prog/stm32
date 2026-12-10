#include "unity.h"
#include "modbus_rtu_rx.h"

#include <string.h>

static mb_rtu_rx_t receiver;

void setUp(void)
{
    mb_rtu_rx_init(&receiver);
}

void tearDown(void) { }

static size_t make_request(uint8_t *frame)
{
    static const uint8_t payload[] = {0x01U, MB_FC_READ_HOLDING, 0x00U, 0x00U, 0x00U, 0x01U};
    const uint16_t crc = mb_rtu_crc16(payload, sizeof(payload));

    (void)memcpy(frame, payload, sizeof(payload));
    frame[sizeof(payload)] = (uint8_t)(crc & 0x00FFU);
    frame[sizeof(payload) + 1U] = (uint8_t)(crc >> 8U);
    return sizeof(payload) + 2U;
}

void test_rx_collects_multiple_dma_idle_chunks_until_t3_5(void)
{
    static const uint8_t first[] = {0x01U, 0x03U, 0x00U};
    static const uint8_t second[] = {0x00U, 0x00U, 0x01U, 0x84U, 0x0AU};
    uint8_t frame[MB_RTU_RX_CAPACITY];
    size_t frame_length = 0U;

    TEST_ASSERT_EQUAL(MB_RTU_RX_OK, mb_rtu_rx_append(&receiver, first, sizeof(first)));
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK, mb_rtu_rx_append(&receiver, second, sizeof(second)));
    TEST_ASSERT_EQUAL(MB_RTU_RX_FRAME_READY, mb_rtu_rx_on_gap_timeout(&receiver));
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK,
                      mb_rtu_rx_take(&receiver, frame, sizeof(frame), &frame_length));
    TEST_ASSERT_EQUAL_UINT(8U, frame_length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(first, frame, sizeof(first));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(second, &frame[sizeof(first)], sizeof(second));
}

void test_rx_empty_t3_5_timeout_does_not_publish_a_frame(void)
{
    TEST_ASSERT_EQUAL(MB_RTU_RX_NO_FRAME, mb_rtu_rx_on_gap_timeout(&receiver));
}

void test_rx_three_completed_frames_queue_in_order_and_drops_whole_frame_when_full(void)
{
    uint8_t first[8];
    uint8_t second[8];
    uint8_t third[8];
    uint8_t fourth[8];
    uint8_t output[MB_RTU_RX_CAPACITY];
    size_t length = 0U;

    (void)memset(first, 0x11, sizeof(first));
    (void)memset(second, 0x22, sizeof(second));
    (void)memset(third, 0x33, sizeof(third));
    (void)memset(fourth, 0x44, sizeof(fourth));

    TEST_ASSERT_EQUAL(MB_RTU_RX_OK, mb_rtu_rx_append(&receiver, first, sizeof(first)));
    TEST_ASSERT_EQUAL(MB_RTU_RX_FRAME_READY, mb_rtu_rx_on_gap_timeout(&receiver));
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK, mb_rtu_rx_append(&receiver, second, sizeof(second)));
    TEST_ASSERT_EQUAL(MB_RTU_RX_FRAME_READY, mb_rtu_rx_on_gap_timeout(&receiver));
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK, mb_rtu_rx_append(&receiver, third, sizeof(third)));
    TEST_ASSERT_EQUAL(MB_RTU_RX_FRAME_READY, mb_rtu_rx_on_gap_timeout(&receiver));

    TEST_ASSERT_EQUAL(MB_RTU_RX_BUSY, mb_rtu_rx_append(&receiver, fourth, 4U));
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK,
                      mb_rtu_rx_take(&receiver, output, sizeof(output), &length));
    TEST_ASSERT_EQUAL_UINT(sizeof(first), length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(first, output, sizeof(first));

    TEST_ASSERT_EQUAL(MB_RTU_RX_BUSY, mb_rtu_rx_append(&receiver, &fourth[4], 4U));
    TEST_ASSERT_EQUAL(MB_RTU_RX_BUSY, mb_rtu_rx_on_gap_timeout(&receiver));

    TEST_ASSERT_EQUAL(MB_RTU_RX_OK,
                      mb_rtu_rx_take(&receiver, output, sizeof(output), &length));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(second, output, sizeof(second));
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK,
                      mb_rtu_rx_take(&receiver, output, sizeof(output), &length));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(third, output, sizeof(third));
    TEST_ASSERT_EQUAL(MB_RTU_RX_NO_FRAME,
                      mb_rtu_rx_take(&receiver, output, sizeof(output), &length));

    TEST_ASSERT_EQUAL(MB_RTU_RX_OK, mb_rtu_rx_append(&receiver, fourth, sizeof(fourth)));
    TEST_ASSERT_EQUAL(MB_RTU_RX_FRAME_READY, mb_rtu_rx_on_gap_timeout(&receiver));
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK,
                      mb_rtu_rx_take(&receiver, output, sizeof(output), &length));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(fourth, output, sizeof(fourth));
}

void test_rx_capacity_error_keeps_completed_frame_for_retry(void)
{
    uint8_t request[8];
    uint8_t output[8];
    size_t length = 0U;

    (void)make_request(request);
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK, mb_rtu_rx_append(&receiver, request, sizeof(request)));
    TEST_ASSERT_EQUAL(MB_RTU_RX_FRAME_READY, mb_rtu_rx_on_gap_timeout(&receiver));
    TEST_ASSERT_EQUAL(MB_RTU_RX_NO_CAPACITY,
                      mb_rtu_rx_take(&receiver, output, sizeof(output) - 1U, &length));
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK,
                      mb_rtu_rx_take(&receiver, output, sizeof(output), &length));
    TEST_ASSERT_EQUAL_UINT(sizeof(request), length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(request, output, sizeof(request));
}

void test_rx_oversized_candidate_is_discarded_until_t3_5_then_recovers(void)
{
    uint8_t oversized[MB_RTU_RX_CAPACITY + 1U];
    uint8_t request[8];
    uint8_t output[8];
    size_t length = 0U;

    (void)memset(oversized, 0xA5, sizeof(oversized));
    (void)make_request(request);
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK,
                      mb_rtu_rx_append(&receiver, oversized, MB_RTU_RX_CAPACITY));
    TEST_ASSERT_EQUAL(MB_RTU_RX_OVERFLOW,
                      mb_rtu_rx_append(&receiver, &oversized[MB_RTU_RX_CAPACITY], 1U));
    TEST_ASSERT_EQUAL(MB_RTU_RX_OVERFLOW,
                      mb_rtu_rx_append(&receiver, request, sizeof(request)));
    TEST_ASSERT_EQUAL(MB_RTU_RX_OVERFLOW, mb_rtu_rx_on_gap_timeout(&receiver));
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK, mb_rtu_rx_append(&receiver, request, sizeof(request)));
    TEST_ASSERT_EQUAL(MB_RTU_RX_FRAME_READY, mb_rtu_rx_on_gap_timeout(&receiver));
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK,
                      mb_rtu_rx_take(&receiver, output, sizeof(output), &length));
    TEST_ASSERT_EQUAL_UINT(sizeof(request), length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(request, output, sizeof(request));
}

void test_rx_residual_and_concatenated_adus_are_not_mistaken_for_valid_frames(void)
{
    uint8_t request[8];
    uint8_t candidate[MB_RTU_RX_CAPACITY];
    size_t length = 0U;
    mb_rtu_request_t parsed;

    (void)make_request(request);
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK, mb_rtu_rx_append(&receiver, request, 3U));
    TEST_ASSERT_EQUAL(MB_RTU_RX_FRAME_READY, mb_rtu_rx_on_gap_timeout(&receiver));
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK,
                      mb_rtu_rx_take(&receiver, candidate, sizeof(candidate), &length));
    TEST_ASSERT_EQUAL_UINT(3U, length);
    TEST_ASSERT_NOT_EQUAL(MB_RTU_PARSE_OK,
                          mb_rtu_parse_request(candidate, length, 0x01U, 0U, 0U, &parsed));

    TEST_ASSERT_EQUAL(MB_RTU_RX_OK, mb_rtu_rx_append(&receiver, request, sizeof(request)));
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK, mb_rtu_rx_append(&receiver, request, sizeof(request)));
    TEST_ASSERT_EQUAL(MB_RTU_RX_FRAME_READY, mb_rtu_rx_on_gap_timeout(&receiver));
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK,
                      mb_rtu_rx_take(&receiver, candidate, sizeof(candidate), &length));
    TEST_ASSERT_EQUAL_UINT(16U, length);
    TEST_ASSERT_NOT_EQUAL(MB_RTU_PARSE_OK,
                          mb_rtu_parse_request(candidate, length, 0x01U, 0U, 0U, &parsed));
}

void test_rx_rejects_invalid_arguments_without_changing_state(void)
{
    uint8_t request[8];
    uint8_t output[8];
    size_t length = 0U;

    (void)make_request(request);
    TEST_ASSERT_EQUAL(MB_RTU_RX_BAD_ARGUMENT, mb_rtu_rx_append(NULL, request, sizeof(request)));
    TEST_ASSERT_EQUAL(MB_RTU_RX_BAD_ARGUMENT, mb_rtu_rx_append(&receiver, NULL, 1U));
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK, mb_rtu_rx_append(&receiver, NULL, 0U));
    TEST_ASSERT_EQUAL(MB_RTU_RX_BAD_ARGUMENT, mb_rtu_rx_on_gap_timeout(NULL));
    TEST_ASSERT_EQUAL(MB_RTU_RX_BAD_ARGUMENT,
                      mb_rtu_rx_take(&receiver, output, sizeof(output), NULL));
    TEST_ASSERT_EQUAL(MB_RTU_RX_NO_FRAME,
                      mb_rtu_rx_take(&receiver, output, sizeof(output), &length));
}

static void test_rx_t1_5_boundary_and_t3_5_frame_boundary(void)
{
    uint8_t request[8];
    uint8_t output[8];
    size_t length = 0U;

    (void)make_request(request);
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK, mb_rtu_rx_append(&receiver, request, 3U));
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK, mb_rtu_rx_note_interchar_gap(&receiver, 750U));
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK, mb_rtu_rx_append(&receiver, &request[3], 5U));
    TEST_ASSERT_EQUAL(MB_RTU_RX_FRAME_READY, mb_rtu_rx_on_gap_timeout(&receiver));
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK, mb_rtu_rx_note_interchar_gap(&receiver, 1750U));
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK, mb_rtu_rx_take(&receiver, output, sizeof(output), &length));
    TEST_ASSERT_EQUAL_UINT(sizeof(request), length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(request, output, sizeof(request));
}

static void test_rx_late_resume_discards_until_t3_5_even_before_dma_delivers_bytes(void)
{
    const uint32_t late_gaps[] = {751U, 1749U};
    uint8_t request[8];
    uint8_t output[8];
    size_t length = 0U;

    (void)make_request(request);
    for (size_t i = 0U; i < sizeof(late_gaps)/sizeof(late_gaps[0]); ++i) {
        if (i == 0U) {
            TEST_ASSERT_EQUAL(MB_RTU_RX_OK, mb_rtu_rx_append(&receiver, request, 3U));
        }
        TEST_ASSERT_EQUAL(MB_RTU_RX_INTERCHAR_TIMEOUT,
                          mb_rtu_rx_note_interchar_gap(&receiver, late_gaps[i]));
        TEST_ASSERT_EQUAL(MB_RTU_RX_INTERCHAR_TIMEOUT,
                          mb_rtu_rx_append(&receiver, request, sizeof(request)));
        TEST_ASSERT_EQUAL(MB_RTU_RX_INTERCHAR_TIMEOUT, mb_rtu_rx_on_gap_timeout(&receiver));
        TEST_ASSERT_EQUAL(MB_RTU_RX_NO_FRAME,
                          mb_rtu_rx_take(&receiver, output, sizeof(output), &length));
    }
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK, mb_rtu_rx_append(&receiver, request, sizeof(request)));
    TEST_ASSERT_EQUAL(MB_RTU_RX_FRAME_READY, mb_rtu_rx_on_gap_timeout(&receiver));
    TEST_ASSERT_EQUAL(MB_RTU_RX_OK, mb_rtu_rx_take(&receiver, output, sizeof(output), &length));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(request, output, sizeof(request));
}

static void test_rx_timing_error_does_not_erase_queued_frames(void)
{
    uint8_t request[8];
    uint8_t output[8];
    size_t length = 0U;

    (void)make_request(request);
    for (size_t i = 0U; i < MB_RTU_RX_SLOT_COUNT; ++i) {
        TEST_ASSERT_EQUAL(MB_RTU_RX_OK, mb_rtu_rx_append(&receiver, request, sizeof(request)));
        TEST_ASSERT_EQUAL(MB_RTU_RX_FRAME_READY, mb_rtu_rx_on_gap_timeout(&receiver));
    }
    TEST_ASSERT_EQUAL(MB_RTU_RX_INTERCHAR_TIMEOUT,
                      mb_rtu_rx_note_interchar_gap(&receiver, 751U));
    TEST_ASSERT_EQUAL(MB_RTU_RX_INTERCHAR_TIMEOUT, mb_rtu_rx_on_gap_timeout(&receiver));
    for (size_t i = 0U; i < MB_RTU_RX_SLOT_COUNT; ++i) {
        TEST_ASSERT_EQUAL(MB_RTU_RX_OK, mb_rtu_rx_take(&receiver, output, sizeof(output), &length));
        TEST_ASSERT_EQUAL_UINT(sizeof(request), length);
        TEST_ASSERT_EQUAL_HEX8_ARRAY(request, output, sizeof(request));
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_rx_collects_multiple_dma_idle_chunks_until_t3_5);
    RUN_TEST(test_rx_empty_t3_5_timeout_does_not_publish_a_frame);
    RUN_TEST(test_rx_three_completed_frames_queue_in_order_and_drops_whole_frame_when_full);
    RUN_TEST(test_rx_capacity_error_keeps_completed_frame_for_retry);
    RUN_TEST(test_rx_oversized_candidate_is_discarded_until_t3_5_then_recovers);
    RUN_TEST(test_rx_residual_and_concatenated_adus_are_not_mistaken_for_valid_frames);
    RUN_TEST(test_rx_rejects_invalid_arguments_without_changing_state);
    RUN_TEST(test_rx_t1_5_boundary_and_t3_5_frame_boundary);
    RUN_TEST(test_rx_late_resume_discards_until_t3_5_even_before_dma_delivers_bytes);
    RUN_TEST(test_rx_timing_error_does_not_erase_queued_frames);
    return UNITY_END();
}
