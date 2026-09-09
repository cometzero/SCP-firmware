/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "scp_unity.h"
#include "unity.h"

#include <Mockfwk_id.h>
#include <Mockfwk_mm.h>
#include <Mockfwk_module.h>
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

static int test_enable_de(
    bool timestamp_enabled,
    uint32_t de_id,
    uint32_t shmti_id,
    telemetry_de_handle_st *de_handle,
    uint32_t *shmti_de_offset,
    uint32_t *blk_ts_offset)
{
    return enable_event(
        de_id,
        shmti_id,
        timestamp_enabled,
        de_handle,
        shmti_de_offset,
        blk_ts_offset);
}

#define TEST_SOURCE_COUNT             2U
#define TEST_DE_COUNT                 2U
#define TEST_SHMTI_COUNT              2U
#define TEST_MAX_ENABLED_DE_COUNT     (TEST_SOURCE_COUNT * TEST_DE_COUNT)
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
    .max_enabled_de_count = TEST_MAX_ENABLED_DE_COUNT,
};
static struct mod_telemetry_source_config test_source_config[TEST_SOURCE_COUNT];
static struct telemetry_source_context test_source_ctx[TEST_SOURCE_COUNT];
static uint32_t test_source_de_enabled_index_list[TEST_SOURCE_COUNT]
                                                 [TEST_DE_COUNT];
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
static uint32_t source_get_data_indices[TEST_SOURCE_COUNT][TEST_DE_COUNT];
static uint32_t source_get_data_index_count[TEST_SOURCE_COUNT];
static uint32_t source_get_name_index;
static size_t source_get_name_size;
static unsigned int shmti_free_count;
static unsigned int shmti_verify_count;
static unsigned int shmti_seq_inc_count;
static unsigned int shmti_seq_inc_fail_call;
static size_t shmti_alloc_bytes;
static int alarm_start_status;
static int alarm_stop_status;
static int source_enable_status;
static int source_disable_status;
static int source_get_data_status;
static int shmti_free_status;
static int shmti_verify_status;
static unsigned int shmti_verify_fail_call;
static int shmti_seq_inc_status;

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

static int test_source_get_name(uint32_t de_index, char *name, size_t name_size)
{
    source_get_name_index = de_index;
    source_get_name_size = name_size;
    memset(name, 0, name_size);

    return FWK_SUCCESS;
}

/* Provide source data to the telemetry update event tests. */
static int test_source_get_data(
    const uint32_t *de_indices,
    uint32_t de_count,
    struct mod_telemetry_de_data **data_array,
    uint32_t source_index)
{
    uint32_t index;

    source_get_data_count++;
    TEST_ASSERT_NOT_NULL(de_indices);
    TEST_ASSERT_NOT_NULL(data_array);
    TEST_ASSERT_LESS_THAN_UINT32(TEST_SOURCE_COUNT, source_index);
    TEST_ASSERT_EQUAL_UINT32(
        test_source_ctx[source_index].de_enabled_count, de_count);

    source_get_data_index_count[source_index] = de_count;
    for (index = 0U; index < de_count; ++index) {
        source_get_data_indices[source_index][index] = de_indices[index];
    }

    if (source_get_data_status == FWK_SUCCESS) {
        *data_array = test_de_data;
    }

    return source_get_data_status;
}

static int test_source_0_get_data(
    const uint32_t *de_indices,
    uint32_t de_count,
    struct mod_telemetry_de_data **data_array)
{
    return test_source_get_data(de_indices, de_count, data_array, 0U);
}

static int test_source_1_get_data(
    const uint32_t *de_indices,
    uint32_t de_count,
    struct mod_telemetry_de_data **data_array)
{
    return test_source_get_data(de_indices, de_count, data_array, 1U);
}

static const struct mod_telemetry_driver_api test_source_api = {
    .get_de_fch_attr = test_get_de_fch_attr,
    .get_de_name = test_source_get_name,
    .enable_de = test_source_enable,
    .disable_de = test_source_disable,
    .get_data = test_source_0_get_data,
};

static const struct mod_telemetry_driver_api test_source_1_api = {
    .get_de_fch_attr = test_get_de_fch_attr,
    .enable_de = test_source_enable,
    .disable_de = test_source_disable,
    .get_data = test_source_1_get_data,
};

static const struct mod_telemetry_driver_api
    test_source_api_without_activation_hooks = {
        .get_de_fch_attr = test_get_de_fch_attr,
        .get_data = test_source_0_get_data,
    };

static int test_start_get_de_list(
    uint32_t *num_de,
    const struct mod_telemetry_de_desc **de_list)
{
    *num_de = TEST_DE_COUNT;
    *de_list = test_de_desc[0];

    return FWK_SUCCESS;
}

static const struct mod_telemetry_driver_api test_start_source_api = {
    .get_de_list = test_start_get_de_list,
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
    if ((shmti_seq_inc_fail_call != 0U) &&
        (shmti_seq_inc_count == shmti_seq_inc_fail_call)) {
        return shmti_seq_inc_status;
    }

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
    memset(
        test_source_de_enabled_index_list,
        0,
        sizeof(test_source_de_enabled_index_list));
    memset(test_de_status, 0, sizeof(test_de_status));
    memset(test_de_desc, 0, sizeof(test_de_desc));
    memset(test_de_data, 0, sizeof(test_de_data));
    memset(test_shmti_ctx, 0, sizeof(test_shmti_ctx));
    memset(test_shmti_info, 0, sizeof(test_shmti_info));
    memset(test_shmti_mem, 0, sizeof(test_shmti_mem));
    memset(test_data, 0, sizeof(test_data));
    memset(source_get_data_indices, 0, sizeof(source_get_data_indices));
    memset(source_get_data_index_count, 0, sizeof(source_get_data_index_count));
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
    shmti_seq_inc_fail_call = 0U;
    shmti_alloc_bytes = 0U;
    alarm_start_status = FWK_SUCCESS;
    alarm_stop_status = FWK_SUCCESS;
    source_enable_status = FWK_SUCCESS;
    source_disable_status = FWK_SUCCESS;
    source_get_data_status = FWK_SUCCESS;
    source_get_name_index = UINT32_MAX;
    source_get_name_size = 0U;
    shmti_free_status = FWK_SUCCESS;
    shmti_verify_status = FWK_E_DEVICE;
    shmti_verify_fail_call = 0U;
    shmti_seq_inc_status = FWK_E_DEVICE;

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
        test_source_ctx[source_idx].de_enabled_index_list =
            test_source_de_enabled_index_list[source_idx];
        test_source_ctx[source_idx].index = source_idx;

        for (de_idx = 0U; de_idx < TEST_DE_COUNT; ++de_idx) {
            test_de_desc[source_idx][de_idx].de_id =
                (source_idx * TEST_DE_COUNT) + de_idx + 1U;
            test_de_desc[source_idx][de_idx].de_data_size = 8U;
        }
    }

    for (de_idx = 0U; de_idx < TEST_DE_COUNT; ++de_idx) {
        test_data[de_idx] = 0xA5A50000U + de_idx;
        test_de_data[de_idx].data_qword_count = 1U;
        test_de_data[de_idx].data = &test_data[de_idx];
        test_de_data[de_idx].data_valid = true;
    }
}

