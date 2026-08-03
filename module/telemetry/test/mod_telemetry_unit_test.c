/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "scp_unity.h"
#include "unity.h"

#include <internal/Mockfwk_core_internal.h>
#include <internal/telemetry.h>

#include <mod_telemetry.h>
#include <mod_timer.h>

#include <fwk_core.h>
#include <fwk_event.h>
#include <fwk_id.h>
#include <fwk_status.h>

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include UNIT_TEST_SRC

#define TEST_SOURCE_COUNT             2U
#define TEST_DE_COUNT                 2U
#define TEST_SHMTI_COUNT              2U
#define TEST_DEFAULT_SAMPLING_RATE_MS 1000U
#define TEST_UPDATED_SAMPLING_RATE_MS 2000U
#define TEST_UPDATED_SAMPLING_RATE_US (TEST_UPDATED_SAMPLING_RATE_MS * 1000U)

static uint32_t test_sampling_rates[] = {
    TEST_DEFAULT_SAMPLING_RATE_MS,
    TEST_UPDATED_SAMPLING_RATE_MS,
};
static struct mod_telemetry_config test_config = {
    .alarm_id = FWK_ID_SUB_ELEMENT_INIT(FWK_MODULE_IDX_TIMER, 0U, 0U),
    .num_intervals = 2U,
    .interval_format = MOD_TELEMETRY_UPDATE_INTERVALS_DISCRETE,
    .sampling_rates = test_sampling_rates,
};
static struct mod_telemetry_source_config test_source_config[TEST_SOURCE_COUNT];
static struct telemetry_source_context test_source_ctx[TEST_SOURCE_COUNT];
static struct telemetry_de_status test_de_status[TEST_SOURCE_COUNT]
                                                [TEST_DE_COUNT];
static struct mod_telemetry_de_desc test_de_desc[TEST_SOURCE_COUNT]
                                                [TEST_DE_COUNT];
static struct mod_telemetry_de_data test_de_data[TEST_DE_COUNT];
static struct telemetry_shmti_context test_shmti_ctx[TEST_SHMTI_COUNT];
static struct mod_telemetry_shmti_info test_shmti_info[TEST_SHMTI_COUNT];
static uint8_t test_shmti_mem[TEST_SHMTI_COUNT][64];
static uint64_t test_data[TEST_DE_COUNT];

static unsigned int alarm_start_count;
static unsigned int alarm_stop_count;
static uint32_t alarm_start_microseconds;
static void (*alarm_start_callback)(uintptr_t param);
static uintptr_t alarm_start_param;
static unsigned int put_event_count;
static int put_event_status;
static struct fwk_event put_event_last_event;
static unsigned int source_enable_count;
static unsigned int source_disable_count;
static unsigned int source_get_data_count;
static unsigned int shmti_free_count;
static unsigned int shmti_verify_count;
static unsigned int shmti_seq_inc_count;
static size_t shmti_alloc_bytes;
static int alarm_start_status;
static int alarm_stop_status;
static int source_enable_status;
static int source_disable_status;
static int source_get_data_status;
static int shmti_free_status;
static int shmti_verify_status;
static unsigned int shmti_verify_fail_call;

static int test_alarm_start(
    fwk_id_t alarm_id,
    uint32_t microseconds,
    enum mod_timer_alarm_type type,
    void (*callback)(uintptr_t param),
    uintptr_t param)
{
    alarm_start_count++;
    alarm_start_microseconds = microseconds;
    alarm_start_callback = callback;
    alarm_start_param = param;
    TEST_ASSERT_EQUAL(MOD_TIMER_ALARM_TYPE_PERIODIC, type);
    TEST_ASSERT_NOT_NULL(callback);

    return alarm_start_status;
}

static int test_alarm_stop(fwk_id_t alarm_id)
{
    alarm_stop_count++;

    return alarm_stop_status;
}

static const struct mod_timer_alarm_api test_alarm_api = {
    .start = test_alarm_start,
    .stop = test_alarm_stop,
};

static int test_source_disable(uint32_t de_index)
{
    source_disable_count++;
    TEST_ASSERT_LESS_THAN_UINT32(TEST_DE_COUNT, de_index);

    return source_disable_status;
}

static int test_source_enable(uint32_t de_index)
{
    source_enable_count++;
    TEST_ASSERT_LESS_THAN_UINT32(TEST_DE_COUNT, de_index);

    return source_enable_status;
}

static int test_get_de_fch_attr(
    uint32_t de_index,
    struct mod_telemetry_de_fch_attr *fch_attr)
{
    TEST_ASSERT_LESS_THAN_UINT32(TEST_DE_COUNT, de_index);
    memset(fch_attr, 0, sizeof(*fch_attr));

    return FWK_SUCCESS;
}

/* Provide source data to the telemetry update event tests. */
static int test_source_get_data(
    struct mod_telemetry_de_data **data_array,
    uint32_t num_des)
{
    source_get_data_count++;
    TEST_ASSERT_NOT_NULL(data_array);
    TEST_ASSERT_EQUAL_UINT32(test_source_ctx[0].de_enabled_count, num_des);

    if (source_get_data_status == FWK_SUCCESS) {
        *data_array = test_de_data;
    }

    return source_get_data_status;
}

static const struct mod_telemetry_driver_api test_source_api = {
    .get_de_fch_attr = test_get_de_fch_attr,
    .enable_de = test_source_enable,
    .disable_de = test_source_disable,
    .get_data = test_source_get_data,
};

/* Capture queued framework events for telemetry timer callback tests. */
static int test_fwk_put_event(struct fwk_event *event, int cmock_num_calls)
{
    put_event_count++;
    TEST_ASSERT_NOT_NULL(event);
    put_event_last_event = *event;

    return put_event_status;
}

int shmti_create(struct telemetry_shmti_context *shmti_ctx)
{
    return FWK_SUCCESS;
}

int shmti_verify_no_payload_allocations(
    const struct telemetry_shmti_context *shmti_ctx)
{
    shmti_verify_count++;
    if ((shmti_verify_fail_call != 0U) &&
        (shmti_verify_count == shmti_verify_fail_call)) {
        return shmti_verify_status;
    }

    return FWK_SUCCESS;
}

int shmti_alloc_pool(
    struct telemetry_shmti_context *shmti_ctx,
    size_t bytes_to_be_allocated,
    uint32_t *offset)
{
    shmti_alloc_bytes = bytes_to_be_allocated;
    if (offset != NULL) {
        *offset = 16U;
    }

    return FWK_SUCCESS;
}

int shmti_free_pool(
    struct telemetry_shmti_context *shmti_ctx,
    size_t bytes_allocated,
    uint32_t offset)
{
    shmti_free_count++;

    return shmti_free_status;
}

int shmti_seq_inc(const struct telemetry_shmti_context *shmti_ctx)
{
    shmti_seq_inc_count++;

    return FWK_SUCCESS;
}

static telemetry_de_handle_st test_de_handle(
    uint8_t source_index,
    uint8_t de_index)
{
    telemetry_de_handle_st handle = {
        .valid = 1U,
        .source_index = source_index,
        .group_index = 0U,
        .de_offset_index = de_index,
    };

    return handle;
}

void setUp(void)
{
    unsigned int source_idx;
    unsigned int de_idx;

    memset(&telemetry_ctx, 0, sizeof(telemetry_ctx));
    memset(test_source_config, 0, sizeof(test_source_config));
    memset(test_source_ctx, 0, sizeof(test_source_ctx));
    memset(test_de_status, 0, sizeof(test_de_status));
    memset(test_de_desc, 0, sizeof(test_de_desc));
    memset(test_de_data, 0, sizeof(test_de_data));
    memset(test_shmti_ctx, 0, sizeof(test_shmti_ctx));
    memset(test_shmti_info, 0, sizeof(test_shmti_info));
    memset(test_shmti_mem, 0, sizeof(test_shmti_mem));
    memset(test_data, 0, sizeof(test_data));
    memset(&put_event_last_event, 0, sizeof(put_event_last_event));

    alarm_start_count = 0U;
    alarm_stop_count = 0U;
    alarm_start_microseconds = 0U;
    alarm_start_callback = NULL;
    alarm_start_param = 0U;
    put_event_count = 0U;
    put_event_status = FWK_SUCCESS;
    source_enable_count = 0U;
    source_disable_count = 0U;
    source_get_data_count = 0U;
    shmti_free_count = 0U;
    shmti_verify_count = 0U;
    shmti_seq_inc_count = 0U;
    shmti_alloc_bytes = 0U;
    alarm_start_status = FWK_SUCCESS;
    alarm_stop_status = FWK_SUCCESS;
    source_enable_status = FWK_SUCCESS;
    source_disable_status = FWK_SUCCESS;
    source_get_data_status = FWK_SUCCESS;
    shmti_free_status = FWK_SUCCESS;
    shmti_verify_status = FWK_E_DEVICE;
    shmti_verify_fail_call = 0U;

    __fwk_put_event_Stub(test_fwk_put_event);

    telemetry_ctx.config = &test_config;
    telemetry_ctx.alarm_api = &test_alarm_api;
    telemetry_ctx.num_sources = TEST_SOURCE_COUNT;
    telemetry_ctx.source_ctx_table = test_source_ctx;
    telemetry_ctx.shmti_count = TEST_SHMTI_COUNT;
    telemetry_ctx.shmti_ctx_table = test_shmti_ctx;

    for (de_idx = 0U; de_idx < TEST_SHMTI_COUNT; ++de_idx) {
        test_shmti_info[de_idx].shmti_id = de_idx;
        test_shmti_info[de_idx].start_addr = (uintptr_t)test_shmti_mem[de_idx];
        test_shmti_info[de_idx].length = sizeof(test_shmti_mem[de_idx]);
        test_shmti_ctx[de_idx].shmti_info = &test_shmti_info[de_idx];
    }

    for (source_idx = 0U; source_idx < TEST_SOURCE_COUNT; ++source_idx) {
        test_source_ctx[source_idx].config = &test_source_config[source_idx];
        test_source_ctx[source_idx].api = &test_source_api;
        test_source_ctx[source_idx].num_de = TEST_DE_COUNT;
        test_source_ctx[source_idx].de_list = test_de_desc[source_idx];
        test_source_ctx[source_idx].de_status_list = test_de_status[source_idx];
        test_source_ctx[source_idx].index = source_idx;

        for (de_idx = 0U; de_idx < TEST_DE_COUNT; ++de_idx) {
            test_de_desc[source_idx][de_idx].de_id =
                (source_idx * TEST_DE_COUNT) + de_idx + 1U;
            test_de_desc[source_idx][de_idx].de_data_size = 8U;
        }
    }

    for (de_idx = 0U; de_idx < TEST_DE_COUNT; ++de_idx) {
        test_data[de_idx] = 0xA5A50000U + de_idx;
        test_de_data[de_idx].source_de_index = de_idx;
        test_de_data[de_idx].data_qword_count = 1U;
        test_de_data[de_idx].data = &test_data[de_idx];
    }
}

void tearDown(void)
{
}

/* Verify every line of a timestamped multi-line DE uses timestamp metadata. */
void test_write_de_metadata_marks_all_multiline_de_lines_timestamped(void)
{
    uint32_t metadata_buffer[16];
    uint32_t *first_metadata = &metadata_buffer[0];
    uint32_t *second_metadata = (uint32_t *)((uint8_t *)metadata_buffer +
                                             MOD_TELEMETRY_DE_LINE_SIZE_TS);

    memset(metadata_buffer, 0xA5, sizeof(metadata_buffer));

    write_de_meta_data(
        metadata_buffer, MOD_TELEMETRY_DE_DATA_SIZE_PER_LINE * 2U, true, false);

    TEST_ASSERT_EQUAL_HEX32(
        METADATA_BUILD(false, false, true, true), *first_metadata);
    TEST_ASSERT_EQUAL_HEX32(
        METADATA_BUILD(false, false, true, true), *second_metadata);
}

/* Verify a partial qword payload still reserves a complete TDCF line. */
void test_write_de_metadata_rounds_partial_payload_to_next_line(void)
{
    uint32_t metadata_buffer[18];
    uint32_t *first_metadata = &metadata_buffer[0];
    uint32_t *second_metadata = (uint32_t *)((uint8_t *)metadata_buffer +
                                             MOD_TELEMETRY_DE_LINE_SIZE_TS);
    uint32_t *third_metadata =
        (uint32_t *)((uint8_t *)metadata_buffer +
                     (MOD_TELEMETRY_DE_LINE_SIZE_TS * 2U));

    memset(metadata_buffer, 0xA5, sizeof(metadata_buffer));

    write_de_meta_data(
        metadata_buffer, MOD_TELEMETRY_DE_DATA_SIZE_PER_LINE + 1U, true, false);

    TEST_ASSERT_EQUAL_HEX32(
        METADATA_BUILD(false, false, true, true), *first_metadata);
    TEST_ASSERT_EQUAL_HEX32(
        METADATA_BUILD(false, false, true, true), *second_metadata);
    TEST_ASSERT_EQUAL_HEX32(0xA5A5A5A5U, *third_metadata);
}

/* Verify line timestamp mode allocates timestamped space for every DE line. */
void test_enable_line_ts_multiline_de_allocates_all_lines_as_timestamped(void)
{
    int status;
    telemetry_de_handle_st handle;
    uint32_t de_offset;
    uint32_t blk_ts_offset;

    test_de_desc[0][0].de_data_size = MOD_TELEMETRY_DE_DATA_SIZE_PER_LINE * 2U;

    status = telemetry_enable_de_ts(
        test_de_desc[0][0].de_id,
        test_shmti_info[0].shmti_id,
        &handle,
        &de_offset,
        &blk_ts_offset);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(
        MOD_TELEMETRY_DE_LINE_SIZE_TS * 2U, shmti_alloc_bytes);
}