void test_update_uses_each_source_enabled_de_index_list(void)
{
    uint32_t source_index;
    uint32_t de_index;
    struct de_non_ts_line *source_0_de_1;
    struct de_non_ts_line *source_0_de_0;
    struct de_non_ts_line *source_1_de_1;
    struct de_non_ts_line *source_1_de_0;

    test_source_ctx[0].api = &test_source_api;
    test_source_ctx[1].api = &test_source_1_api;
    test_source_ctx[0].de_enabled_count = 2U;
    test_source_ctx[1].de_enabled_count = 2U;
    telemetry_ctx.total_de_enabled_count = 4U;
    test_source_de_enabled_index_list[0][0] = 1U;
    test_source_de_enabled_index_list[0][1] = 0U;
    test_source_de_enabled_index_list[1][0] = 1U;
    test_source_de_enabled_index_list[1][1] = 0U;

    for (source_index = 0U; source_index < TEST_SOURCE_COUNT; ++source_index) {
        for (de_index = 0U; de_index < TEST_DE_COUNT; ++de_index) {
            test_de_status[source_index][de_index].curr_shmti_ctx =
                &test_shmti_ctx[source_index];
            test_de_status[source_index][de_index].shmti_de_offset =
                16U + (de_index * MOD_TELEMETRY_DE_LINE_SIZE_NON_TS);
        }
    }

    update_telemetry_data();

    TEST_ASSERT_EQUAL_UINT32(2U, source_get_data_count);
    TEST_ASSERT_EQUAL_UINT32(2U, source_get_data_index_count[0]);
    TEST_ASSERT_EQUAL_UINT32(1U, source_get_data_indices[0][0]);
    TEST_ASSERT_EQUAL_UINT32(0U, source_get_data_indices[0][1]);
    TEST_ASSERT_EQUAL_UINT32(2U, source_get_data_index_count[1]);
    TEST_ASSERT_EQUAL_UINT32(1U, source_get_data_indices[1][0]);
    TEST_ASSERT_EQUAL_UINT32(0U, source_get_data_indices[1][1]);

    source_0_de_1 = (struct de_non_ts_line *)&test_shmti_mem[0][32];
    source_0_de_0 = (struct de_non_ts_line *)&test_shmti_mem[0][16];
    source_1_de_1 = (struct de_non_ts_line *)&test_shmti_mem[1][32];
    source_1_de_0 = (struct de_non_ts_line *)&test_shmti_mem[1][16];
    TEST_ASSERT_EQUAL_UINT32(test_de_desc[0][1].de_id, source_0_de_1->id);
    TEST_ASSERT_EQUAL_UINT32(test_de_desc[0][0].de_id, source_0_de_0->id);
    TEST_ASSERT_EQUAL_UINT32(test_de_desc[1][1].de_id, source_1_de_1->id);
    TEST_ASSERT_EQUAL_UINT32(test_de_desc[1][0].de_id, source_1_de_0->id);
    TEST_ASSERT_EQUAL_HEX32(LO32(test_data[0]), source_0_de_1->data_low);
    TEST_ASSERT_EQUAL_HEX32(LO32(test_data[1]), source_0_de_0->data_low);
    TEST_ASSERT_EQUAL_HEX32(LO32(test_data[0]), source_1_de_1->data_low);
    TEST_ASSERT_EQUAL_HEX32(LO32(test_data[1]), source_1_de_0->data_low);
}

void tearDown(void)
{
}

void test_telemetry_start_zero_initializes_de_status_list(void)
{
    fwk_id_t source_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_TELEMETRY, 0U);
    struct telemetry_de_status de_status_list[TEST_DE_COUNT] = { 0 };
    uint32_t de_enabled_index_list[TEST_DE_COUNT];
    struct mod_telemetry_de_data de_data_list[TEST_DE_COUNT];

    test_source_ctx[0].api = &test_start_source_api;
    test_source_ctx[0].de_status_list = NULL;
    test_source_ctx[0].de_enabled_index_list = NULL;
    test_source_ctx[0].de_data_list = NULL;

    fwk_id_is_type_ExpectAndReturn(source_id, FWK_ID_TYPE_MODULE, false);
    fwk_module_is_valid_element_id_ExpectAndReturn(source_id, true);
    fwk_id_get_element_idx_ExpectAndReturn(source_id, 0U);
    fwk_id_get_element_idx_ExpectAndReturn(source_id, 0U);
    fwk_mm_calloc_ExpectAndReturn(
        TEST_DE_COUNT, sizeof(struct telemetry_de_status), de_status_list);
    fwk_mm_alloc_ExpectAndReturn(
        TEST_DE_COUNT, sizeof(uint32_t), de_enabled_index_list);
    fwk_mm_alloc_ExpectAndReturn(
        TEST_DE_COUNT, sizeof(struct mod_telemetry_de_data), de_data_list);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, telemetry_start(source_id));
    TEST_ASSERT_EQUAL_PTR(de_status_list, test_source_ctx[0].de_status_list);
}

/* Verify generic telemetry requires storage for at least one enabled DE. */
void test_telemetry_init_rejects_zero_enabled_de_capacity(void)
{
    struct mod_telemetry_config config = test_config;

    config.max_enabled_de_count = 0U;

    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        telemetry_init(
            FWK_ID_MODULE(FWK_MODULE_IDX_TELEMETRY),
            TEST_SOURCE_COUNT,
            &config));
}

/* Verify telemetry initialization requires a sampling-rate array. */
void test_telemetry_init_rejects_missing_sampling_rates(void)
{
    struct mod_telemetry_config config = test_config;

    config.sampling_rates = NULL;

    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        telemetry_init(
            FWK_ID_MODULE(FWK_MODULE_IDX_TELEMETRY),
            TEST_SOURCE_COUNT,
            &config));
}

/* Verify telemetry initialization requires at least one sampling rate. */
void test_telemetry_init_rejects_zero_sampling_rate_count(void)
{
    struct mod_telemetry_config config = test_config;

    config.num_intervals = 0U;

    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        telemetry_init(
            FWK_ID_MODULE(FWK_MODULE_IDX_TELEMETRY),
            TEST_SOURCE_COUNT,
            &config));
}

/* Verify discrete telemetry intervals cannot contain a zero rate. */
void test_telemetry_init_rejects_zero_discrete_sampling_rate(void)
{
    uint32_t discrete_sampling_rates[] = { 1000U, 0U };
    struct mod_telemetry_config config = test_config;

    config.num_intervals = FWK_ARRAY_SIZE(discrete_sampling_rates);
    config.sampling_rates = discrete_sampling_rates;

    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        telemetry_init(
            FWK_ID_MODULE(FWK_MODULE_IDX_TELEMETRY),
            TEST_SOURCE_COUNT,
            &config));
}

/* Verify that the initialization rejects rates that overflow the timer
 * conversion. */
void test_telemetry_init_rejects_oversized_sampling_rates(void)
{
    uint32_t sampling_rates[] = {
        TELEMETRY_MAX_SAMPLING_RATE_MS + 1U,
        0U,
        0U,
    };
    struct mod_telemetry_config config = test_config;

    config.num_intervals = 1U;
    config.sampling_rates = sampling_rates;

    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        telemetry_init(
            FWK_ID_MODULE(FWK_MODULE_IDX_TELEMETRY),
            TEST_SOURCE_COUNT,
            &config));

    config.num_intervals = FWK_ARRAY_SIZE(sampling_rates);
    config.interval_format = MOD_TELEMETRY_UPDATE_INTERVALS_LINEAR;
    sampling_rates[0] = 1000U;
    sampling_rates[1] = TELEMETRY_MAX_SAMPLING_RATE_MS + 1U;
    sampling_rates[2] = 1U;

    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        telemetry_init(
            FWK_ID_MODULE(FWK_MODULE_IDX_TELEMETRY),
            TEST_SOURCE_COUNT,
            &config));
}

/* Verify telemetry initialization rejects an unknown interval format. */
void test_telemetry_init_rejects_unknown_interval_format(void)
{
    struct mod_telemetry_config config = test_config;

    config.interval_format =
        (enum mod_telemetry_update_interval_formats)UINT8_MAX;

    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        telemetry_init(
            FWK_ID_MODULE(FWK_MODULE_IDX_TELEMETRY),
            TEST_SOURCE_COUNT,
            &config));
}

/* Verify telemetry initialization rejects malformed linear intervals. */
void test_telemetry_init_rejects_invalid_linear_intervals(void)
{
    uint32_t linear_sampling_rates[] = { 1000U, 5000U, 1000U };
    struct mod_telemetry_config config = test_config;

    config.interval_format = MOD_TELEMETRY_UPDATE_INTERVALS_LINEAR;
    config.sampling_rates = linear_sampling_rates;

    config.num_intervals = 2U;
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        telemetry_init(
            FWK_ID_MODULE(FWK_MODULE_IDX_TELEMETRY),
            TEST_SOURCE_COUNT,
            &config));

    config.num_intervals = FWK_ARRAY_SIZE(linear_sampling_rates);
    linear_sampling_rates[0] = 6000U;
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        telemetry_init(
            FWK_ID_MODULE(FWK_MODULE_IDX_TELEMETRY),
            TEST_SOURCE_COUNT,
            &config));

    linear_sampling_rates[0] = 0U;
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        telemetry_init(
            FWK_ID_MODULE(FWK_MODULE_IDX_TELEMETRY),
            TEST_SOURCE_COUNT,
            &config));

    linear_sampling_rates[0] = 1000U;
    linear_sampling_rates[2] = 0U;
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        telemetry_init(
            FWK_ID_MODULE(FWK_MODULE_IDX_TELEMETRY),
            TEST_SOURCE_COUNT,
            &config));

    linear_sampling_rates[1] = 5500U;
    linear_sampling_rates[2] = 1000U;
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        telemetry_init(
            FWK_ID_MODULE(FWK_MODULE_IDX_TELEMETRY),
            TEST_SOURCE_COUNT,
            &config));
}

/* Verify telemetry initialization accepts both supported interval formats. */
void test_telemetry_init_accepts_valid_interval_formats(void)
{
    uint32_t linear_sampling_rates[] = { 1000U, 5000U, 1000U };
    struct mod_telemetry_config config = test_config;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        telemetry_init(FWK_ID_MODULE(FWK_MODULE_IDX_TELEMETRY), 0U, &config));

    config.num_intervals = FWK_ARRAY_SIZE(linear_sampling_rates);
    config.interval_format = MOD_TELEMETRY_UPDATE_INTERVALS_LINEAR;
    config.sampling_rates = linear_sampling_rates;
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        telemetry_init(FWK_ID_MODULE(FWK_MODULE_IDX_TELEMETRY), 0U, &config));

    linear_sampling_rates[1] = linear_sampling_rates[0];
    linear_sampling_rates[2] = 0U;
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        telemetry_init(FWK_ID_MODULE(FWK_MODULE_IDX_TELEMETRY), 0U, &config));
}

/* Verify global DE indexes cross source boundaries without aliasing. */
void test_get_de_desc_routes_indexes_across_sources(void)
{
    struct mod_telemetry_de_desc de_desc;

    test_source_ctx[0].num_de = TEST_DE_COUNT;
    test_source_ctx[1].num_de = TEST_DE_COUNT;
    telemetry_ctx.total_de_count = TEST_SOURCE_COUNT * TEST_DE_COUNT;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, telemetry_get_de_desc(TEST_DE_COUNT - 1U, &de_desc));
    TEST_ASSERT_EQUAL_UINT32(test_de_desc[0][1].de_id, de_desc.de_id);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, telemetry_get_de_desc(TEST_DE_COUNT, &de_desc));
    TEST_ASSERT_EQUAL_UINT32(test_de_desc[1][0].de_id, de_desc.de_id);
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        telemetry_get_de_desc(TEST_SOURCE_COUNT * TEST_DE_COUNT, &de_desc));
}