/* Verify partial line timestamp payloads allocate complete timestamped lines.
 */
void test_enable_line_ts_partial_de_allocates_complete_timestamped_lines(void)
{
    int status;
    telemetry_de_handle_st handle;
    uint32_t de_offset;
    uint32_t blk_ts_offset;

    test_de_desc[0][0].de_data_size = MOD_TELEMETRY_DE_DATA_SIZE_PER_LINE + 1U;

    status = telemetry_enable_de_ts(
        test_de_desc[0][0].de_id,
        test_shmti_info[0].shmti_id,
        &handle,
        &de_offset,
        &blk_ts_offset);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(
        MOD_TELEMETRY_DE_LINE_SIZE_TS * 2U, shmti_alloc_bytes);
}

/* Verify every line of a timestamped multi-line DE carries the same timestamp.
 */
void test_write_de_data_repeats_timestamp_for_multiline_de(void)
{
    const uint64_t timestamp = 0x1122334455667788ULL;
    struct de_ts_line *first_line = (struct de_ts_line *)test_shmti_mem[0];
    struct de_ts_line *second_line =
        (struct de_ts_line *)(test_shmti_mem[0] +
                              MOD_TELEMETRY_DE_LINE_SIZE_TS);

    test_source_ctx[0].de_data_list = test_de_data;
    test_de_desc[0][0].de_id = 0xAAU;
    test_de_data[0].source_de_index = 0U;
    test_de_data[0].data_qword_count = 2U;
    test_de_data[0].data = test_data;
    test_de_data[0].timestamp = timestamp;
    test_data[0] = 0x1111222233334444ULL;
    test_data[1] = 0x5555666677778888ULL;
    test_de_status[0][0].ts_enabled = true;
    test_de_status[0][0].curr_shmti_ctx = &test_shmti_ctx[0];
    test_de_status[0][0].shmti_de_offset = 0U;

    write_de_data(&test_source_ctx[0], 0U);

    TEST_ASSERT_EQUAL_HEX32(
        METADATA_BUILD(false, false, true, false), first_line->metadata);
    TEST_ASSERT_EQUAL_HEX32(
        METADATA_BUILD(false, false, true, false), second_line->metadata);
    TEST_ASSERT_EQUAL_UINT32(0xAAU, first_line->id);
    TEST_ASSERT_EQUAL_UINT32(0xAAU, second_line->id);
    TEST_ASSERT_EQUAL_HEX32(LO32(test_data[0]), first_line->data_low);
    TEST_ASSERT_EQUAL_HEX32(HI32(test_data[0]), first_line->data_high);
    TEST_ASSERT_EQUAL_HEX32(LO32(test_data[1]), second_line->data_low);
    TEST_ASSERT_EQUAL_HEX32(HI32(test_data[1]), second_line->data_high);
    TEST_ASSERT_EQUAL_HEX32(LO32(timestamp), first_line->timestamp_low);
    TEST_ASSERT_EQUAL_HEX32(HI32(timestamp), first_line->timestamp_high);
    TEST_ASSERT_EQUAL_HEX32(LO32(timestamp), second_line->timestamp_low);
    TEST_ASSERT_EQUAL_HEX32(HI32(timestamp), second_line->timestamp_high);
}

/* Verify telemetry can be enabled without starting an empty update timer. */
void test_telemetry_enable_without_de_does_not_start_timer(void)
{
    int status = telemetry_enable();

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_TRUE(telemetry_ctx.telemetry_enabled);
    TEST_ASSERT_FALSE(telemetry_ctx.is_telemetry_update_ongoing);
    TEST_ASSERT_EQUAL_UINT32(
        TEST_DEFAULT_SAMPLING_RATE_MS,
        telemetry_ctx.current_sampling_rate_msecs);
    TEST_ASSERT_EQUAL_UINT32(0U, alarm_start_count);
}

/* Verify enabling the first DE starts updates when telemetry is enabled. */
void test_enable_first_de_starts_timer(void)
{
    int status;
    telemetry_de_handle_st handle;
    uint32_t de_offset;
    uint32_t blk_ts_offset;

    status = telemetry_enable();
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = telemetry_enable_de_non_ts(
        test_de_desc[0][0].de_id,
        test_shmti_info[0].shmti_id,
        &handle,
        &de_offset,
        &blk_ts_offset);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(1U, source_enable_count);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_start_count);
    TEST_ASSERT_TRUE(telemetry_ctx.is_telemetry_update_ongoing);
}

/* Verify enabling an additional DE does not restart periodic updates. */
void test_enable_additional_de_does_not_restart_timer(void)
{
    int status;
    telemetry_de_handle_st handle;
    uint32_t de_offset;
    uint32_t blk_ts_offset;

    status = telemetry_enable();
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    status = telemetry_enable_de_non_ts(
        test_de_desc[0][0].de_id,
        test_shmti_info[0].shmti_id,
        &handle,
        &de_offset,
        &blk_ts_offset);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = telemetry_enable_de_non_ts(
        test_de_desc[0][1].de_id,
        test_shmti_info[0].shmti_id,
        &handle,
        &de_offset,
        &blk_ts_offset);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(2U, source_enable_count);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_start_count);
}

/* Verify enabling telemetry with a DE starts one periodic timer. */
void test_telemetry_enable_with_de_starts_timer(void)
{
    int status;

    telemetry_ctx.total_de_enabled_count = 1U;

    status = telemetry_enable();

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_TRUE(telemetry_ctx.telemetry_enabled);
    TEST_ASSERT_TRUE(telemetry_ctx.is_telemetry_update_ongoing);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_start_count);
    TEST_ASSERT_EQUAL_UINT32(1000000U, alarm_start_microseconds);
}

/* Verify repeated telemetry enable does not start another timer. */
void test_telemetry_enable_repeated_call_succeeds(void)
{
    int status;

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.is_telemetry_update_ongoing = true;

    status = telemetry_enable();

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(0U, alarm_start_count);
}

/* Verify a timer start failure rolls back the telemetry enable state. */
void test_telemetry_enable_propagates_timer_start_failure(void)
{
    int status;

    telemetry_ctx.total_de_enabled_count = 1U;
    alarm_start_status = FWK_E_DEVICE;

    status = telemetry_enable();

    TEST_ASSERT_EQUAL(FWK_E_DEVICE, status);
    TEST_ASSERT_FALSE(telemetry_ctx.telemetry_enabled);
    TEST_ASSERT_FALSE(telemetry_ctx.is_telemetry_update_ongoing);
}