/* Verify the caller-provided DE name capacity reaches the source. */
void test_get_de_name_forwards_buffer_size(void)
{
    char name[7];

    test_source_ctx[0].num_de = TEST_DE_COUNT;
    telemetry_ctx.total_de_count = TEST_DE_COUNT;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, telemetry_get_de_name(1U, name, sizeof(name)));
    TEST_ASSERT_EQUAL_UINT32(1U, source_get_name_index);
    TEST_ASSERT_EQUAL_UINT32(sizeof(name), source_get_name_size);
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
        METADATA_BUILD_DATA_LINE(true, false, true), *first_metadata);
    TEST_ASSERT_EQUAL_HEX32(
        METADATA_BUILD_DATA_LINE(true, false, true), *second_metadata);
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
        METADATA_BUILD_DATA_LINE(true, false, true), *first_metadata);
    TEST_ASSERT_EQUAL_HEX32(
        METADATA_BUILD_DATA_LINE(true, false, true), *second_metadata);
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

    status = test_enable_de(
        true,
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

    status = test_enable_de(
        true,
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

/* Verify the enabled-list position selects the source DE metadata. */
void test_write_de_data_uses_enabled_de_mapping(void)
{
    const uint64_t timestamp = 0x1122334455667788ULL;
    struct de_ts_line *line = (struct de_ts_line *)test_shmti_mem[0];

    test_source_ctx[0].de_data_list = test_de_data;
    test_source_ctx[0].de_enabled_index_list[0] = 1U;
    test_de_desc[0][0].de_id = 0xAAU;
    test_de_desc[0][1].de_id = 0xBBU;
    test_de_data[0].data_qword_count = 1U;
    test_de_data[0].data = test_data;
    test_de_data[0].timestamp = timestamp;
    test_data[0] = 0x1111222233334444ULL;
    test_de_status[0][1].ts_enabled = true;
    test_de_status[0][1].curr_shmti_ctx = &test_shmti_ctx[0];

    write_de_data(&test_source_ctx[0], 0U);

    TEST_ASSERT_EQUAL_UINT32(0xBBU, line->id);
    TEST_ASSERT_EQUAL_HEX32(LO32(test_data[0]), line->data_low);
    TEST_ASSERT_EQUAL_HEX32(HI32(test_data[0]), line->data_high);
    TEST_ASSERT_EQUAL_HEX32(LO32(timestamp), line->timestamp_low);
    TEST_ASSERT_EQUAL_HEX32(HI32(timestamp), line->timestamp_high);
}

/* Verify an unavailable timestamped DE retains its layout and is invalid. */
void test_write_de_data_marks_unavailable_line_invalid(void)
{
    struct de_ts_line *line = (struct de_ts_line *)test_shmti_mem[0];

    test_source_ctx[0].de_data_list = test_de_data;
    test_de_data[0].data_valid = false;
    test_de_data[0].timestamp = 0x1122334455667788ULL;
    test_de_status[0][0].ts_enabled = true;
    test_de_status[0][0].curr_shmti_ctx = &test_shmti_ctx[0];

    write_de_data(&test_source_ctx[0], 0U);

    TEST_ASSERT_EQUAL_HEX32(
        METADATA_BUILD_DATA_LINE(true, false, true), line->metadata);
    TEST_ASSERT_EQUAL_HEX32(0U, line->data_low);
    TEST_ASSERT_EQUAL_HEX32(0U, line->data_high);
    TEST_ASSERT_EQUAL_HEX32(0U, line->timestamp_low);
    TEST_ASSERT_EQUAL_HEX32(0U, line->timestamp_high);
}

/* Verify an invalid DE becomes valid after its next successful sample. */
void test_update_recovers_invalid_de_on_next_sample(void)
{
    struct de_non_ts_line *line =
        (struct de_non_ts_line *)&test_shmti_mem[0][16];

    test_source_ctx[0].de_enabled_count = 1U;
    test_de_status[0][0].curr_shmti_ctx = &test_shmti_ctx[0];
    test_de_status[0][0].shmti_de_offset = 16U;
    test_de_data[0].data_valid = false;

    update_telemetry_data();
    TEST_ASSERT_EQUAL_HEX32(
        METADATA_BUILD_DATA_LINE(false, false, true), line->metadata);

    test_de_data[0].data_valid = true;
    test_data[0] = 0x123456789ABCDEF0ULL;
    update_telemetry_data();

    TEST_ASSERT_EQUAL_HEX32(
        METADATA_BUILD_DATA_LINE(false, false, false), line->metadata);
    TEST_ASSERT_EQUAL_HEX32(LO32(test_data[0]), line->data_low);
    TEST_ASSERT_EQUAL_HEX32(HI32(test_data[0]), line->data_high);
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

    status = test_enable_de(
        false,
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
    status = test_enable_de(
        false,
        test_de_desc[0][0].de_id,
        test_shmti_info[0].shmti_id,
        &handle,
        &de_offset,
        &blk_ts_offset);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = test_enable_de(
        false,
        test_de_desc[0][1].de_id,
        test_shmti_info[0].shmti_id,
        &handle,
        &de_offset,
        &blk_ts_offset);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(2U, source_enable_count);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_start_count);
}

/* Verify source enable failure releases the allocated SHMTI region. */
void test_enable_source_failure_rolls_back_shmti_allocation(void)
{
    int status;
    telemetry_de_handle_st handle;
    uint32_t de_offset;
    uint32_t blk_ts_offset;

    source_enable_status = FWK_E_DEVICE;

    status = test_enable_de(
        false,
        test_de_desc[0][1].de_id,
        test_shmti_info[0].shmti_id,
        &handle,
        &de_offset,
        &blk_ts_offset);

    TEST_ASSERT_EQUAL(FWK_E_DEVICE, status);
    TEST_ASSERT_EQUAL_UINT32(1U, source_enable_count);
    TEST_ASSERT_EQUAL_UINT32(1U, shmti_free_count);
    TEST_ASSERT_EQUAL_UINT32(0U, test_source_ctx[0].de_enabled_count);
    TEST_ASSERT_EQUAL_UINT32(0U, telemetry_ctx.total_de_enabled_count);
    TEST_ASSERT_NULL(test_de_status[0][1].curr_shmti_ctx);
}

/* Verify timer start failure rolls back all enabled DE state. */
void test_enable_timer_failure_rolls_back_enabled_de(void)
{
    int status;
    telemetry_de_handle_st handle;
    uint32_t de_offset;
    uint32_t blk_ts_offset;

    TEST_ASSERT_EQUAL(FWK_SUCCESS, telemetry_enable());
    alarm_start_status = FWK_E_DEVICE;

    status = test_enable_de(
        false,
        test_de_desc[0][1].de_id,
        test_shmti_info[0].shmti_id,
        &handle,
        &de_offset,
        &blk_ts_offset);

    TEST_ASSERT_EQUAL(FWK_E_DEVICE, status);
    TEST_ASSERT_EQUAL_UINT32(1U, source_enable_count);
    TEST_ASSERT_EQUAL_UINT32(1U, source_disable_count);
    TEST_ASSERT_EQUAL_UINT32(1U, shmti_free_count);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_start_count);
    TEST_ASSERT_EQUAL_UINT32(0U, test_source_ctx[0].de_enabled_count);
    TEST_ASSERT_EQUAL_UINT32(0U, telemetry_ctx.total_de_enabled_count);
    TEST_ASSERT_NULL(test_de_status[0][1].curr_shmti_ctx);
    TEST_ASSERT_TRUE(telemetry_ctx.telemetry_enabled);
    TEST_ASSERT_FALSE(telemetry_ctx.is_telemetry_update_ongoing);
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

/* Verify configuration queries report telemetry-owned runtime state. */
void test_get_config_reports_generic_telemetry_state(void)
{
    bool enabled;
    uint32_t sampling_rate;

    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.current_sampling_rate_msecs = TEST_DEFAULT_SAMPLING_RATE_MS;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, telemetry_get_config(&enabled, &sampling_rate));
    TEST_ASSERT_TRUE(enabled);
    TEST_ASSERT_EQUAL_UINT32(TEST_DEFAULT_SAMPLING_RATE_MS, sampling_rate);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, telemetry_get_config(NULL, &sampling_rate));
    TEST_ASSERT_EQUAL(FWK_E_PARAM, telemetry_get_config(&enabled, NULL));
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

/* Verify a first-SHMTI lock failure stops publication immediately. */
void test_write_data_rejects_first_shmti_lock_failure(void)
{
    shmti_seq_inc_fail_call = 1U;

    TEST_ASSERT_EQUAL(FWK_E_ACCESS, telemetry_write_data());
    TEST_ASSERT_EQUAL_UINT32(1U, shmti_seq_inc_count);
}

/* Verify a later lock failure restores each previously locked SHMTI. */
void test_write_data_restores_prior_shmti_after_lock_failure(void)
{
    shmti_seq_inc_fail_call = 2U;

    TEST_ASSERT_EQUAL(FWK_E_ACCESS, telemetry_write_data());
    TEST_ASSERT_EQUAL_UINT32(3U, shmti_seq_inc_count);
}

/* Verify an SHMTI unlock failure is returned to the update caller. */
void test_write_data_propagates_shmti_unlock_failure(void)
{
    shmti_seq_inc_fail_call = 3U;

    TEST_ASSERT_EQUAL(FWK_E_DEVICE, telemetry_write_data());
    TEST_ASSERT_EQUAL_UINT32(3U, shmti_seq_inc_count);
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

    status = disable_de_handle(handle);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(0U, alarm_stop_count);
    TEST_ASSERT_EQUAL_UINT32(1U, source_disable_count);
    TEST_ASSERT_EQUAL_UINT32(1U, shmti_free_count);
    TEST_ASSERT_FALSE(test_de_status[0][0].ts_enabled);
    TEST_ASSERT_NULL(test_de_status[0][0].curr_shmti_ctx);
    TEST_ASSERT_EQUAL_UINT32(0U, test_de_status[0][0].shmti_de_offset);
}

/* Verify an enabled DE missing from the source list is rejected. */
void test_disable_de_rejects_missing_enabled_index(void)
{
    int status;
    telemetry_de_handle_st handle = test_de_handle(0U, 0U);

    telemetry_ctx.total_de_enabled_count = 1U;
    test_source_ctx[0].de_enabled_count = 1U;
    test_de_status[0][0].curr_shmti_ctx = &test_shmti_ctx[0];
    test_de_status[0][0].shmti_de_offset = 16U;
    test_source_de_enabled_index_list[0][0] = 1U;

    status = disable_de_handle(handle);

    TEST_ASSERT_EQUAL(FWK_E_STATE, status);
    TEST_ASSERT_EQUAL_UINT32(0U, source_disable_count);
    TEST_ASSERT_EQUAL_UINT32(0U, shmti_free_count);
    TEST_ASSERT_EQUAL_UINT32(1U, telemetry_ctx.total_de_enabled_count);
    TEST_ASSERT_EQUAL_UINT32(1U, test_source_ctx[0].de_enabled_count);
    TEST_ASSERT_EQUAL_PTR(
        &test_shmti_ctx[0], test_de_status[0][0].curr_shmti_ctx);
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

    status = disable_de_handle(handle);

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

    status = disable_de_handle(handle);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(0U, alarm_stop_count);
    TEST_ASSERT_TRUE(telemetry_ctx.is_telemetry_update_ongoing);
}

/* Verify collection follows the enabled list after an entry is removed. */
void test_write_de_data_uses_compacted_enabled_de_mapping(void)
{
    struct de_non_ts_line *line =
        (struct de_non_ts_line *)&test_shmti_mem[0][16];

    telemetry_ctx.total_de_enabled_count = 2U;
    test_source_ctx[0].de_enabled_count = 2U;
    test_source_ctx[0].de_data_list = test_de_data;
    test_source_ctx[0].de_enabled_index_list[0] = 0U;
    test_source_ctx[0].de_enabled_index_list[1] = 1U;
    test_de_status[0][1].curr_shmti_ctx = &test_shmti_ctx[0];
    test_de_status[0][1].shmti_de_offset = 16U;

    remove_enabled_de(&test_source_ctx[0], 0U, &test_de_status[0][0]);
    write_de_data(&test_source_ctx[0], 0U);

    TEST_ASSERT_EQUAL_UINT32(1U, test_source_ctx[0].de_enabled_count);
    TEST_ASSERT_EQUAL_UINT32(1U, test_source_de_enabled_index_list[0][0]);
    TEST_ASSERT_EQUAL_UINT32(test_de_desc[0][1].de_id, line->id);
    TEST_ASSERT_EQUAL_HEX32(LO32(test_data[0]), line->data_low);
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

    status = disable_de_handle(handle);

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

    status = disable_de_handle(handle);
    TEST_ASSERT_EQUAL(FWK_E_DEVICE, status);

    alarm_stop_status = FWK_SUCCESS;
    status = disable_de_handle(handle);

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

    status = disable_de_handle(handle);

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

    status = disable_de_handle(handle);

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

    status = disable_de_handle(handle);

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

    status = disable_de_handle(handle);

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

    status = disable_de_handle(handle);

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

    status = test_enable_de(
        false,
        test_de_desc[0][0].de_id,
        test_shmti_info[0].shmti_id,
        &handle,
        &de_offset,
        &blk_ts_offset);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = disable_de_handle(handle);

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

/* Verify discrete format accepts only rates present in its configured list. */
void test_sampling_rate_validation_uses_discrete_values(void)
{
    TEST_ASSERT_TRUE(is_sampling_rate_supported(TEST_DEFAULT_SAMPLING_RATE_MS));
    TEST_ASSERT_TRUE(is_sampling_rate_supported(TEST_UPDATED_SAMPLING_RATE_MS));
    TEST_ASSERT_FALSE(is_sampling_rate_supported(0U));
    TEST_ASSERT_FALSE(is_sampling_rate_supported(1500U));
}

/* Verify linear format accepts only rates aligned to its configured step. */
void test_sampling_rate_validation_uses_linear_range_and_step(void)
{
    uint32_t linear_sampling_rates[] = { 1000U, 5000U, 1000U };
    struct mod_telemetry_config linear_config = test_config;

    linear_config.num_intervals = FWK_ARRAY_SIZE(linear_sampling_rates);
    linear_config.interval_format = MOD_TELEMETRY_UPDATE_INTERVALS_LINEAR;
    linear_config.sampling_rates = linear_sampling_rates;
    telemetry_ctx.config = &linear_config;

    TEST_ASSERT_TRUE(is_sampling_rate_supported(1000U));
    TEST_ASSERT_TRUE(is_sampling_rate_supported(3000U));
    TEST_ASSERT_TRUE(is_sampling_rate_supported(5000U));
    TEST_ASSERT_FALSE(is_sampling_rate_supported(999U));
    TEST_ASSERT_FALSE(is_sampling_rate_supported(2500U));
    TEST_ASSERT_FALSE(is_sampling_rate_supported(5001U));

    linear_sampling_rates[1] = linear_sampling_rates[0];
    linear_sampling_rates[2] = 0U;
    TEST_ASSERT_TRUE(is_sampling_rate_supported(1000U));
    TEST_ASSERT_FALSE(is_sampling_rate_supported(2000U));
}

/* Verify an unknown interval format cannot be treated as linear. */
void test_sampling_rate_validation_rejects_unknown_format(void)
{
    struct mod_telemetry_config invalid_config = test_config;

    invalid_config.interval_format =
        (enum mod_telemetry_update_interval_formats)UINT8_MAX;
    telemetry_ctx.config = &invalid_config;

    TEST_ASSERT_FALSE(
        is_sampling_rate_supported(TEST_DEFAULT_SAMPLING_RATE_MS));
}

/* Verify that rate validation rejects a missing module configuration. */
void test_sampling_rate_validation_rejects_missing_config(void)
{
    telemetry_ctx.config = NULL;

    TEST_ASSERT_FALSE(
        is_sampling_rate_supported(TEST_DEFAULT_SAMPLING_RATE_MS));
}

/* Verify that the timer conversion accepts its limit and rejects the next
 * value. */
void test_sampling_rate_validation_checks_timer_limit(void)
{
    int status;
    uint32_t sampling_rates[] = {
        TELEMETRY_MAX_SAMPLING_RATE_MS,
    };
    struct mod_telemetry_config config = test_config;

    config.num_intervals = FWK_ARRAY_SIZE(sampling_rates);
    config.sampling_rates = sampling_rates;
    telemetry_ctx.config = &config;
    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.is_telemetry_update_ongoing = true;
    telemetry_ctx.total_de_enabled_count = 1U;
    telemetry_ctx.current_sampling_rate_msecs = TEST_DEFAULT_SAMPLING_RATE_MS;

    status = set_sampling_rate(TELEMETRY_MAX_SAMPLING_RATE_MS);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_stop_count);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_start_count);
    TEST_ASSERT_EQUAL_UINT32(
        TELEMETRY_MAX_SAMPLING_RATE_MS * TELEMETRY_MICROSECONDS_PER_MILLISECOND,
        alarm_start_microseconds);

    sampling_rates[0] = TELEMETRY_MAX_SAMPLING_RATE_MS + 1U;
    status = set_sampling_rate(TELEMETRY_MAX_SAMPLING_RATE_MS + 1U);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_stop_count);
    TEST_ASSERT_EQUAL_UINT32(1U, alarm_start_count);
    TEST_ASSERT_EQUAL_UINT32(
        TELEMETRY_MAX_SAMPLING_RATE_MS,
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
            test_source_de_enabled_index_list[source_idx][de_idx] = de_idx;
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

    status = test_enable_de(
        false,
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

/* Verify enabled DE queries flatten source lists in configuration order. */
void test_enabled_de_queries_report_source_configuration_order(void)
{
    uint32_t count;
    struct mod_telemetry_de_status status;

    test_source_de_enabled_index_list[0][0] = 1U;
    test_source_de_enabled_index_list[1][0] = 0U;
    test_source_ctx[0].de_enabled_count = 1U;
    test_source_ctx[1].de_enabled_count = 1U;
    telemetry_ctx.total_de_enabled_count = 2U;
    test_de_status[1][0].ts_enabled = true;
    test_de_status[1][0].curr_shmti_ctx = &test_shmti_ctx[1];
    test_de_status[1][0].shmti_de_offset = 16U;
    test_de_status[0][1].curr_shmti_ctx = &test_shmti_ctx[0];
    test_de_status[0][1].shmti_de_offset = 32U;

    TEST_ASSERT_EQUAL(FWK_SUCCESS, telemetry_get_enabled_de_count(&count));
    TEST_ASSERT_EQUAL_UINT32(2U, count);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, telemetry_get_enabled_de(0U, &status));
    TEST_ASSERT_EQUAL_UINT32(test_de_desc[0][1].de_id, status.de_id);
    TEST_ASSERT_FALSE(status.ts_enabled);
    TEST_ASSERT_EQUAL_UINT32(test_shmti_info[0].shmti_id, status.shmti_id);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, telemetry_get_enabled_de(1U, &status));
    TEST_ASSERT_EQUAL_UINT32(test_de_desc[1][0].de_id, status.de_id);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, telemetry_get_enabled_de(2U, &status));
    TEST_ASSERT_EQUAL(FWK_E_PARAM, telemetry_get_enabled_de(0U, NULL));

    TEST_ASSERT_EQUAL(FWK_E_PARAM, telemetry_get_enabled_de_count(NULL));
}