/* Verify the timer start helper rejects every invalid runtime state. */
void test_start_telemetry_update_rejects_invalid_state(void)
{
    telemetry_ctx.current_sampling_rate_msecs = TEST_DEFAULT_SAMPLING_RATE_MS;
    telemetry_ctx.total_de_enabled_count = 1U;

    TEST_ASSERT_EQUAL(
        FWK_E_STATE, start_telemetry_update(TEST_DEFAULT_SAMPLING_RATE_MS));

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.is_telemetry_update_ongoing = true;
    TEST_ASSERT_EQUAL(
        FWK_E_STATE, start_telemetry_update(TEST_DEFAULT_SAMPLING_RATE_MS));

    telemetry_ctx.is_telemetry_update_ongoing = false;
    telemetry_ctx.total_de_enabled_count = 0U;
    TEST_ASSERT_EQUAL(
        FWK_E_STATE, start_telemetry_update(TEST_DEFAULT_SAMPLING_RATE_MS));

    telemetry_ctx.total_de_enabled_count = 1U;
    telemetry_ctx.alarm_api = NULL;
    TEST_ASSERT_EQUAL(
        FWK_E_STATE, start_telemetry_update(TEST_DEFAULT_SAMPLING_RATE_MS));
    TEST_ASSERT_EQUAL_UINT32(0U, alarm_start_count);
}

/* Verify the timer callback queues one telemetry update event. */
void test_timer_callback_queues_update_event(void)
{
    int status;

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.total_de_enabled_count = 1U;

    status = start_telemetry_update(TEST_DEFAULT_SAMPLING_RATE_MS);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    alarm_start_callback(alarm_start_param);

    TEST_ASSERT_EQUAL_UINT32(1U, put_event_count);
    TEST_ASSERT_TRUE(telemetry_ctx.is_update_event_pending);
    TEST_ASSERT_EQUAL_UINT32(
        MOD_TELEMETRY_EVENT_IDX_UPDATE,
        put_event_last_event.id.event.event_idx);
    TEST_ASSERT_EQUAL_UINT32(
        FWK_MODULE_IDX_TELEMETRY,
        put_event_last_event.source_id.common.module_idx);
    TEST_ASSERT_EQUAL_UINT32(
        FWK_MODULE_IDX_TELEMETRY,
        put_event_last_event.target_id.common.module_idx);
}

/* Verify another timer tick is ignored while an update event is pending. */
void test_timer_callback_skips_duplicate_update_event(void)
{
    int status;

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.total_de_enabled_count = 1U;

    status = start_telemetry_update(TEST_DEFAULT_SAMPLING_RATE_MS);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    alarm_start_callback(alarm_start_param);
    alarm_start_callback(alarm_start_param);

    TEST_ASSERT_EQUAL_UINT32(1U, put_event_count);
    TEST_ASSERT_TRUE(telemetry_ctx.is_update_event_pending);
}

/* Verify an event queue failure allows a later timer tick to retry. */
void test_timer_callback_clears_pending_on_queue_failure(void)
{
    int status;

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.total_de_enabled_count = 1U;
    put_event_status = FWK_E_NOMEM;

    status = start_telemetry_update(TEST_DEFAULT_SAMPLING_RATE_MS);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    alarm_start_callback(alarm_start_param);

    TEST_ASSERT_EQUAL_UINT32(1U, put_event_count);
    TEST_ASSERT_FALSE(telemetry_ctx.is_update_event_pending);
}

/* Verify an update event is ignored if telemetry stopped before handling. */
void test_update_event_exits_after_telemetry_stop(void)
{
    int status;

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.total_de_enabled_count = 1U;
    status = start_telemetry_update(TEST_DEFAULT_SAMPLING_RATE_MS);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    alarm_start_callback(alarm_start_param);

    telemetry_ctx.telemetry_enabled = false;
    telemetry_ctx.is_telemetry_update_ongoing = false;

    status = telemetry_process_event(&put_event_last_event, NULL);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(0U, source_get_data_count);
    TEST_ASSERT_FALSE(telemetry_ctx.is_update_event_pending);
}

/* Verify data collection and SHMTI writes run from event handling. */
void test_update_event_collects_data_and_writes_shmti(void)
{
    int status;

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.total_de_enabled_count = 1U;
    test_source_ctx[0].de_enabled_count = 1U;
    test_de_status[0][0].curr_shmti_ctx = &test_shmti_ctx[0];
    test_de_status[0][0].shmti_de_offset = 16U;

    status = start_telemetry_update(TEST_DEFAULT_SAMPLING_RATE_MS);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    alarm_start_callback(alarm_start_param);

    status = telemetry_process_event(&put_event_last_event, NULL);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(1U, source_get_data_count);
    TEST_ASSERT_EQUAL_UINT32(TEST_SHMTI_COUNT * 2U, shmti_seq_inc_count);
    TEST_ASSERT_FALSE(telemetry_ctx.is_update_event_pending);
}

/* Verify disabling the final inactive DE does not stop an idle timer. */
void test_disable_final_de_with_inactive_timer_does_not_stop_timer(void)
{
    int status;
    telemetry_de_handle_st handle = test_de_handle(0U, 0U);

    telemetry_ctx.total_de_enabled_count = 1U;
    test_source_ctx[0].de_enabled_count = 1U;
    test_de_status[0][0].ts_enabled = true;
    test_de_status[0][0].curr_shmti_ctx = &test_shmti_ctx[0];
    test_de_status[0][0].shmti_de_offset = 16U;

    status = telemetry_disable_de(handle);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(0U, alarm_stop_count);
    TEST_ASSERT_EQUAL_UINT32(1U, source_disable_count);
    TEST_ASSERT_EQUAL_UINT32(1U, shmti_free_count);
    TEST_ASSERT_FALSE(test_de_status[0][0].ts_enabled);
    TEST_ASSERT_NULL(test_de_status[0][0].curr_shmti_ctx);
    TEST_ASSERT_EQUAL_UINT32(0U, test_de_status[0][0].shmti_de_offset);
}

/* Verify disabling the final active DE stops periodic updates. */
void test_disable_final_de_with_active_timer_stops_timer(void)
{
    int status;
    telemetry_de_handle_st handle = test_de_handle(0U, 0U);

    telemetry_ctx.total_de_enabled_count = 1U;
    telemetry_ctx.is_telemetry_update_ongoing = true;
    test_source_ctx[0].de_enabled_count = 1U;
    test_de_status[0][0].curr_shmti_ctx = &test_shmti_ctx[0];
    test_de_status[0][0].shmti_de_offset = 16U;

    status = telemetry_disable_de(handle);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_stop_count);
    TEST_ASSERT_FALSE(telemetry_ctx.is_telemetry_update_ongoing);
}

/* Verify disabling a non-final DE leaves the active timer running. */
void test_disable_non_final_de_keeps_timer_running(void)
{
    int status;
    telemetry_de_handle_st handle = test_de_handle(0U, 0U);

    telemetry_ctx.total_de_enabled_count = 2U;
    telemetry_ctx.is_telemetry_update_ongoing = true;
    test_source_ctx[0].de_enabled_count = 2U;
    test_de_status[0][0].curr_shmti_ctx = &test_shmti_ctx[0];
    test_de_status[0][0].shmti_de_offset = 16U;

    status = telemetry_disable_de(handle);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(0U, alarm_stop_count);
    TEST_ASSERT_TRUE(telemetry_ctx.is_telemetry_update_ongoing);
}

/* Verify a final-DE timer-stop failure leaves the DE unchanged for retry. */
void test_disable_final_de_timer_stop_failure_preserves_de_state(void)
{
    int status;
    telemetry_de_handle_st handle = test_de_handle(0U, 0U);

    telemetry_ctx.total_de_enabled_count = 1U;
    telemetry_ctx.is_telemetry_update_ongoing = true;
    test_source_ctx[0].de_enabled_count = 1U;
    test_de_status[0][0].curr_shmti_ctx = &test_shmti_ctx[0];
    test_de_status[0][0].shmti_de_offset = 16U;
    alarm_stop_status = FWK_E_DEVICE;

    status = telemetry_disable_de(handle);

    TEST_ASSERT_EQUAL(FWK_E_DEVICE, status);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_stop_count);
    TEST_ASSERT_EQUAL_UINT32(0U, source_disable_count);
    TEST_ASSERT_EQUAL_UINT32(0U, shmti_free_count);
    TEST_ASSERT_TRUE(telemetry_ctx.is_telemetry_update_ongoing);
    TEST_ASSERT_EQUAL_UINT32(1U, telemetry_ctx.total_de_enabled_count);
    TEST_ASSERT_EQUAL_UINT32(1U, test_source_ctx[0].de_enabled_count);
    TEST_ASSERT_EQUAL_PTR(
        &test_shmti_ctx[0], test_de_status[0][0].curr_shmti_ctx);
    TEST_ASSERT_EQUAL_UINT32(16U, test_de_status[0][0].shmti_de_offset);
}

/* Verify final-DE removal succeeds when a failed timer stop is retried. */
void test_disable_final_de_retries_after_timer_stop_failure(void)
{
    int status;
    telemetry_de_handle_st handle = test_de_handle(0U, 0U);

    telemetry_ctx.total_de_enabled_count = 1U;
    telemetry_ctx.is_telemetry_update_ongoing = true;
    test_source_ctx[0].de_enabled_count = 1U;
    test_de_status[0][0].curr_shmti_ctx = &test_shmti_ctx[0];
    test_de_status[0][0].shmti_de_offset = 16U;
    alarm_stop_status = FWK_E_DEVICE;

    status = telemetry_disable_de(handle);
    TEST_ASSERT_EQUAL(FWK_E_DEVICE, status);

    alarm_stop_status = FWK_SUCCESS;
    status = telemetry_disable_de(handle);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(2U, alarm_stop_count);
    TEST_ASSERT_EQUAL_UINT32(1U, source_disable_count);
    TEST_ASSERT_EQUAL_UINT32(1U, shmti_free_count);
    TEST_ASSERT_FALSE(telemetry_ctx.is_telemetry_update_ongoing);
    TEST_ASSERT_EQUAL_UINT32(0U, telemetry_ctx.total_de_enabled_count);
    TEST_ASSERT_EQUAL_UINT32(0U, test_source_ctx[0].de_enabled_count);
    TEST_ASSERT_NULL(test_de_status[0][0].curr_shmti_ctx);
}

/* Verify a final-DE source failure restores periodic telemetry updates. */
void test_disable_final_de_source_failure_restores_timer(void)
{
    int status;
    telemetry_de_handle_st handle = test_de_handle(0U, 0U);

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.current_sampling_rate_msecs = TEST_DEFAULT_SAMPLING_RATE_MS;
    telemetry_ctx.total_de_enabled_count = 1U;
    telemetry_ctx.is_telemetry_update_ongoing = true;
    test_source_ctx[0].de_enabled_count = 1U;
    test_de_status[0][0].curr_shmti_ctx = &test_shmti_ctx[0];
    test_de_status[0][0].shmti_de_offset = 16U;
    source_disable_status = FWK_E_DEVICE;

    status = telemetry_disable_de(handle);

    TEST_ASSERT_EQUAL(FWK_E_DEVICE, status);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_stop_count);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_start_count);
    TEST_ASSERT_EQUAL_UINT32(1U, source_disable_count);
    TEST_ASSERT_EQUAL_UINT32(0U, shmti_free_count);
    TEST_ASSERT_TRUE(telemetry_ctx.is_telemetry_update_ongoing);
    TEST_ASSERT_EQUAL_UINT32(1U, telemetry_ctx.total_de_enabled_count);
}

/* Verify a final-DE SHMTI failure restores its source and periodic updates. */
void test_disable_final_de_shmti_failure_restores_source_and_timer(void)
{
    int status;
    telemetry_de_handle_st handle = test_de_handle(0U, 0U);

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.current_sampling_rate_msecs = TEST_DEFAULT_SAMPLING_RATE_MS;
    telemetry_ctx.total_de_enabled_count = 1U;
    telemetry_ctx.is_telemetry_update_ongoing = true;
    test_source_ctx[0].de_enabled_count = 1U;
    test_de_status[0][0].curr_shmti_ctx = &test_shmti_ctx[0];
    test_de_status[0][0].shmti_de_offset = 16U;
    shmti_free_status = FWK_E_DEVICE;

    status = telemetry_disable_de(handle);

    TEST_ASSERT_EQUAL(FWK_E_DEVICE, status);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_stop_count);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_start_count);
    TEST_ASSERT_EQUAL_UINT32(1U, source_disable_count);
    TEST_ASSERT_EQUAL_UINT32(1U, source_enable_count);
    TEST_ASSERT_EQUAL_UINT32(1U, shmti_free_count);
    TEST_ASSERT_TRUE(telemetry_ctx.is_telemetry_update_ongoing);
    TEST_ASSERT_EQUAL_UINT32(1U, telemetry_ctx.total_de_enabled_count);
    TEST_ASSERT_EQUAL_PTR(
        &test_shmti_ctx[0], test_de_status[0][0].curr_shmti_ctx);
}