void test_find_source_enabled_de_index_reports_source_list_position(void)
{
    uint32_t enabled_de_index;

    test_source_de_enabled_index_list[0][0] = 1U;
    test_source_ctx[0].de_enabled_count = 1U;

    TEST_ASSERT_TRUE(find_source_enabled_de_index(
        &test_source_ctx[0], 1U, &enabled_de_index));
    TEST_ASSERT_EQUAL_UINT32(0U, enabled_de_index);
    TEST_ASSERT_FALSE(find_source_enabled_de_index(
        &test_source_ctx[0], 0U, &enabled_de_index));
}

void test_enable_disable_and_reenable_preserve_per_source_order(void)
{
    telemetry_de_handle_st first;
    telemetry_de_handle_st middle;
    telemetry_de_handle_st last;
    telemetry_de_handle_st reenabled;
    uint32_t de_offset;
    uint32_t blk_ts_offset;
    struct mod_telemetry_de_status status;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        test_enable_de(
            false,
            test_de_desc[0][1].de_id,
            test_shmti_info[0].shmti_id,
            &first,
            &de_offset,
            &blk_ts_offset));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        test_enable_de(
            false,
            test_de_desc[1][0].de_id,
            test_shmti_info[1].shmti_id,
            &middle,
            &de_offset,
            &blk_ts_offset));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        test_enable_de(
            false,
            test_de_desc[0][0].de_id,
            test_shmti_info[0].shmti_id,
            &last,
            &de_offset,
            &blk_ts_offset));

    TEST_ASSERT_EQUAL(FWK_SUCCESS, telemetry_get_enabled_de(0U, &status));
    TEST_ASSERT_EQUAL_UINT32(test_de_desc[0][1].de_id, status.de_id);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, telemetry_get_enabled_de(1U, &status));
    TEST_ASSERT_EQUAL_UINT32(test_de_desc[0][0].de_id, status.de_id);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, telemetry_get_enabled_de(2U, &status));
    TEST_ASSERT_EQUAL_UINT32(test_de_desc[1][0].de_id, status.de_id);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, disable_de_handle(middle));
    TEST_ASSERT_EQUAL(FWK_SUCCESS, telemetry_get_enabled_de(1U, &status));
    TEST_ASSERT_EQUAL_UINT32(test_de_desc[0][0].de_id, status.de_id);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        test_enable_de(
            false,
            test_de_desc[1][0].de_id,
            test_shmti_info[1].shmti_id,
            &reenabled,
            &de_offset,
            &blk_ts_offset));
    TEST_ASSERT_EQUAL(FWK_SUCCESS, telemetry_get_enabled_de(2U, &status));
    TEST_ASSERT_EQUAL_UINT32(test_de_desc[1][0].de_id, status.de_id);
}

void test_enable_rejects_generic_capacity_before_source_enable(void)
{
    struct mod_telemetry_config config = test_config;
    telemetry_de_handle_st handle;
    uint32_t de_offset;
    uint32_t blk_ts_offset;

    config.max_enabled_de_count = 1U;
    telemetry_ctx.config = &config;
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        test_enable_de(
            false,
            test_de_desc[0][0].de_id,
            test_shmti_info[0].shmti_id,
            &handle,
            &de_offset,
            &blk_ts_offset));
    TEST_ASSERT_EQUAL(
        FWK_E_RANGE,
        test_enable_de(
            false,
            test_de_desc[0][1].de_id,
            test_shmti_info[0].shmti_id,
            &handle,
            &de_offset,
            &blk_ts_offset));
    TEST_ASSERT_EQUAL_UINT32(1U, source_enable_count);
}

void test_enable_and_disable_support_source_without_activation_hooks(void)
{
    telemetry_de_handle_st de_handle;
    uint32_t blk_ts_offset;
    uint32_t shmti_de_offset;

    test_source_ctx[0].api = &test_source_api_without_activation_hooks;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        test_enable_de(
            false,
            test_de_desc[0][0].de_id,
            test_shmti_info[0].shmti_id,
            &de_handle,
            &shmti_de_offset,
            &blk_ts_offset));
    TEST_ASSERT_EQUAL_UINT32(0U, source_enable_count);
    TEST_ASSERT_EQUAL_UINT32(1U, test_source_ctx[0].de_enabled_count);
    TEST_ASSERT_EQUAL_UINT32(0U, test_source_ctx[0].de_enabled_index_list[0]);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, disable_de_handle(de_handle));
    TEST_ASSERT_EQUAL_UINT32(0U, source_disable_count);
    TEST_ASSERT_EQUAL_UINT32(0U, test_source_ctx[0].de_enabled_count);
}