/* Verify a source-restore failure leaves the final DE available for retry. */
void test_disable_final_de_source_restore_failure_reports_state_error(void)
{
    int status;
    telemetry_de_handle_st handle = test_de_handle(0U, 0U);

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.current_sampling_rate_msecs = TEST_DEFAULT_SAMPLING_RATE_MS;
    telemetry_ctx.total_de_enabled_count = 1U;
    telemetry_ctx.is_telemetry_update_ongoing = true;
    test_source_ctx[0].de_enabled_count = 1U;
    test_de_status[0][0].curr_shmti_ctx = &test_shmti_ctx[0];
    test_de_status[0][0].shmti_de_offset = 16U;
    shmti_free_status = FWK_E_DEVICE;
    source_enable_status = FWK_E_DEVICE;

    status = telemetry_disable_de(handle);

    TEST_ASSERT_EQUAL(FWK_E_STATE, status);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_stop_count);
    TEST_ASSERT_EQUAL_UINT32(0U, alarm_start_count);
    TEST_ASSERT_EQUAL_UINT32(1U, source_disable_count);
    TEST_ASSERT_EQUAL_UINT32(1U, source_enable_count);
    TEST_ASSERT_EQUAL_UINT32(1U, shmti_free_count);
    TEST_ASSERT_FALSE(telemetry_ctx.is_telemetry_update_ongoing);
    TEST_ASSERT_EQUAL_UINT32(1U, telemetry_ctx.total_de_enabled_count);
    TEST_ASSERT_EQUAL_UINT32(1U, test_source_ctx[0].de_enabled_count);
    TEST_ASSERT_EQUAL_PTR(
        &test_shmti_ctx[0], test_de_status[0][0].curr_shmti_ctx);
}

/* Verify a timer-restore failure is reported as an invalid runtime state. */
void test_disable_final_de_timer_restore_failure_reports_state_error(void)
{
    int status;
    telemetry_de_handle_st handle = test_de_handle(0U, 0U);

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.current_sampling_rate_msecs = TEST_DEFAULT_SAMPLING_RATE_MS;
    telemetry_ctx.total_de_enabled_count = 1U;
    telemetry_ctx.is_telemetry_update_ongoing = true;
    test_source_ctx[0].de_enabled_count = 1U;
    test_de_status[0][0].curr_shmti_ctx = &test_shmti_ctx[0];
    test_de_status[0][0].shmti_de_offset = 16U;
    source_disable_status = FWK_E_DEVICE;
    alarm_start_status = FWK_E_DEVICE;

    status = telemetry_disable_de(handle);

    TEST_ASSERT_EQUAL(FWK_E_STATE, status);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_stop_count);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_start_count);
    TEST_ASSERT_EQUAL_UINT32(1U, source_disable_count);
    TEST_ASSERT_EQUAL_UINT32(0U, shmti_free_count);
    TEST_ASSERT_FALSE(telemetry_ctx.is_telemetry_update_ongoing);
    TEST_ASSERT_EQUAL_UINT32(1U, telemetry_ctx.total_de_enabled_count);
    TEST_ASSERT_EQUAL_UINT32(1U, test_source_ctx[0].de_enabled_count);
}

/* Verify non-final SHMTI failure restores only the affected source DE. */
void test_disable_non_final_de_shmti_failure_restores_source(void)
{
    int status;
    telemetry_de_handle_st handle = test_de_handle(0U, 0U);

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.current_sampling_rate_msecs = TEST_DEFAULT_SAMPLING_RATE_MS;
    telemetry_ctx.total_de_enabled_count = 2U;
    telemetry_ctx.is_telemetry_update_ongoing = true;
    test_source_ctx[0].de_enabled_count = 2U;
    test_de_status[0][0].curr_shmti_ctx = &test_shmti_ctx[0];
    test_de_status[0][0].shmti_de_offset = 16U;
    shmti_free_status = FWK_E_DEVICE;

    status = telemetry_disable_de(handle);

    TEST_ASSERT_EQUAL(FWK_E_DEVICE, status);
    TEST_ASSERT_EQUAL_UINT32(0U, alarm_stop_count);
    TEST_ASSERT_EQUAL_UINT32(0U, alarm_start_count);
    TEST_ASSERT_EQUAL_UINT32(1U, source_disable_count);
    TEST_ASSERT_EQUAL_UINT32(1U, source_enable_count);
    TEST_ASSERT_EQUAL_UINT32(1U, shmti_free_count);
    TEST_ASSERT_TRUE(telemetry_ctx.is_telemetry_update_ongoing);
    TEST_ASSERT_EQUAL_UINT32(2U, telemetry_ctx.total_de_enabled_count);
    TEST_ASSERT_EQUAL_UINT32(2U, test_source_ctx[0].de_enabled_count);
    TEST_ASSERT_EQUAL_PTR(
        &test_shmti_ctx[0], test_de_status[0][0].curr_shmti_ctx);
}

/* Verify DE configuration and removal work while telemetry is disabled. */
void test_configure_and_disable_de_while_telemetry_disabled(void)
{
    int status;
    telemetry_de_handle_st handle;
    uint32_t de_offset;
    uint32_t blk_ts_offset;

    status = telemetry_enable_de_non_ts(
        test_de_desc[0][0].de_id,
        test_shmti_info[0].shmti_id,
        &handle,
        &de_offset,
        &blk_ts_offset);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = telemetry_disable_de(handle);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(0U, alarm_start_count);
    TEST_ASSERT_EQUAL_UINT32(0U, alarm_stop_count);
    TEST_ASSERT_EQUAL_UINT32(0U, telemetry_ctx.total_de_enabled_count);
}

/* Verify a rate change restarts only an active periodic timer. */
void test_set_sampling_rate_restarts_active_timer(void)
{
    int status;

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.is_telemetry_update_ongoing = true;
    telemetry_ctx.total_de_enabled_count = 1U;
    telemetry_ctx.current_sampling_rate_msecs = TEST_DEFAULT_SAMPLING_RATE_MS;

    status = set_sampling_rate(TEST_UPDATED_SAMPLING_RATE_MS);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_stop_count);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_start_count);
    TEST_ASSERT_EQUAL_UINT32(
        TEST_UPDATED_SAMPLING_RATE_US, alarm_start_microseconds);
    TEST_ASSERT_TRUE(telemetry_ctx.is_telemetry_update_ongoing);
    TEST_ASSERT_EQUAL_UINT32(
        TEST_UPDATED_SAMPLING_RATE_MS,
        telemetry_ctx.current_sampling_rate_msecs);
}

/* Verify a rate change does not start an inactive periodic timer. */
void test_set_sampling_rate_does_not_start_inactive_timer(void)
{
    int status;

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.current_sampling_rate_msecs = TEST_DEFAULT_SAMPLING_RATE_MS;

    status = set_sampling_rate(TEST_UPDATED_SAMPLING_RATE_MS);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(0U, alarm_stop_count);
    TEST_ASSERT_EQUAL_UINT32(0U, alarm_start_count);
    TEST_ASSERT_EQUAL_UINT32(
        TEST_UPDATED_SAMPLING_RATE_MS,
        telemetry_ctx.current_sampling_rate_msecs);
}

/* Verify a disabled telemetry state does not trigger timer restart. */
void test_set_sampling_rate_skips_timer_when_telemetry_disabled(void)
{
    int status;

    telemetry_ctx.telemetry_enabled = false;
    telemetry_ctx.is_telemetry_update_ongoing = true;
    telemetry_ctx.total_de_enabled_count = 1U;
    telemetry_ctx.current_sampling_rate_msecs = TEST_DEFAULT_SAMPLING_RATE_MS;

    status = set_sampling_rate(TEST_UPDATED_SAMPLING_RATE_MS);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(0U, alarm_stop_count);
    TEST_ASSERT_EQUAL_UINT32(0U, alarm_start_count);
    TEST_ASSERT_TRUE(telemetry_ctx.is_telemetry_update_ongoing);
    TEST_ASSERT_EQUAL_UINT32(
        TEST_UPDATED_SAMPLING_RATE_MS,
        telemetry_ctx.current_sampling_rate_msecs);
}