void test_de_id_api_rejects_duplicate_enable(void)
{
    uint32_t blk_ts_offset;
    uint32_t de_id = test_de_desc[0][0].de_id;
    uint32_t shmti_de_offset;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        telemetry_enable_de(
            de_id,
            test_shmti_info[0].shmti_id,
            false,
            &shmti_de_offset,
            &blk_ts_offset));
    TEST_ASSERT_EQUAL_UINT32(1U, source_enable_count);

    TEST_ASSERT_EQUAL(
        FWK_E_STATE,
        telemetry_enable_de(
            de_id,
            test_shmti_info[0].shmti_id,
            false,
            &shmti_de_offset,
            &blk_ts_offset));
    TEST_ASSERT_EQUAL_UINT32(1U, source_enable_count);
    TEST_ASSERT_EQUAL(
        FWK_E_STATE,
        telemetry_enable_de(
            de_id,
            test_shmti_info[0].shmti_id,
            true,
            &shmti_de_offset,
            &blk_ts_offset));
    TEST_ASSERT_EQUAL_UINT32(1U, source_enable_count);
}

void test_enable_event_rejects_duplicate_enable(void)
{
    telemetry_de_handle_st first_handle;
    telemetry_de_handle_st duplicate_handle;
    uint32_t first_de_offset;
    uint32_t duplicate_de_offset;
    uint32_t blk_ts_offset;
    uint32_t de_id = test_de_desc[0][0].de_id;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        test_enable_de(
            false,
            de_id,
            test_shmti_info[0].shmti_id,
            &first_handle,
            &first_de_offset,
            &blk_ts_offset));
    TEST_ASSERT_EQUAL(
        FWK_E_STATE,
        test_enable_de(
            false,
            de_id,
            test_shmti_info[0].shmti_id,
            &duplicate_handle,
            &duplicate_de_offset,
            &blk_ts_offset));
    TEST_ASSERT_EQUAL_UINT32(1U, source_enable_count);
    TEST_ASSERT_EQUAL_UINT32(1U, telemetry_ctx.total_de_enabled_count);

    TEST_ASSERT_EQUAL(
        FWK_E_STATE,
        test_enable_de(
            true,
            de_id,
            test_shmti_info[0].shmti_id,
            &duplicate_handle,
            &duplicate_de_offset,
            &blk_ts_offset));
    TEST_ASSERT_EQUAL_UINT32(1U, source_enable_count);
    TEST_ASSERT_EQUAL_UINT32(1U, telemetry_ctx.total_de_enabled_count);
}

void test_disable_by_id_requires_enabled_de(void)
{
    uint32_t blk_ts_offset;
    uint32_t de_id = test_de_desc[1][1].de_id;
    uint32_t shmti_de_offset;

    TEST_ASSERT_EQUAL(FWK_E_STATE, scmi_protocol_support_api.disable_de(de_id));
    TEST_ASSERT_EQUAL_UINT32(0U, source_disable_count);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        telemetry_enable_de(
            de_id,
            test_shmti_info[1].shmti_id,
            false,
            &shmti_de_offset,
            &blk_ts_offset));
    TEST_ASSERT_EQUAL(FWK_SUCCESS, scmi_protocol_support_api.disable_de(de_id));
    TEST_ASSERT_EQUAL_UINT32(1U, source_disable_count);
    TEST_ASSERT_EQUAL(FWK_E_STATE, scmi_protocol_support_api.disable_de(de_id));
    TEST_ASSERT_EQUAL_UINT32(1U, source_disable_count);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, scmi_protocol_support_api.disable_de(0U));
}

void test_get_de_status_distinguishes_enabled_state(void)
{
    bool enabled;
    struct mod_telemetry_de_status status;
    uint32_t blk_ts_offset;
    uint32_t de_id = test_de_desc[0][0].de_id;
    uint32_t shmti_de_offset;

    memset(&status, 0xA5, sizeof(status));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        scmi_protocol_support_api.get_de_status(de_id, &enabled, &status));
    TEST_ASSERT_FALSE(enabled);
    TEST_ASSERT_EACH_EQUAL_UINT8(0U, &status, sizeof(status));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        telemetry_enable_de(
            de_id,
            test_shmti_info[0].shmti_id,
            true,
            &shmti_de_offset,
            &blk_ts_offset));
    memset(&status, 0, sizeof(status));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        scmi_protocol_support_api.get_de_status(de_id, &enabled, &status));
    TEST_ASSERT_TRUE(enabled);
    TEST_ASSERT_EQUAL_UINT32(de_id, status.de_id);
    TEST_ASSERT_TRUE(status.ts_enabled);
    TEST_ASSERT_EQUAL_UINT32(test_shmti_info[0].shmti_id, status.shmti_id);
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        scmi_protocol_support_api.get_de_status(0U, &enabled, &status));
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        scmi_protocol_support_api.get_de_status(de_id, NULL, &status));
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        scmi_protocol_support_api.get_de_status(de_id, &enabled, NULL));
}