/* Verify setting the current rate does not restart periodic updates. */
void test_set_same_sampling_rate_does_not_restart_timer(void)
{
    int status;

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.is_telemetry_update_ongoing = true;
    telemetry_ctx.total_de_enabled_count = 1U;
    telemetry_ctx.current_sampling_rate_msecs = TEST_DEFAULT_SAMPLING_RATE_MS;

    status = set_sampling_rate(TEST_DEFAULT_SAMPLING_RATE_MS);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(0U, alarm_stop_count);
    TEST_ASSERT_EQUAL_UINT32(0U, alarm_start_count);
    TEST_ASSERT_TRUE(telemetry_ctx.is_telemetry_update_ongoing);
}

/* Verify a rate-change timer-stop failure preserves the configured rate. */
void test_set_sampling_rate_propagates_timer_stop_failure(void)
{
    int status;

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.is_telemetry_update_ongoing = true;
    telemetry_ctx.total_de_enabled_count = 1U;
    telemetry_ctx.current_sampling_rate_msecs = TEST_DEFAULT_SAMPLING_RATE_MS;
    alarm_stop_status = FWK_E_DEVICE;

    status = set_sampling_rate(TEST_UPDATED_SAMPLING_RATE_MS);

    TEST_ASSERT_EQUAL(FWK_E_STATE, status);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_stop_count);
    TEST_ASSERT_EQUAL_UINT32(0U, alarm_start_count);
    TEST_ASSERT_TRUE(telemetry_ctx.is_telemetry_update_ongoing);
    TEST_ASSERT_EQUAL_UINT32(
        TEST_DEFAULT_SAMPLING_RATE_MS,
        telemetry_ctx.current_sampling_rate_msecs);
}

/* Verify reset clears runtime state for every source and SHMTI. */
void test_telemetry_reset_clears_all_runtime_state(void)
{
    unsigned int source_idx;
    unsigned int de_idx;
    int status;

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.is_telemetry_update_ongoing = true;
    telemetry_ctx.current_sampling_rate_msecs = TEST_DEFAULT_SAMPLING_RATE_MS;
    telemetry_ctx.total_de_enabled_count = 4U;

    for (source_idx = 0U; source_idx < TEST_SOURCE_COUNT; ++source_idx) {
        test_source_ctx[source_idx].de_enabled_count = TEST_DE_COUNT;
        test_source_ctx[source_idx].is_data_updated = true;
        for (de_idx = 0U; de_idx < TEST_DE_COUNT; ++de_idx) {
            test_de_status[source_idx][de_idx].ts_enabled = true;
            test_de_status[source_idx][de_idx].curr_shmti_ctx =
                &test_shmti_ctx[de_idx];
            test_de_status[source_idx][de_idx].shmti_de_offset = 16U;
        }
    }

    status = telemetry_reset();

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_stop_count);
    TEST_ASSERT_EQUAL_UINT32(
        TEST_SOURCE_COUNT * TEST_DE_COUNT, source_disable_count);
    TEST_ASSERT_EQUAL_UINT32(TEST_SHMTI_COUNT, shmti_verify_count);
    TEST_ASSERT_FALSE(telemetry_ctx.telemetry_enabled);
    TEST_ASSERT_FALSE(telemetry_ctx.is_telemetry_update_ongoing);
    TEST_ASSERT_EQUAL_UINT32(0U, telemetry_ctx.current_sampling_rate_msecs);
    TEST_ASSERT_EQUAL_UINT32(0U, telemetry_ctx.total_de_enabled_count);
    for (source_idx = 0U; source_idx < TEST_SOURCE_COUNT; ++source_idx) {
        TEST_ASSERT_EQUAL_UINT32(
            0U, test_source_ctx[source_idx].de_enabled_count);
        TEST_ASSERT_FALSE(test_source_ctx[source_idx].is_data_updated);
        for (de_idx = 0U; de_idx < TEST_DE_COUNT; ++de_idx) {
            TEST_ASSERT_FALSE(test_de_status[source_idx][de_idx].ts_enabled);
            TEST_ASSERT_NULL(test_de_status[source_idx][de_idx].curr_shmti_ctx);
            TEST_ASSERT_EQUAL_UINT32(
                0U, test_de_status[source_idx][de_idx].shmti_de_offset);
        }
    }
}

/* Verify reset does not stop a timer when periodic updates are inactive. */
void test_telemetry_reset_with_inactive_timer_skips_stop(void)
{
    int status = telemetry_reset();

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(0U, alarm_stop_count);
    TEST_ASSERT_EQUAL_UINT32(TEST_SHMTI_COUNT, shmti_verify_count);
}

/* Verify reset clears an enabled configuration that contains no DEs. */
void test_telemetry_reset_enabled_without_de(void)
{
    int status;

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.current_sampling_rate_msecs = TEST_DEFAULT_SAMPLING_RATE_MS;

    status = telemetry_reset();

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(0U, alarm_stop_count);
    TEST_ASSERT_EQUAL_UINT32(TEST_SHMTI_COUNT, shmti_verify_count);
    TEST_ASSERT_FALSE(telemetry_ctx.telemetry_enabled);
    TEST_ASSERT_EQUAL_UINT32(0U, telemetry_ctx.current_sampling_rate_msecs);
}

/* Verify DEs and telemetry can be configured again following reset. */
void test_telemetry_can_be_reconfigured_after_reset(void)
{
    int status;
    telemetry_de_handle_st handle;
    uint32_t de_offset;
    uint32_t blk_ts_offset;

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.is_telemetry_update_ongoing = true;
    telemetry_ctx.total_de_enabled_count = 1U;
    status = telemetry_reset();
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = telemetry_enable_de_non_ts(
        test_de_desc[0][0].de_id,
        test_shmti_info[0].shmti_id,
        &handle,
        &de_offset,
        &blk_ts_offset);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    status = telemetry_enable();

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(1U, telemetry_ctx.total_de_enabled_count);
    TEST_ASSERT_TRUE(telemetry_ctx.telemetry_enabled);
    TEST_ASSERT_TRUE(telemetry_ctx.is_telemetry_update_ongoing);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_start_count);
}

/* Verify a timer-stop failure prevents DE cleanup and state reset. */
void test_telemetry_reset_propagates_timer_stop_failure(void)
{
    int status;

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.is_telemetry_update_ongoing = true;
    alarm_stop_status = FWK_E_DEVICE;

    status = telemetry_reset();

    TEST_ASSERT_EQUAL(FWK_E_DEVICE, status);
    TEST_ASSERT_TRUE(telemetry_ctx.telemetry_enabled);
    TEST_ASSERT_TRUE(telemetry_ctx.is_telemetry_update_ongoing);
    TEST_ASSERT_EQUAL_UINT32(0U, source_disable_count);
    TEST_ASSERT_EQUAL_UINT32(0U, shmti_verify_count);
}