void test_protocol_api_disable_all_clears_per_source_enabled_lists(void)
{
    struct mod_telemetry_de_status status;
    uint32_t blk_ts_offset;
    uint32_t count;
    uint32_t shmti_de_offset;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        telemetry_enable_de(
            test_de_desc[0][1].de_id,
            test_shmti_info[0].shmti_id,
            false,
            &shmti_de_offset,
            &blk_ts_offset));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        telemetry_enable_de(
            test_de_desc[1][0].de_id,
            test_shmti_info[1].shmti_id,
            true,
            &shmti_de_offset,
            &blk_ts_offset));

    TEST_ASSERT_NOT_NULL(scmi_protocol_support_api.disable_all_de);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, scmi_protocol_support_api.disable_all_de());
    TEST_ASSERT_EQUAL(FWK_SUCCESS, telemetry_get_enabled_de_count(&count));
    TEST_ASSERT_EQUAL_UINT32(0U, count);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, telemetry_get_enabled_de(0U, &status));
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_telemetry_init_rejects_zero_enabled_de_capacity);
    RUN_TEST(test_telemetry_init_rejects_missing_sampling_rates);
    RUN_TEST(test_telemetry_init_rejects_zero_sampling_rate_count);
    RUN_TEST(test_telemetry_init_rejects_zero_discrete_sampling_rate);
    RUN_TEST(test_telemetry_init_rejects_oversized_sampling_rates);
    RUN_TEST(test_telemetry_init_rejects_unknown_interval_format);
    RUN_TEST(test_telemetry_init_rejects_invalid_linear_intervals);
    RUN_TEST(test_telemetry_init_accepts_valid_interval_formats);
    RUN_TEST(test_get_de_desc_routes_indexes_across_sources);
    RUN_TEST(test_get_de_name_forwards_buffer_size);
    RUN_TEST(test_telemetry_start_zero_initializes_de_status_list);
    RUN_TEST(test_write_de_metadata_marks_all_multiline_de_lines_timestamped);
    RUN_TEST(test_write_de_metadata_rounds_partial_payload_to_next_line);
    RUN_TEST(
        test_enable_line_ts_multiline_de_allocates_all_lines_as_timestamped);
    RUN_TEST(
        test_enable_line_ts_partial_de_allocates_complete_timestamped_lines);
    RUN_TEST(test_write_de_data_repeats_timestamp_for_multiline_de);
    RUN_TEST(test_write_de_data_uses_enabled_de_mapping);
    RUN_TEST(test_write_de_data_marks_unavailable_line_invalid);
    RUN_TEST(test_update_recovers_invalid_de_on_next_sample);
    RUN_TEST(test_telemetry_enable_without_de_does_not_start_timer);
    RUN_TEST(test_enable_first_de_starts_timer);
    RUN_TEST(test_enable_additional_de_does_not_restart_timer);
    RUN_TEST(test_enable_source_failure_rolls_back_shmti_allocation);
    RUN_TEST(test_enable_timer_failure_rolls_back_enabled_de);
    RUN_TEST(test_telemetry_enable_with_de_starts_timer);
    RUN_TEST(test_telemetry_enable_repeated_call_succeeds);
    RUN_TEST(test_get_config_reports_generic_telemetry_state);
    RUN_TEST(test_telemetry_enable_propagates_timer_start_failure);
    RUN_TEST(test_start_telemetry_update_rejects_invalid_state);
    RUN_TEST(test_timer_callback_queues_update_event);
    RUN_TEST(test_timer_callback_skips_duplicate_update_event);
    RUN_TEST(test_timer_callback_clears_pending_on_queue_failure);
    RUN_TEST(test_update_event_exits_after_telemetry_stop);
    RUN_TEST(test_update_event_collects_data_and_writes_shmti);
    RUN_TEST(test_write_data_rejects_first_shmti_lock_failure);
    RUN_TEST(test_write_data_restores_prior_shmti_after_lock_failure);
    RUN_TEST(test_write_data_propagates_shmti_unlock_failure);
    RUN_TEST(test_update_uses_each_source_enabled_de_index_list);
    RUN_TEST(test_disable_final_de_with_inactive_timer_does_not_stop_timer);
    RUN_TEST(test_disable_de_rejects_missing_enabled_index);
    RUN_TEST(test_disable_final_de_with_active_timer_stops_timer);
    RUN_TEST(test_disable_non_final_de_keeps_timer_running);
    RUN_TEST(test_write_de_data_uses_compacted_enabled_de_mapping);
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
    RUN_TEST(test_sampling_rate_validation_uses_discrete_values);
    RUN_TEST(test_sampling_rate_validation_uses_linear_range_and_step);
    RUN_TEST(test_sampling_rate_validation_rejects_unknown_format);
    RUN_TEST(test_sampling_rate_validation_rejects_missing_config);
    RUN_TEST(test_sampling_rate_validation_checks_timer_limit);
    RUN_TEST(test_telemetry_reset_clears_all_runtime_state);
    RUN_TEST(test_telemetry_reset_with_inactive_timer_skips_stop);
    RUN_TEST(test_telemetry_reset_enabled_without_de);
    RUN_TEST(test_telemetry_can_be_reconfigured_after_reset);
    RUN_TEST(test_telemetry_reset_propagates_timer_stop_failure);
    RUN_TEST(test_telemetry_reset_propagates_source_disable_failure);
    RUN_TEST(test_telemetry_reset_propagates_shmti_verify_failure);
    RUN_TEST(test_enabled_de_queries_report_source_configuration_order);
    RUN_TEST(test_find_source_enabled_de_index_reports_source_list_position);
    RUN_TEST(test_enable_disable_and_reenable_preserve_per_source_order);
    RUN_TEST(test_enable_rejects_generic_capacity_before_source_enable);
    RUN_TEST(test_enable_and_disable_support_source_without_activation_hooks);
    RUN_TEST(test_de_id_api_rejects_duplicate_enable);
    RUN_TEST(test_enable_event_rejects_duplicate_enable);
    RUN_TEST(test_disable_by_id_requires_enabled_de);
    RUN_TEST(test_get_de_status_distinguishes_enabled_state);
    RUN_TEST(test_protocol_api_disable_all_clears_per_source_enabled_lists);

    return UNITY_END();
}