/* Verify a source-disable failure prevents SHMTI verification and state reset.
 */
void test_telemetry_reset_propagates_source_disable_failure(void)
{
    int status;

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.current_sampling_rate_msecs = TEST_DEFAULT_SAMPLING_RATE_MS;
    telemetry_ctx.total_de_enabled_count = 1U;
    test_source_ctx[0].de_enabled_count = 1U;
    test_de_status[0][0].curr_shmti_ctx = &test_shmti_ctx[0];
    test_de_status[0][0].shmti_de_offset = 16U;
    source_disable_status = FWK_E_DEVICE;

    status = telemetry_reset();

    TEST_ASSERT_EQUAL(FWK_E_DEVICE, status);
    TEST_ASSERT_FALSE(telemetry_ctx.telemetry_enabled);
    TEST_ASSERT_EQUAL_UINT32(1U, source_disable_count);
    TEST_ASSERT_EQUAL_UINT32(0U, shmti_verify_count);
    TEST_ASSERT_EQUAL_UINT32(1U, telemetry_ctx.total_de_enabled_count);
    TEST_ASSERT_EQUAL_UINT32(1U, test_source_ctx[0].de_enabled_count);
    TEST_ASSERT_NOT_NULL(test_de_status[0][0].curr_shmti_ctx);
}

/* Verify an SHMTI verification error is returned without clearing state. */
void test_telemetry_reset_propagates_shmti_verify_failure(void)
{
    int status;

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.current_sampling_rate_msecs = TEST_DEFAULT_SAMPLING_RATE_MS;
    telemetry_ctx.total_de_enabled_count = 1U;
    test_source_ctx[0].de_enabled_count = 1U;
    test_source_ctx[0].is_data_updated = true;
    test_de_status[0][0].curr_shmti_ctx = &test_shmti_ctx[0];
    test_de_status[0][0].shmti_de_offset = 16U;
    shmti_verify_fail_call = 2U;

    status = telemetry_reset();

    TEST_ASSERT_EQUAL(FWK_E_DEVICE, status);
    TEST_ASSERT_FALSE(telemetry_ctx.telemetry_enabled);
    TEST_ASSERT_EQUAL_UINT32(1U, source_disable_count);
    TEST_ASSERT_EQUAL_UINT32(2U, shmti_verify_count);
    TEST_ASSERT_EQUAL_UINT32(0U, telemetry_ctx.total_de_enabled_count);
    TEST_ASSERT_EQUAL_UINT32(0U, test_source_ctx[0].de_enabled_count);
    TEST_ASSERT_TRUE(test_source_ctx[0].is_data_updated);
}

/* Verify DE identifiers are validated against every registered source. */
void test_is_de_id_valid_checks_registered_sources(void)
{
    TEST_ASSERT_TRUE(telemetry_is_de_id_valid(test_de_desc[0][0].de_id));
    TEST_ASSERT_TRUE(telemetry_is_de_id_valid(test_de_desc[1][1].de_id));
    TEST_ASSERT_FALSE(telemetry_is_de_id_valid(0U));
    TEST_ASSERT_FALSE(
        telemetry_is_de_id_valid(TEST_SOURCE_COUNT * TEST_DE_COUNT + 1U));
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_write_de_metadata_marks_all_multiline_de_lines_timestamped);
    RUN_TEST(test_write_de_metadata_rounds_partial_payload_to_next_line);
    RUN_TEST(
        test_enable_line_ts_multiline_de_allocates_all_lines_as_timestamped);
    RUN_TEST(
        test_enable_line_ts_partial_de_allocates_complete_timestamped_lines);
    RUN_TEST(test_write_de_data_repeats_timestamp_for_multiline_de);
    RUN_TEST(test_telemetry_enable_without_de_does_not_start_timer);
    RUN_TEST(test_enable_first_de_starts_timer);
    RUN_TEST(test_enable_additional_de_does_not_restart_timer);
    RUN_TEST(test_telemetry_enable_with_de_starts_timer);
    RUN_TEST(test_telemetry_enable_repeated_call_succeeds);
    RUN_TEST(test_telemetry_enable_propagates_timer_start_failure);
    RUN_TEST(test_start_telemetry_update_rejects_invalid_state);
    RUN_TEST(test_timer_callback_queues_update_event);
    RUN_TEST(test_timer_callback_skips_duplicate_update_event);
    RUN_TEST(test_timer_callback_clears_pending_on_queue_failure);
    RUN_TEST(test_update_event_exits_after_telemetry_stop);
    RUN_TEST(test_update_event_collects_data_and_writes_shmti);
    RUN_TEST(test_disable_final_de_with_inactive_timer_does_not_stop_timer);
    RUN_TEST(test_disable_final_de_with_active_timer_stops_timer);
    RUN_TEST(test_disable_non_final_de_keeps_timer_running);
    RUN_TEST(test_disable_final_de_timer_stop_failure_preserves_de_state);
    RUN_TEST(test_disable_final_de_retries_after_timer_stop_failure);
    RUN_TEST(test_disable_final_de_source_failure_restores_timer);
    RUN_TEST(test_disable_final_de_shmti_failure_restores_source_and_timer);
    RUN_TEST(test_disable_final_de_source_restore_failure_reports_state_error);
    RUN_TEST(test_disable_final_de_timer_restore_failure_reports_state_error);
    RUN_TEST(test_disable_non_final_de_shmti_failure_restores_source);
    RUN_TEST(test_configure_and_disable_de_while_telemetry_disabled);
    RUN_TEST(test_set_sampling_rate_restarts_active_timer);
    RUN_TEST(test_set_sampling_rate_does_not_start_inactive_timer);
    RUN_TEST(test_set_sampling_rate_skips_timer_when_telemetry_disabled);
    RUN_TEST(test_set_same_sampling_rate_does_not_restart_timer);
    RUN_TEST(test_set_sampling_rate_propagates_timer_stop_failure);
    RUN_TEST(test_telemetry_reset_clears_all_runtime_state);
    RUN_TEST(test_telemetry_reset_with_inactive_timer_skips_stop);
    RUN_TEST(test_telemetry_reset_enabled_without_de);
    RUN_TEST(test_telemetry_can_be_reconfigured_after_reset);
    RUN_TEST(test_telemetry_reset_propagates_timer_stop_failure);
    RUN_TEST(test_telemetry_reset_propagates_source_disable_failure);
    RUN_TEST(test_telemetry_reset_propagates_shmti_verify_failure);
    RUN_TEST(test_is_de_id_valid_checks_registered_sources);

    return UNITY_END();
}
