/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "scp_unity.h"
#include "telemetry_client_metrics.h"
#include "unity.h"

#include <Mockfwk_id.h>
#include <Mockfwk_mm.h>
#include <Mockfwk_module.h>

#include <fwk_macros.h>
#include <fwk_module_idx.h>

#include <stdint.h>
#include <string.h>

#include UNIT_TEST_SRC

#define TEST_DE_COUNT             2U
#define TEST_MAX_DE_COUNT         3U
#define TEST_DE_NAME_SIZE         16U
#define TEST_SOURCE_IDX           3U
#define TEST_OTHER_SOURCE_IDX     4U
#define TEST_PAYLOAD_QWORDS       2U
#define TEST_DE_DATA_QWORDS       1U
#define TEST_DE_DATA_SIZE         sizeof(uint64_t)
#define TEST_TIMESTAMP            UINT64_C(0x12345678)
#define TEST_LINE_TS_RATE_KHZ     1000U
#define TEST_PRODUCT_SAMPLE_COUNT 12U

#define TEST_DE0_PAYLOAD_WORD0 UINT64_C(10)
#define TEST_DE0_PAYLOAD_WORD1 UINT64_C(25)
#define TEST_DE0_METRIC_VALUE  (TEST_DE0_PAYLOAD_WORD0 + TEST_DE0_PAYLOAD_WORD1)

#define TEST_DE1_PAYLOAD_WORD0 UINT64_C(50)
#define TEST_DE1_PAYLOAD_WORD1 UINT64_C(75)
#define TEST_DE1_METRIC_VALUE  (TEST_DE1_PAYLOAD_WORD0 + TEST_DE1_PAYLOAD_WORD1)

#define TEST_DE2_PAYLOAD_WORD0 UINT64_C(100)
#define TEST_DE2_PAYLOAD_WORD1 UINT64_C(7)
#define TEST_DE2_METRIC_VALUE  (TEST_DE2_PAYLOAD_WORD0 + TEST_DE2_PAYLOAD_WORD1)

static struct mod_telemetry_de_data de_data_list[TEST_MAX_DE_COUNT];
static uint8_t *raw_payloads[TEST_MAX_DE_COUNT];
static size_t raw_payload_size_bytes[TEST_MAX_DE_COUNT];
static uint64_t *payload_qwords[TEST_MAX_DE_COUNT];
static uint64_t raw_payload_buffer[TEST_MAX_DE_COUNT][TEST_PAYLOAD_QWORDS];
static uint64_t payload_qword_buffer[TEST_MAX_DE_COUNT][TEST_DE_DATA_QWORDS];
static uint32_t get_data_payload[TEST_PRODUCT_SAMPLE_COUNT];
static uint64_t product_metric_data_buffer[TEST_DE_DATA_QWORDS];
static unsigned int get_source_desc_count;
static unsigned int get_source_sample_count;

/* Sum the first two source payload words and record the metric value. */
static int test_process_metric(
    const struct mod_smcf_service_source_sample *sample,
    struct mod_telemetry_de_data *de_data)
{
    const uint64_t *payload = sample->payload;

    de_data->data[0] = payload[0] + payload[1];

    return FWK_SUCCESS;
}

/* Return a metric processing error for propagation tests. */
static int test_process_metric_fail(
    const struct mod_smcf_service_source_sample *sample,
    struct mod_telemetry_de_data *de_data)
{
    (void)sample;
    (void)de_data;

    return FWK_E_DATA;
}

/* Provide a source descriptor with the test payload size. */
static int test_get_source_desc(
    uint32_t source_idx,
    struct mod_smcf_service_source_desc *desc)
{
    get_source_desc_count++;

    TEST_ASSERT_EQUAL(TEST_SOURCE_IDX, source_idx);
    TEST_ASSERT_NOT_NULL(desc);

    *desc = (struct mod_smcf_service_source_desc){
        .plt_source_id = source_idx,
        .payload_size_bytes = sizeof(raw_payload_buffer[0]),
    };

    return FWK_SUCCESS;
}

/* Provide a source descriptor for DEs backed by different source indices. */
static int test_get_multi_source_desc(
    uint32_t source_idx,
    struct mod_smcf_service_source_desc *desc)
{
    get_source_desc_count++;

    TEST_ASSERT_TRUE(
        (source_idx == TEST_SOURCE_IDX) ||
        (source_idx == TEST_OTHER_SOURCE_IDX));
    TEST_ASSERT_NOT_NULL(desc);

    *desc = (struct mod_smcf_service_source_desc){
        .plt_source_id = source_idx,
        .payload_size_bytes = sizeof(raw_payload_buffer[0]),
    };

    return FWK_SUCCESS;
}

/* Return a source descriptor error for cleanup tests. */
static int test_get_source_desc_fail(
    uint32_t source_idx,
    struct mod_smcf_service_source_desc *desc)
{
    (void)source_idx;
    (void)desc;

    return FWK_E_DATA;
}

/* Provide a source descriptor with an invalid zero-sized payload. */
static int test_get_source_desc_zero_payload(
    uint32_t source_idx,
    struct mod_smcf_service_source_desc *desc)
{
    get_source_desc_count++;

    TEST_ASSERT_EQUAL(TEST_SOURCE_IDX, source_idx);
    TEST_ASSERT_NOT_NULL(desc);

    *desc = (struct mod_smcf_service_source_desc){
        .plt_source_id = source_idx,
        .payload_size_bytes = 0U,
    };

    return FWK_SUCCESS;
}

/* Populate a valid source sample with payload data and timestamp. */
static int test_get_source_sample(
    uint32_t source_idx,
    struct mod_smcf_service_source_sample *sample)
{
    uint64_t *payload;

    get_source_sample_count++;

    TEST_ASSERT_EQUAL(TEST_SOURCE_IDX, source_idx);
    TEST_ASSERT_NOT_NULL(sample);
    TEST_ASSERT_NOT_NULL(sample->payload);
    TEST_ASSERT_GREATER_OR_EQUAL(
        sizeof(raw_payload_buffer[0]), sample->payload_size_bytes);

    payload = sample->payload;
    if (payload == raw_payload_buffer[1]) {
        payload[0] = TEST_DE1_PAYLOAD_WORD0;
        payload[1] = TEST_DE1_PAYLOAD_WORD1;
    } else {
        payload[0] = TEST_DE0_PAYLOAD_WORD0;
        payload[1] = TEST_DE0_PAYLOAD_WORD1;
    }
    sample->payload_size_bytes = sizeof(raw_payload_buffer[0]);
    sample->timestamp = TEST_TIMESTAMP;
    sample->valid = true;
    sample->enabled = true;
    sample->timestamp_enabled = true;

    return FWK_SUCCESS;
}

/* Populate source samples for DEs backed by different source indices. */
static int test_get_multi_source_sample(
    uint32_t source_idx,
    struct mod_smcf_service_source_sample *sample)
{
    uint64_t *payload;

    get_source_sample_count++;

    TEST_ASSERT_TRUE(
        (source_idx == TEST_SOURCE_IDX) ||
        (source_idx == TEST_OTHER_SOURCE_IDX));
    TEST_ASSERT_NOT_NULL(sample);
    TEST_ASSERT_NOT_NULL(sample->payload);
    TEST_ASSERT_GREATER_OR_EQUAL(
        sizeof(raw_payload_buffer[0]), sample->payload_size_bytes);

    payload = sample->payload;
    if (source_idx == TEST_OTHER_SOURCE_IDX) {
        payload[0] = TEST_DE2_PAYLOAD_WORD0;
        payload[1] = TEST_DE2_PAYLOAD_WORD1;
    } else if (payload == raw_payload_buffer[1]) {
        payload[0] = TEST_DE1_PAYLOAD_WORD0;
        payload[1] = TEST_DE1_PAYLOAD_WORD1;
    } else {
        payload[0] = TEST_DE0_PAYLOAD_WORD0;
        payload[1] = TEST_DE0_PAYLOAD_WORD1;
    }

    sample->payload_size_bytes = sizeof(raw_payload_buffer[0]);
    sample->timestamp = TEST_TIMESTAMP;
    sample->valid = true;
    sample->enabled = true;
    sample->timestamp_enabled = true;

    return FWK_SUCCESS;
}

/* Mark samples from the second test source invalid. */
static int test_get_multi_source_sample_invalid_other(
    uint32_t source_idx,
    struct mod_smcf_service_source_sample *sample)
{
    int status = test_get_multi_source_sample(source_idx, sample);

    if ((status == FWK_SUCCESS) && (source_idx == TEST_OTHER_SOURCE_IDX)) {
        sample->valid = false;
    }

    return status;
}

/* Populate an invalid source sample with timestamp data. */
static int test_get_source_sample_invalid(
    uint32_t source_idx,
    struct mod_smcf_service_source_sample *sample)
{
    get_source_sample_count++;

    TEST_ASSERT_EQUAL(TEST_SOURCE_IDX, source_idx);
    TEST_ASSERT_NOT_NULL(sample);

    sample->valid = false;
    sample->timestamp = TEST_TIMESTAMP;
    sample->timestamp_enabled = true;

    return FWK_SUCCESS;
}

/* Return an invalid first DE sample followed by a valid second DE sample. */
static int test_get_source_sample_first_invalid(
    uint32_t source_idx,
    struct mod_smcf_service_source_sample *sample)
{
    uint64_t *payload;

    get_source_sample_count++;

    TEST_ASSERT_EQUAL(TEST_SOURCE_IDX, source_idx);
    TEST_ASSERT_NOT_NULL(sample);
    TEST_ASSERT_NOT_NULL(sample->payload);

    if (sample->payload == raw_payload_buffer[0]) {
        sample->valid = false;
        return FWK_SUCCESS;
    }

    payload = sample->payload;
    payload[0] = TEST_DE1_PAYLOAD_WORD0;
    payload[1] = TEST_DE1_PAYLOAD_WORD1;
    sample->payload_size_bytes = sizeof(raw_payload_buffer[0]);
    sample->timestamp = TEST_TIMESTAMP;
    sample->valid = true;
    sample->enabled = true;
    sample->timestamp_enabled = true;

    return FWK_SUCCESS;
}

/* Populate a valid source sample without timestamp data. */
static int test_get_source_sample_no_timestamp(
    uint32_t source_idx,
    struct mod_smcf_service_source_sample *sample)
{
    uint64_t *payload;

    get_source_sample_count++;

    TEST_ASSERT_EQUAL(TEST_SOURCE_IDX, source_idx);
    TEST_ASSERT_NOT_NULL(sample);
    TEST_ASSERT_NOT_NULL(sample->payload);

    payload = sample->payload;
    payload[0] = TEST_DE0_PAYLOAD_WORD0;
    payload[1] = TEST_DE0_PAYLOAD_WORD1;
    sample->payload_size_bytes = sizeof(raw_payload_buffer[0]);
    sample->timestamp = TEST_TIMESTAMP;
    sample->valid = true;
    sample->enabled = true;
    sample->timestamp_enabled = false;

    return FWK_SUCCESS;
}

/* Return a source sample error for propagation tests. */
static int test_get_source_sample_fail(
    uint32_t source_idx,
    struct mod_smcf_service_source_sample *sample)
{
    (void)source_idx;
    (void)sample;

    return FWK_E_DEVICE;
}

static const struct mod_smcf_service_source_api test_source_api = {
    .get_source_desc = test_get_source_desc,
    .get_source_sample = test_get_source_sample,
};

static const struct mod_telemetry_de_desc test_de_desc_table[TEST_DE_COUNT] = {
    [0] = {
        .de_id = 0U,
        .de_data_size = TEST_DE_DATA_SIZE,
    },
    [1] = {
        .de_id = 1U,
        .de_data_size = TEST_DE_DATA_SIZE,
    },
};

static const struct mod_telemetry_client_de_config
    test_de_config_table[TEST_DE_COUNT] = {
    [0] = {
        .plt_source_id = TEST_SOURCE_IDX,
        .name = "first_de_name_is_longer_than_sixteen_bytes",
        .line_ts_rate_khz = TEST_LINE_TS_RATE_KHZ,
        .process_metric = test_process_metric,
    },
    [1] = {
        .plt_source_id = TEST_SOURCE_IDX,
        .name = "second_de",
        .process_metric = test_process_metric,
    },
};

static const struct mod_telemetry_client_config test_config = {
    .source_api_id = FWK_ID_API_INIT(
        FWK_MODULE_IDX_SMCF_SERVICE,
        MOD_SMCF_SERVICE_API_IDX_SOURCE),
    .de_desc_table = test_de_desc_table,
    .de_config_table = test_de_config_table,
    .de_count = TEST_DE_COUNT,
};

/* Set fwk_mm_calloc() mock expectations for DE tables and payload buffers. */
static void expect_mock_calloc_for_de_tables(uint32_t payload_de_count)
{
    uint32_t idx;
    uint32_t de_count = telemetry_client_ctx.config->de_count;

    fwk_mm_calloc_ExpectAndReturn(
        de_count, sizeof(de_data_list[0]), de_data_list);
    fwk_mm_calloc_ExpectAndReturn(
        de_count, sizeof(raw_payloads[0]), raw_payloads);
    fwk_mm_calloc_ExpectAndReturn(
        de_count, sizeof(raw_payload_size_bytes[0]), raw_payload_size_bytes);
    fwk_mm_calloc_ExpectAndReturn(
        de_count, sizeof(payload_qwords[0]), payload_qwords);

    for (idx = 0; idx < payload_de_count; idx++) {
        fwk_mm_calloc_ExpectAndReturn(
            TEST_PAYLOAD_QWORDS, sizeof(uint64_t), raw_payload_buffer[idx]);
        fwk_mm_calloc_ExpectAndReturn(
            TEST_DE_DATA_QWORDS, sizeof(uint64_t), payload_qword_buffer[idx]);
    }
}

/*
 * Set fwk_mm_calloc() expectations when a top-level table allocation fails.
 */
static void expect_mock_calloc_table_failure(void)
{
    fwk_mm_calloc_ExpectAndReturn(TEST_DE_COUNT, sizeof(de_data_list[0]), NULL);
    fwk_mm_calloc_ExpectAndReturn(
        TEST_DE_COUNT, sizeof(raw_payloads[0]), raw_payloads);
    fwk_mm_calloc_ExpectAndReturn(
        TEST_DE_COUNT,
        sizeof(raw_payload_size_bytes[0]),
        raw_payload_size_bytes);
    fwk_mm_calloc_ExpectAndReturn(
        TEST_DE_COUNT, sizeof(payload_qwords[0]), payload_qwords);
}

/* Set allocation expectations for a per-DE buffer allocation failure. */
static void expect_mock_calloc_de_buffer_failure(bool raw_payload_failure)
{
    fwk_mm_calloc_ExpectAndReturn(
        TEST_DE_COUNT, sizeof(de_data_list[0]), de_data_list);
    fwk_mm_calloc_ExpectAndReturn(
        TEST_DE_COUNT, sizeof(raw_payloads[0]), raw_payloads);
    fwk_mm_calloc_ExpectAndReturn(
        TEST_DE_COUNT,
        sizeof(raw_payload_size_bytes[0]),
        raw_payload_size_bytes);
    fwk_mm_calloc_ExpectAndReturn(
        TEST_DE_COUNT, sizeof(payload_qwords[0]), payload_qwords);
    fwk_mm_calloc_ExpectAndReturn(
        TEST_PAYLOAD_QWORDS,
        sizeof(uint64_t),
        raw_payload_failure ? NULL : raw_payload_buffer[0]);
    fwk_mm_calloc_ExpectAndReturn(
        TEST_DE_DATA_QWORDS,
        sizeof(uint64_t),
        raw_payload_failure ? payload_qword_buffer[0] : NULL);
}

/* Initialize telemetry_client and build DE tables for success-path tests. */
static void init_client_success(void)
{
    int status;
    uint32_t num_de;
    const struct mod_telemetry_de_desc *de_list;

    status =
        telemetry_client_init(fwk_module_id_telemetry_client, 0U, &test_config);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    telemetry_client_ctx.source_api = &test_source_api;
    expect_mock_calloc_for_de_tables(TEST_DE_COUNT);

    status = init_de_tables();
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = telemetry_client_get_de_list(&num_de, &de_list);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(TEST_DE_COUNT, num_de);
    TEST_ASSERT_EQUAL_PTR(test_de_desc_table, de_list);
}

/*
 * Initialize telemetry_client with a local configuration for test-specific
 * DEs.
 */
static void init_client_with_config(
    const struct mod_telemetry_client_config *config,
    const struct mod_smcf_service_source_api *source_api,
    uint32_t expected_de_count)
{
    int status;
    uint32_t num_de;
    const struct mod_telemetry_de_desc *de_list;

    status = telemetry_client_init(fwk_module_id_telemetry_client, 0U, config);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    telemetry_client_ctx.source_api = source_api;
    expect_mock_calloc_for_de_tables(expected_de_count);

    status = init_de_tables();
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = telemetry_client_get_de_list(&num_de, &de_list);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(expected_de_count, num_de);
    TEST_ASSERT_EQUAL_PTR(config->de_desc_table, de_list);
}

/* Request the first configured DEs in their source-local index order. */
static int get_first_de_data(
    struct mod_telemetry_de_data **data_array,
    uint32_t de_count)
{
    static const uint32_t de_indices[TEST_MAX_DE_COUNT] = { 0U, 1U, 2U };

    return telemetry_client_get_data(de_indices, de_count, data_array);
}

/* Prepare a product metric sample using the static SI0 telemetry callbacks. */
static void init_product_metric_sample(
    struct mod_smcf_service_source_sample *sample,
    struct mod_telemetry_de_data *de_data)
{
    *sample = (struct mod_smcf_service_source_sample){
        .payload = get_data_payload,
        .payload_size_bytes = sizeof(get_data_payload),
        .valid = true,
    };

    *de_data = (struct mod_telemetry_de_data){
        .data = product_metric_data_buffer,
        .data_qword_count = FWK_ARRAY_SIZE(product_metric_data_buffer),
    };
}

void setUp(void)
{
    memset(&telemetry_client_ctx, 0, sizeof(telemetry_client_ctx));
    memset(de_data_list, 0, sizeof(de_data_list));
    memset(raw_payloads, 0, sizeof(raw_payloads));
    memset(raw_payload_size_bytes, 0, sizeof(raw_payload_size_bytes));
    memset(payload_qwords, 0, sizeof(payload_qwords));
    memset(raw_payload_buffer, 0, sizeof(raw_payload_buffer));
    memset(payload_qword_buffer, 0, sizeof(payload_qword_buffer));
    memset(get_data_payload, 0, sizeof(get_data_payload));
    memset(product_metric_data_buffer, 0, sizeof(product_metric_data_buffer));
    get_source_desc_count = 0U;
    get_source_sample_count = 0U;
}

void tearDown(void)
{
    /* Do nothing */
}

/**
 * @brief Verify initialization rejects element-based configuration.
 *
 * Expects:
 * - Function returns `FWK_E_PARAM` when element count is non-zero.
 */
void test_telemetry_client_init_rejects_elements(void)
{
    int status;

    status =
        telemetry_client_init(fwk_module_id_telemetry_client, 1U, &test_config);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

/**
 * @brief Verify initialization stores the telemetry client configuration.
 *
 * Expects:
 * - Function returns `FWK_SUCCESS`.
 * - Module context stores the configuration pointer.
 */
void test_telemetry_client_init_success(void)
{
    int status;

    status =
        telemetry_client_init(fwk_module_id_telemetry_client, 0U, &test_config);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_PTR(&test_config, telemetry_client_ctx.config);
}

/**
 * @brief Verify initialization rejects a missing module configuration.
 *
 * Expects:
 * - Function returns `FWK_E_DATA`.
 */
void test_telemetry_client_init_rejects_null_config(void)
{
    int status;

    status = telemetry_client_init(fwk_module_id_telemetry_client, 0U, NULL);

    TEST_ASSERT_EQUAL(FWK_E_DATA, status);
}

/**
 * @brief Verify round 0 module bind connects to the SMCF source API.
 *
 * Expects:
 * - SMCF source API bind is attempted with the configured API ID.
 * - Function returns `FWK_SUCCESS`.
 */
void test_telemetry_client_bind_round0_success(void)
{
    int status;

    status =
        telemetry_client_init(fwk_module_id_telemetry_client, 0U, &test_config);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    fwk_id_is_type_ExpectAndReturn(
        fwk_module_id_telemetry_client, FWK_ID_TYPE_MODULE, true);
    fwk_id_is_equal_ExpectAndReturn(
        test_config.source_api_id, FWK_ID_NONE, false);
    fwk_id_get_module_idx_ExpectAndReturn(
        test_config.source_api_id, FWK_MODULE_IDX_SMCF_SERVICE);
    fwk_module_bind_ExpectAndReturn(
        FWK_ID_MODULE(FWK_MODULE_IDX_SMCF_SERVICE),
        test_config.source_api_id,
        &telemetry_client_ctx.source_api,
        FWK_SUCCESS);
    status = telemetry_client_bind(fwk_module_id_telemetry_client, 0U);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

/**
 * @brief Verify round 0 bind succeeds when no source API is configured.
 *
 * Expects:
 * - No module API bind is attempted.
 * - Function returns `FWK_SUCCESS`.
 */
void test_telemetry_client_bind_round0_no_source_api_success(void)
{
    static const struct mod_telemetry_client_config
        test_config_no_source_api = {
            .source_api_id = FWK_ID_NONE_INIT,
            .de_desc_table = test_de_desc_table,
            .de_config_table = test_de_config_table,
            .de_count = TEST_DE_COUNT,
        };

    int status;

    status = telemetry_client_init(
        fwk_module_id_telemetry_client, 0U, &test_config_no_source_api);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    fwk_id_is_type_ExpectAndReturn(
        fwk_module_id_telemetry_client, FWK_ID_TYPE_MODULE, true);
    fwk_id_is_equal_ExpectAndReturn(
        test_config_no_source_api.source_api_id, FWK_ID_NONE, true);
    status = telemetry_client_bind(fwk_module_id_telemetry_client, 0U);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

/**
 * @brief Verify round 0 bind propagates source API bind failures.
 *
 * Expects:
 * - SMCF source API bind is attempted.
 * - Function returns the same error code as `fwk_module_bind()`.
 */
void test_telemetry_client_bind_round0_fail_source_api_bind(void)
{
    int status;

    status =
        telemetry_client_init(fwk_module_id_telemetry_client, 0U, &test_config);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    fwk_id_is_type_ExpectAndReturn(
        fwk_module_id_telemetry_client, FWK_ID_TYPE_MODULE, true);
    fwk_id_is_equal_ExpectAndReturn(
        test_config.source_api_id, FWK_ID_NONE, false);
    fwk_id_get_module_idx_ExpectAndReturn(
        test_config.source_api_id, FWK_MODULE_IDX_SMCF_SERVICE);
    fwk_module_bind_ExpectAndReturn(
        FWK_ID_MODULE(FWK_MODULE_IDX_SMCF_SERVICE),
        test_config.source_api_id,
        &telemetry_client_ctx.source_api,
        FWK_E_ACCESS);

    status = telemetry_client_bind(fwk_module_id_telemetry_client, 0U);

    TEST_ASSERT_EQUAL(FWK_E_ACCESS, status);
}

/**
 * @brief Verify round 0 element bind is treated as a no-op.
 *
 * Expects:
 * - No module API bind is attempted.
 * - Function returns `FWK_SUCCESS`.
 */
void test_telemetry_client_bind_element_round0_success(void)
{
    int status;
    fwk_id_t id = FWK_ID_ELEMENT(FWK_MODULE_IDX_TELEMETRY_CLIENT, 0U);

    status =
        telemetry_client_init(fwk_module_id_telemetry_client, 0U, &test_config);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    fwk_id_is_type_ExpectAndReturn(id, FWK_ID_TYPE_MODULE, false);

    status = telemetry_client_bind(id, 0U);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

/**
 * @brief Verify bind rounds after round 0 are treated as no-ops.
 *
 * Expects:
 * - No module API bind is attempted.
 * - Function returns `FWK_SUCCESS`.
 */
void test_telemetry_client_bind_round1_success(void)
{
    int status;

    status =
        telemetry_client_init(fwk_module_id_telemetry_client, 0U, &test_config);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    telemetry_client_ctx.source_api = &test_source_api;
    expect_mock_calloc_for_de_tables(TEST_DE_COUNT);
    fwk_id_is_type_ExpectAndReturn(
        fwk_module_id_telemetry_client, FWK_ID_TYPE_MODULE, true);
    fwk_id_is_equal_ExpectAndReturn(
        test_config.source_api_id, FWK_ID_NONE, false);

    status = telemetry_client_bind(fwk_module_id_telemetry_client, 1U);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

/**
 * @brief Verify DE list retrieval builds the runtime DE tables.
 *
 * Expects:
 * - Function returns `FWK_SUCCESS` through the helper.
 * - Runtime DE tables are initialized from every configured DE.
 */
void test_telemetry_client_get_de_list_initializes_tables(void)
{
    init_client_success();

    TEST_ASSERT_TRUE(telemetry_client_ctx.initialized);
    TEST_ASSERT_EQUAL(TEST_DE_COUNT, telemetry_client_ctx.de_count);
    TEST_ASSERT_EQUAL(TEST_DE_COUNT, get_source_desc_count);
}

/**
 * @brief Verify DE list retrieval rejects missing output arguments.
 *
 * Expects:
 * - Function returns `FWK_E_PARAM` for each missing output argument.
 */
void test_telemetry_client_get_de_list_rejects_null_arguments(void)
{
    int status;
    uint32_t num_de;
    const struct mod_telemetry_de_desc *de_list;

    status = telemetry_client_get_de_list(NULL, &de_list);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);

    status = telemetry_client_get_de_list(&num_de, NULL);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

/**
 * @brief Verify DE table initialization requires the SMCF source API.
 *
 * Expects:
 * - Function returns `FWK_E_STATE` before allocating DE tables.
 */
void test_telemetry_client_get_de_list_fails_without_source_api(void)
{
    int status;
    uint32_t num_de;
    const struct mod_telemetry_de_desc *de_list;

    status =
        telemetry_client_init(fwk_module_id_telemetry_client, 0U, &test_config);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = telemetry_client_get_de_list(&num_de, &de_list);

    TEST_ASSERT_EQUAL(FWK_E_STATE, status);
}

/**
 * @brief Verify DE list retrieval supports an empty static DE config.
 *
 * Expects:
 * - Function returns `FWK_SUCCESS`.
 * - Number of DEs is zero and no runtime tables are allocated.
 */
void test_telemetry_client_get_de_list_accepts_zero_des(void)
{
    static const struct mod_telemetry_client_config test_config_zero_des = {
        .source_api_id = FWK_ID_API_INIT(
            FWK_MODULE_IDX_SMCF_SERVICE, MOD_SMCF_SERVICE_API_IDX_SOURCE),
        .de_desc_table = test_de_desc_table,
        .de_config_table = test_de_config_table,
        .de_count = 0U,
    };

    int status;
    uint32_t num_de = TEST_DE_COUNT;
    const struct mod_telemetry_de_desc *de_list = NULL;

    status = telemetry_client_init(
        fwk_module_id_telemetry_client, 0U, &test_config_zero_des);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    telemetry_client_ctx.source_api = &test_source_api;

    status = init_de_tables();
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    status = telemetry_client_get_de_list(&num_de, &de_list);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(0U, num_de);
    TEST_ASSERT_EQUAL_PTR(test_de_desc_table, de_list);
    TEST_ASSERT_TRUE(telemetry_client_ctx.initialized);
}

/**
 * @brief Verify DE list retrieval rejects a missing DE descriptor table.
 */
void test_telemetry_client_get_de_list_rejects_missing_de_desc_table(void)
{
    static const struct mod_telemetry_client_config
        test_config_null_de_desc_table = {
            .source_api_id = FWK_ID_API_INIT(
                FWK_MODULE_IDX_SMCF_SERVICE, MOD_SMCF_SERVICE_API_IDX_SOURCE),
            .de_desc_table = NULL,
            .de_config_table = test_de_config_table,
            .de_count = TEST_DE_COUNT,
        };
    int status;

    status = telemetry_client_init(
        fwk_module_id_telemetry_client, 0U, &test_config_null_de_desc_table);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    telemetry_client_ctx.source_api = &test_source_api;

    status = init_de_tables();
    TEST_ASSERT_EQUAL(FWK_E_DATA, status);
}

/**
 * @brief Verify DE list retrieval rejects a missing DE configuration table.
 */
void test_telemetry_client_get_de_list_rejects_missing_de_config_table(void)
{
    static const struct mod_telemetry_client_config
        test_config_null_de_config_table = {
            .source_api_id = FWK_ID_API_INIT(
                FWK_MODULE_IDX_SMCF_SERVICE, MOD_SMCF_SERVICE_API_IDX_SOURCE),
            .de_desc_table = test_de_desc_table,
            .de_config_table = NULL,
            .de_count = TEST_DE_COUNT,
        };

    int status;

    status = telemetry_client_init(
        fwk_module_id_telemetry_client, 0U, &test_config_null_de_config_table);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    telemetry_client_ctx.source_api = &test_source_api;

    status = init_de_tables();
    TEST_ASSERT_EQUAL(FWK_E_DATA, status);
}

/**
 * @brief Verify DE list retrieval rejects a missing DE name.
 */
void test_telemetry_client_get_de_list_rejects_missing_de_name(void)
{
    static const struct mod_telemetry_client_de_config
        test_null_name_de_config_table[] = {
        [0] = {
            .plt_source_id = TEST_SOURCE_IDX,
            .name = NULL,
            .process_metric = test_process_metric,
        },
    };
    static const struct mod_telemetry_client_config test_config_null_name = {
        .source_api_id = FWK_ID_API_INIT(
            FWK_MODULE_IDX_SMCF_SERVICE, MOD_SMCF_SERVICE_API_IDX_SOURCE),
        .de_desc_table = test_de_desc_table,
        .de_config_table = test_null_name_de_config_table,
        .de_count = FWK_ARRAY_SIZE(test_null_name_de_config_table),
    };

    int status;
    char name[TEST_DE_NAME_SIZE];

    status = telemetry_client_init(
        fwk_module_id_telemetry_client, 0U, &test_config_null_name);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    telemetry_client_ctx.source_api = &test_source_api;
    expect_mock_calloc_for_de_tables(0U);

    status = init_de_tables();
    TEST_ASSERT_EQUAL(FWK_E_DATA, status);

    status = telemetry_client_get_de_name(0U, name, sizeof(name));
    TEST_ASSERT_EQUAL(FWK_E_STATE, status);
}

/**
 * @brief Verify DE list retrieval rejects a missing metric callback.
 */
void test_telemetry_client_get_de_list_rejects_missing_metric_callback(void)
{
    static const struct mod_telemetry_client_de_config
        test_null_metric_de_config_table[] = {
        [0] = {
            .plt_source_id = TEST_SOURCE_IDX,
            .name = "first_de",
            .process_metric = NULL,
        },
    };
    static const struct mod_telemetry_client_config test_config_null_metric = {
        .source_api_id = FWK_ID_API_INIT(
            FWK_MODULE_IDX_SMCF_SERVICE, MOD_SMCF_SERVICE_API_IDX_SOURCE),
        .de_desc_table = test_de_desc_table,
        .de_config_table = test_null_metric_de_config_table,
        .de_count = FWK_ARRAY_SIZE(test_null_metric_de_config_table),
    };

    int status;

    status = telemetry_client_init(
        fwk_module_id_telemetry_client, 0U, &test_config_null_metric);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    telemetry_client_ctx.source_api = &test_source_api;
    expect_mock_calloc_for_de_tables(0U);

    status = init_de_tables();
    TEST_ASSERT_EQUAL(FWK_E_DATA, status);
}

/**
 * @brief Verify DE list retrieval rejects a zero-sized DE payload.
 */
void test_telemetry_client_get_de_list_rejects_zero_de_data_size(void)
{
    static const struct mod_telemetry_de_desc test_zero_size_de_desc_table[] = {
        [0] = {
            .de_id = 0U,
            .de_data_size = 0U,
        },
    };
    static const struct mod_telemetry_client_config
        test_config_zero_de_data_size = {
            .source_api_id = FWK_ID_API_INIT(
                FWK_MODULE_IDX_SMCF_SERVICE, MOD_SMCF_SERVICE_API_IDX_SOURCE),
            .de_desc_table = test_zero_size_de_desc_table,
            .de_config_table = test_de_config_table,
            .de_count = FWK_ARRAY_SIZE(test_zero_size_de_desc_table),
        };

    int status;

    status = telemetry_client_init(
        fwk_module_id_telemetry_client, 0U, &test_config_zero_de_data_size);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    telemetry_client_ctx.source_api = &test_source_api;
    expect_mock_calloc_for_de_tables(0U);

    status = init_de_tables();
    TEST_ASSERT_EQUAL(FWK_E_DATA, status);
}

/**
 * @brief Verify DE list retrieval rejects zero-sized SMCF source payloads.
 *
 * Expects:
 * - Source descriptor is queried once.
 * - Function returns `FWK_E_DATA` before payload buffers are allocated.
 */
void test_telemetry_client_get_de_list_rejects_zero_source_payload(void)
{
    static const struct mod_smcf_service_source_api
        test_zero_payload_source_api = {
            .get_source_desc = test_get_source_desc_zero_payload,
            .get_source_sample = test_get_source_sample,
        };

    int status;

    status =
        telemetry_client_init(fwk_module_id_telemetry_client, 0U, &test_config);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    telemetry_client_ctx.source_api = &test_zero_payload_source_api;
    expect_mock_calloc_for_de_tables(0U);

    status = init_de_tables();

    TEST_ASSERT_EQUAL(FWK_E_DATA, status);
    TEST_ASSERT_EQUAL(1U, get_source_desc_count);
}

/**
 * @brief Verify DE list retrieval propagates table allocation failures.
 *
 * Expects:
 * - Function returns `FWK_E_NOMEM`.
 * - Runtime DE table initialization is not marked complete.
 */
void test_telemetry_client_get_de_list_fails_on_table_allocation(void)
{
    int status;

    status =
        telemetry_client_init(fwk_module_id_telemetry_client, 0U, &test_config);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    telemetry_client_ctx.source_api = &test_source_api;
    expect_mock_calloc_table_failure();

    status = init_de_tables();

    TEST_ASSERT_EQUAL(FWK_E_NOMEM, status);
    TEST_ASSERT_FALSE(telemetry_client_ctx.initialized);
}

/**
 * @brief Verify initialization handles raw source-buffer allocation failure.
 */
void test_telemetry_client_get_de_list_fails_on_raw_buffer_allocation(void)
{
    int status;

    status =
        telemetry_client_init(fwk_module_id_telemetry_client, 0U, &test_config);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    telemetry_client_ctx.source_api = &test_source_api;
    expect_mock_calloc_de_buffer_failure(true);

    status = init_de_tables();

    TEST_ASSERT_EQUAL(FWK_E_NOMEM, status);
    TEST_ASSERT_FALSE(telemetry_client_ctx.initialized);
}

/**
 * @brief Verify initialization handles processed DE-buffer allocation failure.
 */
void test_telemetry_client_get_de_list_fails_on_de_data_allocation(void)
{
    int status;

    status =
        telemetry_client_init(fwk_module_id_telemetry_client, 0U, &test_config);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    telemetry_client_ctx.source_api = &test_source_api;
    expect_mock_calloc_de_buffer_failure(false);

    status = init_de_tables();

    TEST_ASSERT_EQUAL(FWK_E_NOMEM, status);
    TEST_ASSERT_FALSE(telemetry_client_ctx.initialized);
}

/**
 * @brief Verify DE names are copied within the caller-provided buffer.
 *
 * Expects:
 * - Function returns `FWK_SUCCESS`.
 * - Output name is truncated and null-terminated.
 */
void test_telemetry_client_get_de_name_truncates_to_buffer_size(void)
{
    int status;
    char name[TEST_DE_NAME_SIZE];

    init_client_success();

    memset(name, 0xAA, sizeof(name));

    status = telemetry_client_get_de_name(0U, name, sizeof(name));

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_STRING_LEN(
        "first_de_name_is_longer_than_sixteen_bytes", name, sizeof(name) - 1U);
    TEST_ASSERT_EQUAL('\0', name[sizeof(name) - 1U]);
}

/**
 * @brief Verify DE name retrieval rejects invalid arguments.
 *
 * Expects:
 * - Function returns `FWK_E_PARAM` for a null name buffer.
 * - Function returns `FWK_E_PARAM` for a zero-sized name buffer.
 * - Function returns `FWK_E_RANGE` for an invalid DE index.
 */
void test_telemetry_client_get_de_name_rejects_invalid_arguments(void)
{
    int status;
    char name[TEST_DE_NAME_SIZE];

    init_client_success();

    status = telemetry_client_get_de_name(0U, NULL, sizeof(name));
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);

    status = telemetry_client_get_de_name(0U, name, 0U);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);

    status = telemetry_client_get_de_name(TEST_DE_COUNT, name, sizeof(name));
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

/**
 * @brief Verify FastChannel attributes are zeroed for SHMTI-backed DEs.
 *
 * Expects:
 * - Function returns `FWK_SUCCESS`.
 * - FastChannel address and size fields are cleared.
 */
void test_telemetry_client_get_de_fch_attr_success(void)
{
    int status;
    struct mod_telemetry_de_fch_attr de_fch_attr = {
        .fch_addr_low = UINT32_MAX,
        .fch_addr_high = UINT32_MAX,
        .fch_size = UINT32_MAX,
    };

    init_client_success();

    status = telemetry_client_get_de_fch_attr(0U, &de_fch_attr);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(0U, de_fch_attr.fch_addr_low);
    TEST_ASSERT_EQUAL(0U, de_fch_attr.fch_addr_high);
    TEST_ASSERT_EQUAL(0U, de_fch_attr.fch_size);
}

/**
 * @brief Verify FastChannel attribute retrieval validates its arguments.
 *
 * Expects:
 * - Function returns `FWK_E_PARAM` for a null output pointer.
 * - Function returns `FWK_E_RANGE` for an invalid DE index.
 */
void test_telemetry_client_get_de_fch_attr_rejects_null_and_range(void)
{
    int status;
    struct mod_telemetry_de_fch_attr de_fch_attr;

    init_client_success();

    status = telemetry_client_get_de_fch_attr(0U, NULL);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);

    status = telemetry_client_get_de_fch_attr(TEST_DE_COUNT, &de_fch_attr);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

/**
 * @brief Verify line timestamp rate retrieval returns the configured value.
 */
void test_telemetry_client_get_de_line_ts_rate_success(void)
{
    int status;
    uint32_t line_ts_rate = 0U;

    init_client_success();

    status = telemetry_client_get_de_line_ts_rate(0U, &line_ts_rate);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(TEST_LINE_TS_RATE_KHZ, line_ts_rate);
}

/**
 * @brief Verify line timestamp rate retrieval validates its arguments.
 */
void test_telemetry_client_get_de_line_ts_rate_rejects_null_and_range(void)
{
    int status;
    uint32_t line_ts_rate;

    init_client_success();

    status = telemetry_client_get_de_line_ts_rate(0U, NULL);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);

    status = telemetry_client_get_de_line_ts_rate(TEST_DE_COUNT, &line_ts_rate);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

/**
 * @brief Verify indexed data retrieval processes the requested DE.
 */
void test_telemetry_client_get_data_processes_requested_de(void)
{
    int status;
    const uint32_t de_indices[] = { 0U };
    struct mod_telemetry_de_data *data_array = NULL;

    init_client_success();

    status = telemetry_client_get_data(de_indices, 1U, &data_array);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_PTR(de_data_list, data_array);
    TEST_ASSERT_EQUAL(TEST_DE0_METRIC_VALUE, data_array[0].data[0]);
    TEST_ASSERT_EQUAL(TEST_TIMESTAMP, data_array[0].timestamp);
    TEST_ASSERT_TRUE(data_array[0].data_valid);
    TEST_ASSERT_EQUAL(1U, get_source_sample_count);
}

/**
 * @brief Verify sparse requested indexes determine the returned data order.
 */
void test_telemetry_client_get_data_preserves_requested_index_order(void)
{
    int status;
    const uint32_t de_indices[] = { 1U, 0U };
    struct mod_telemetry_de_data *data_array;

    init_client_success();

    status = telemetry_client_get_data(de_indices, 2U, &data_array);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(TEST_DE1_METRIC_VALUE, data_array[0].data[0]);
    TEST_ASSERT_EQUAL(TEST_DE0_METRIC_VALUE, data_array[1].data[0]);
    TEST_ASSERT_EQUAL(2U, get_source_sample_count);
}

/**
 * @brief Verify non-contiguous DE indexes preserve the requested order.
 *
 * Expects:
 * - All three DEs are initialized and enabled successfully.
 * - DE2 is sampled before DE0 according to the requested index order.
 * - Each DE returns data from its configured source index.
 */
void test_telemetry_client_get_data_preserves_non_contiguous_index_order(void)
{
    static const struct mod_smcf_service_source_api test_multi_source_api = {
        .get_source_desc = test_get_multi_source_desc,
        .get_source_sample = test_get_multi_source_sample,
    };
    static const struct mod_telemetry_de_desc test_three_de_desc_table[] = {
        [0] = {
            .de_id = 0U,
            .de_data_size = TEST_DE_DATA_SIZE,
        },
        [1] = {
            .de_id = 1U,
            .de_data_size = TEST_DE_DATA_SIZE,
        },
        [2] = {
            .de_id = 2U,
            .de_data_size = TEST_DE_DATA_SIZE,
        },
    };
    static const struct mod_telemetry_client_de_config
        test_three_de_config_table[] = {
        [0] = {
            .plt_source_id = TEST_SOURCE_IDX,
            .name = "first_de",
            .process_metric = test_process_metric,
        },
        [1] = {
            .plt_source_id = TEST_SOURCE_IDX,
            .name = "second_de",
            .process_metric = test_process_metric,
        },
        [2] = {
            .plt_source_id = TEST_OTHER_SOURCE_IDX,
            .name = "third_de",
            .process_metric = test_process_metric,
        },
    };
    static const struct mod_telemetry_client_config test_three_de_config = {
        .source_api_id = FWK_ID_API_INIT(
            FWK_MODULE_IDX_SMCF_SERVICE, MOD_SMCF_SERVICE_API_IDX_SOURCE),
        .de_desc_table = test_three_de_desc_table,
        .de_config_table = test_three_de_config_table,
        .de_count = FWK_ARRAY_SIZE(test_three_de_config_table),
    };

    int status;
    const uint32_t de_indices[] = { 2U, 0U };
    struct mod_telemetry_de_data *data_array;

    init_client_with_config(
        &test_three_de_config,
        &test_multi_source_api,
        FWK_ARRAY_SIZE(test_three_de_config_table));

    status = telemetry_client_get_data(
        de_indices, FWK_ARRAY_SIZE(de_indices), &data_array);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(TEST_DE2_METRIC_VALUE, data_array[0].data[0]);
    TEST_ASSERT_EQUAL(TEST_DE0_METRIC_VALUE, data_array[1].data[0]);
    TEST_ASSERT_EQUAL(3U, get_source_desc_count);
    TEST_ASSERT_EQUAL(2U, get_source_sample_count);
}

/**
 * @brief Verify sparse request ordering preserves DE invalidity.
 */
void test_telemetry_client_get_data_preserves_sparse_invalidity(void)
{
    static const struct mod_smcf_service_source_api test_multi_source_api = {
        .get_source_desc = test_get_multi_source_desc,
        .get_source_sample = test_get_multi_source_sample_invalid_other,
    };
    static const struct mod_telemetry_de_desc test_three_de_desc_table[] = {
        [0] = {
            .de_id = 0U,
            .de_data_size = TEST_DE_DATA_SIZE,
        },
        [1] = {
            .de_id = 1U,
            .de_data_size = TEST_DE_DATA_SIZE,
        },
        [2] = {
            .de_id = 2U,
            .de_data_size = TEST_DE_DATA_SIZE,
        },
    };
    static const struct mod_telemetry_client_de_config
        test_three_de_config_table[] = {
        [0] = {
            .plt_source_id = TEST_SOURCE_IDX,
            .name = "first_de",
            .process_metric = test_process_metric,
        },
        [1] = {
            .plt_source_id = TEST_SOURCE_IDX,
            .name = "second_de",
            .process_metric = test_process_metric,
        },
        [2] = {
            .plt_source_id = TEST_OTHER_SOURCE_IDX,
            .name = "third_de",
            .process_metric = test_process_metric,
        },
    };
    static const struct mod_telemetry_client_config test_three_de_config = {
        .source_api_id = FWK_ID_API_INIT(
            FWK_MODULE_IDX_SMCF_SERVICE, MOD_SMCF_SERVICE_API_IDX_SOURCE),
        .de_desc_table = test_three_de_desc_table,
        .de_config_table = test_three_de_config_table,
        .de_count = FWK_ARRAY_SIZE(test_three_de_config_table),
    };

    const uint32_t de_indices[] = { 2U, 0U };
    struct mod_telemetry_de_data *data_array;
    int status;

    init_client_with_config(
        &test_three_de_config,
        &test_multi_source_api,
        FWK_ARRAY_SIZE(test_three_de_config_table));

    status = telemetry_client_get_data(
        de_indices, FWK_ARRAY_SIZE(de_indices), &data_array);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_FALSE(data_array[0].data_valid);
    TEST_ASSERT_EQUAL(0U, data_array[0].data[0]);
    TEST_ASSERT_EQUAL(0U, data_array[0].timestamp);
    TEST_ASSERT_TRUE(data_array[1].data_valid);
    TEST_ASSERT_EQUAL(TEST_DE0_METRIC_VALUE, data_array[1].data[0]);
    TEST_ASSERT_EQUAL(2U, get_source_sample_count);
}

/**
 * @brief Verify telemetry-client publishes no source activation hooks.
 */
void test_telemetry_client_has_no_enable_or_disable_hooks(void)
{
    TEST_ASSERT_NULL(telemetry_driver_api.enable_de);
    TEST_ASSERT_NULL(telemetry_driver_api.disable_de);
}

/**
 * @brief Verify data retrieval rejects a missing output data-array pointer.
 *
 * Expects:
 * - Function returns `FWK_E_PARAM`.
 */
void test_telemetry_client_get_data_rejects_null_data_array(void)
{
    int status;

    init_client_success();

    status = telemetry_client_get_data(NULL, 0U, NULL);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

/**
 * @brief Verify data retrieval propagates SMCF sample read failures.
 *
 * Expects:
 * - SMCF sample API is called for the enabled DE.
 * - Function returns the same error code as the sample API.
 */
void test_telemetry_client_get_data_propagates_source_sample_failure(void)
{
    static const struct mod_smcf_service_source_api
        test_sample_fail_source_api = {
            .get_source_desc = test_get_source_desc,
            .get_source_sample = test_get_source_sample_fail,
        };

    int status;
    struct mod_telemetry_de_data *data_array = NULL;

    init_client_success();
    telemetry_client_ctx.source_api = &test_sample_fail_source_api;

    status = get_first_de_data(&data_array, 1U);

    TEST_ASSERT_EQUAL(FWK_E_DEVICE, status);
    TEST_ASSERT_FALSE(de_data_list[0].data_valid);
    TEST_ASSERT_EQUAL(0U, de_data_list[0].data[0]);
    TEST_ASSERT_NULL(data_array);
}

/**
 * @brief Verify invalid SMCF samples do not update metric data or timestamp.
 *
 * Expects:
 * - Function returns `FWK_SUCCESS`.
 * - Metric data and timestamp remain cleared.
 */
void test_telemetry_client_get_data_skips_metric_when_sample_invalid(void)
{
    static const struct mod_smcf_service_source_api
        test_invalid_sample_source_api = {
            .get_source_desc = test_get_source_desc,
            .get_source_sample = test_get_source_sample_invalid,
        };

    int status;
    struct mod_telemetry_de_data *data_array;

    init_client_success();
    telemetry_client_ctx.source_api = &test_invalid_sample_source_api;

    status = get_first_de_data(&data_array, 1U);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(0U, data_array[0].data[0]);
    TEST_ASSERT_EQUAL(0U, data_array[0].timestamp);
    TEST_ASSERT_FALSE(data_array[0].data_valid);
    TEST_ASSERT_EQUAL(1U, get_source_sample_count);
}

/**
 * @brief Verify an invalid sample does not stop subsequent DE processing.
 */
void test_telemetry_client_get_data_processes_de_after_invalid_sample(void)
{
    static const struct mod_smcf_service_source_api test_mixed_source_api = {
        .get_source_desc = test_get_source_desc,
        .get_source_sample = test_get_source_sample_first_invalid,
    };
    const uint32_t de_indices[] = { 0U, 1U };
    struct mod_telemetry_de_data *data_array;
    int status;

    init_client_success();
    telemetry_client_ctx.source_api = &test_mixed_source_api;

    status = telemetry_client_get_data(
        de_indices, FWK_ARRAY_SIZE(de_indices), &data_array);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_FALSE(data_array[0].data_valid);
    TEST_ASSERT_TRUE(data_array[1].data_valid);
    TEST_ASSERT_EQUAL(TEST_DE1_METRIC_VALUE, data_array[1].data[0]);
    TEST_ASSERT_EQUAL(2U, get_source_sample_count);
}

/**
 * @brief Verify all DEs backed by an invalid source remain unavailable.
 */
void test_telemetry_client_get_data_invalidates_shared_source_des(void)
{
    static const struct mod_smcf_service_source_api
        test_invalid_sample_source_api = {
            .get_source_desc = test_get_source_desc,
            .get_source_sample = test_get_source_sample_invalid,
        };
    const uint32_t de_indices[] = { 0U, 1U };
    struct mod_telemetry_de_data *data_array;
    int status;

    init_client_success();
    telemetry_client_ctx.source_api = &test_invalid_sample_source_api;

    status = telemetry_client_get_data(
        de_indices, FWK_ARRAY_SIZE(de_indices), &data_array);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_FALSE(data_array[0].data_valid);
    TEST_ASSERT_FALSE(data_array[1].data_valid);
    TEST_ASSERT_EQUAL(2U, get_source_sample_count);
}

/**
 * @brief Verify a DE recovers when its next source sample is valid.
 */
void test_telemetry_client_get_data_recovers_after_invalid_sample(void)
{
    static const struct mod_smcf_service_source_api
        test_invalid_sample_source_api = {
            .get_source_desc = test_get_source_desc,
            .get_source_sample = test_get_source_sample_invalid,
        };
    struct mod_telemetry_de_data *data_array;
    int status;

    init_client_success();
    telemetry_client_ctx.source_api = &test_invalid_sample_source_api;

    status = get_first_de_data(&data_array, 1U);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_FALSE(data_array[0].data_valid);

    telemetry_client_ctx.source_api = &test_source_api;
    status = get_first_de_data(&data_array, 1U);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_TRUE(data_array[0].data_valid);
    TEST_ASSERT_EQUAL(TEST_DE0_METRIC_VALUE, data_array[0].data[0]);
}

/**
 * @brief Verify valid samples without timestamp support keep timestamp cleared.
 *
 * Expects:
 * - Metric data is updated from the valid sample.
 * - Telemetry timestamp remains zero because timestamp is not enabled.
 */
void test_telemetry_client_get_data_keeps_timestamp_zero_when_disabled(void)
{
    static const struct mod_smcf_service_source_api
        test_no_timestamp_source_api = {
            .get_source_desc = test_get_source_desc,
            .get_source_sample = test_get_source_sample_no_timestamp,
        };
    int status;
    struct mod_telemetry_de_data *data_array;

    init_client_success();
    telemetry_client_ctx.source_api = &test_no_timestamp_source_api;

    status = get_first_de_data(&data_array, 1U);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(TEST_DE0_METRIC_VALUE, data_array[0].data[0]);
    TEST_ASSERT_EQUAL(0U, data_array[0].timestamp);
    TEST_ASSERT_TRUE(data_array[0].data_valid);
    TEST_ASSERT_EQUAL(1U, get_source_sample_count);
}

/**
 * @brief Verify a metric failure does not stop subsequent DE processing.
 *
 * Expects:
 * - The failed DE remains invalid.
 * - The following DE is processed successfully.
 */
void test_telemetry_client_get_data_contains_metric_failure(void)
{
    static const struct mod_telemetry_client_de_config
        test_metric_fail_de_config_table[TEST_DE_COUNT] = {
        [0] = {
            .plt_source_id = TEST_SOURCE_IDX,
            .name = "first_de",
            .process_metric = test_process_metric_fail,
        },
        [1] = {
            .plt_source_id = TEST_SOURCE_IDX,
            .name = "second_de",
            .process_metric = test_process_metric,
        },
    };
    static const struct mod_telemetry_client_config test_config_metric_fail = {
        .source_api_id = FWK_ID_API_INIT(
            FWK_MODULE_IDX_SMCF_SERVICE, MOD_SMCF_SERVICE_API_IDX_SOURCE),
        .de_desc_table = test_de_desc_table,
        .de_config_table = test_metric_fail_de_config_table,
        .de_count = TEST_DE_COUNT,
    };

    int status;
    const uint32_t de_indices[] = { 0U, 1U };
    struct mod_telemetry_de_data *data_array;

    status = telemetry_client_init(
        fwk_module_id_telemetry_client, 0U, &test_config_metric_fail);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    telemetry_client_ctx.source_api = &test_source_api;
    expect_mock_calloc_for_de_tables(TEST_DE_COUNT);

    status = init_de_tables();
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = telemetry_client_get_data(
        de_indices, FWK_ARRAY_SIZE(de_indices), &data_array);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_FALSE(data_array[0].data_valid);
    TEST_ASSERT_TRUE(data_array[1].data_valid);
    TEST_ASSERT_EQUAL(TEST_DE1_METRIC_VALUE, data_array[1].data[0]);
    TEST_ASSERT_EQUAL(2U, get_source_sample_count);
}

/**
 * @brief Verify the SI0 sensor max metric uses the largest sampled value.
 *
 * Expects:
 * - Function returns `FWK_SUCCESS`.
 * - Output metric is the maximum value from the 12-word payload.
 */
void test_telemetry_client_sensor_max_value_success(void)
{
    int status;
    struct mod_smcf_service_source_sample sample;
    struct mod_telemetry_de_data de_data;

    get_data_payload[0] = 7U;
    get_data_payload[1] = 10U;
    get_data_payload[2] = 3U;
    get_data_payload[3] = 85U;
    get_data_payload[4] = 11U;
    get_data_payload[5] = 12U;
    get_data_payload[6] = 13U;
    get_data_payload[7] = 14U;
    get_data_payload[8] = 15U;
    get_data_payload[9] = 16U;
    get_data_payload[10] = 17U;
    get_data_payload[11] = 18U;
    init_product_metric_sample(&sample, &de_data);

    status = telemetry_client_metrics_sensor_max_value(&sample, &de_data);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(85U, de_data.data[0]);
}

/**
 * @brief Verify the SI0 sensor average metric averages sampled values.
 *
 * Expects:
 * - Function returns `FWK_SUCCESS`.
 * - Output metric is the integer average from the 12-word payload.
 */
void test_telemetry_client_sensor_average_value_success(void)
{
    int status;
    uint32_t idx;
    struct mod_smcf_service_source_sample sample;
    struct mod_telemetry_de_data de_data;

    for (idx = 0; idx < TEST_PRODUCT_SAMPLE_COUNT; idx++) {
        get_data_payload[idx] = idx + 1U;
    }
    init_product_metric_sample(&sample, &de_data);

    status = telemetry_client_metrics_sensor_average_value(&sample, &de_data);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(6U, de_data.data[0]);
}

/**
 * @brief Verify SI0 sensor metric callbacks reject null arguments.
 *
 * Expects:
 * - Max metric returns `FWK_E_PARAM` when required arguments are null.
 * - Average metric returns `FWK_E_PARAM` when required arguments are null.
 */
void test_telemetry_client_sensor_metrics_reject_null_arguments(void)
{
    int status;
    struct mod_smcf_service_source_sample sample;
    struct mod_telemetry_de_data de_data;

    init_product_metric_sample(&sample, &de_data);

    status = telemetry_client_metrics_sensor_max_value(NULL, &de_data);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);

    sample.payload = NULL;
    status = telemetry_client_metrics_sensor_max_value(&sample, &de_data);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);

    init_product_metric_sample(&sample, &de_data);
    status = telemetry_client_metrics_sensor_max_value(&sample, NULL);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);

    de_data.data = NULL;
    status = telemetry_client_metrics_sensor_max_value(&sample, &de_data);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);

    init_product_metric_sample(&sample, &de_data);

    status = telemetry_client_metrics_sensor_average_value(NULL, &de_data);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);

    sample.payload = NULL;
    status = telemetry_client_metrics_sensor_average_value(&sample, &de_data);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);

    init_product_metric_sample(&sample, &de_data);
    status = telemetry_client_metrics_sensor_average_value(&sample, NULL);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);

    de_data.data = NULL;
    status = telemetry_client_metrics_sensor_average_value(&sample, &de_data);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

/**
 * @brief Verify SI0 sensor metric callbacks reject undersized buffers.
 *
 * Expects:
 * - Max metric returns `FWK_E_SIZE` for a short payload.
 * - Average metric returns `FWK_E_SIZE` for a short payload.
 * - Max metric returns `FWK_E_SIZE` for a zero-sized output buffer.
 * - Average metric returns `FWK_E_SIZE` for a zero-sized output buffer.
 */
void test_telemetry_client_sensor_metrics_reject_undersized_buffers(void)
{
    int status;
    struct mod_smcf_service_source_sample sample;
    struct mod_telemetry_de_data de_data;

    init_product_metric_sample(&sample, &de_data);
    sample.payload_size_bytes = sizeof(get_data_payload[0]) - 1U;

    status = telemetry_client_metrics_sensor_max_value(&sample, &de_data);
    TEST_ASSERT_EQUAL(FWK_E_SIZE, status);

    init_product_metric_sample(&sample, &de_data);
    sample.payload_size_bytes = sizeof(get_data_payload[0]) - 1U;

    status = telemetry_client_metrics_sensor_average_value(&sample, &de_data);
    TEST_ASSERT_EQUAL(FWK_E_SIZE, status);

    init_product_metric_sample(&sample, &de_data);
    de_data.data_qword_count = 0U;

    status = telemetry_client_metrics_sensor_max_value(&sample, &de_data);
    TEST_ASSERT_EQUAL(FWK_E_SIZE, status);

    init_product_metric_sample(&sample, &de_data);
    de_data.data_qword_count = 0U;

    status = telemetry_client_metrics_sensor_average_value(&sample, &de_data);
    TEST_ASSERT_EQUAL(FWK_E_SIZE, status);
}

/**
 * @brief Verify data retrieval validates its requested index array.
 *
 * Expects:
 * - Requests larger than the source DE count are rejected.
 * - A missing non-empty index array is rejected.
 * - An out-of-range source-local index is rejected.
 */
void test_telemetry_client_get_data_validates_requested_indices(void)
{
    int status;
    const uint32_t invalid_de_index[] = { TEST_DE_COUNT };
    struct mod_telemetry_de_data *data_array;

    init_client_success();

    status = get_first_de_data(&data_array, TEST_DE_COUNT + 1U);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);

    status = telemetry_client_get_data(NULL, 1U, &data_array);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);

    status = telemetry_client_get_data(invalid_de_index, 1U, &data_array);

    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

/**
 * @brief Verify DE table initialization propagates source-desc failure.
 *
 * Expects:
 * - Function returns the source-desc error code.
 * - Runtime DE table initialization is not marked complete.
 */
void test_telemetry_client_get_de_list_fails_on_source_desc_failure(void)
{
    static const struct mod_smcf_service_source_api test_failing_source_api = {
        .get_source_desc = test_get_source_desc_fail,
        .get_source_sample = test_get_source_sample,
    };

    int status;

    status =
        telemetry_client_init(fwk_module_id_telemetry_client, 0U, &test_config);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    telemetry_client_ctx.source_api = &test_failing_source_api;
    expect_mock_calloc_for_de_tables(0U);

    status = init_de_tables();

    TEST_ASSERT_EQUAL(FWK_E_DATA, status);
    TEST_ASSERT_FALSE(telemetry_client_ctx.initialized);
    TEST_ASSERT_EQUAL(TEST_DE_COUNT, telemetry_client_ctx.de_count);
}

/**
 * @brief Verify telemetry can bind to the telemetry driver API.
 *
 * Expects:
 * - Function returns `FWK_SUCCESS`.
 * - Output API pointer is set to the telemetry driver API.
 */
void test_telemetry_client_process_bind_request_returns_driver_api(void)
{
    int status;
    const void *api = NULL;

    fwk_id_get_module_idx_ExpectAndReturn(
        fwk_module_id_telemetry, FWK_MODULE_IDX_TELEMETRY);
    fwk_id_get_api_idx_ExpectAndReturn(
        FWK_ID_API(
            FWK_MODULE_IDX_TELEMETRY_CLIENT,
            MOD_TELEMETRY_API_IDX_DRIVER_SUPPORT),
        MOD_TELEMETRY_API_IDX_DRIVER_SUPPORT);

    status = telemetry_client_process_bind_request(
        fwk_module_id_telemetry,
        fwk_module_id_telemetry_client,
        FWK_ID_API(
            FWK_MODULE_IDX_TELEMETRY_CLIENT,
            MOD_TELEMETRY_API_IDX_DRIVER_SUPPORT),
        &api);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_PTR(&telemetry_driver_api, api);
}

/**
 * @brief Verify API bind requests from non-telemetry modules are rejected.
 *
 * Expects:
 * - Function returns `FWK_E_ACCESS`.
 * - Output API pointer remains unset.
 */
void test_telemetry_client_process_bind_request_rejects_unknown_requester(void)
{
    int status;
    const void *api = NULL;

    fwk_id_get_module_idx_ExpectAndReturn(
        fwk_module_id_telemetry_client, FWK_MODULE_IDX_TELEMETRY_CLIENT);

    status = telemetry_client_process_bind_request(
        fwk_module_id_telemetry_client,
        fwk_module_id_telemetry_client,
        FWK_ID_API(
            FWK_MODULE_IDX_TELEMETRY_CLIENT,
            MOD_TELEMETRY_API_IDX_DRIVER_SUPPORT),
        &api);

    TEST_ASSERT_EQUAL(FWK_E_ACCESS, status);
    TEST_ASSERT_NULL(api);
}

/**
 * @brief Verify API bind request rejects a missing output API pointer.
 *
 * Expects:
 * - Function returns `FWK_E_PARAM`.
 */
void test_telemetry_client_process_bind_request_rejects_null_api(void)
{
    int status;

    fwk_id_get_module_idx_ExpectAndReturn(
        fwk_module_id_telemetry, FWK_MODULE_IDX_TELEMETRY);

    status = telemetry_client_process_bind_request(
        fwk_module_id_telemetry,
        fwk_module_id_telemetry_client,
        FWK_ID_API(
            FWK_MODULE_IDX_TELEMETRY_CLIENT,
            MOD_TELEMETRY_API_IDX_DRIVER_SUPPORT),
        NULL);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

/**
 * @brief Verify API bind request rejects unsupported API IDs.
 *
 * Expects:
 * - Function returns `FWK_E_PARAM`.
 * - Output API pointer remains unset.
 */
void test_telemetry_client_process_bind_request_rejects_unknown_api(void)
{
    int status;
    const void *api = NULL;

    fwk_id_get_module_idx_ExpectAndReturn(
        fwk_module_id_telemetry, FWK_MODULE_IDX_TELEMETRY);
    fwk_id_get_api_idx_ExpectAndReturn(
        FWK_ID_API(
            FWK_MODULE_IDX_TELEMETRY_CLIENT, MOD_TELEMETRY_API_IDX_COUNT),
        MOD_TELEMETRY_API_IDX_COUNT);

    status = telemetry_client_process_bind_request(
        fwk_module_id_telemetry,
        fwk_module_id_telemetry_client,
        FWK_ID_API(
            FWK_MODULE_IDX_TELEMETRY_CLIENT, MOD_TELEMETRY_API_IDX_COUNT),
        &api);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_NULL(api);
}

int mod_telemetry_client_test_main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_telemetry_client_init_rejects_elements);
    RUN_TEST(test_telemetry_client_init_success);
    RUN_TEST(test_telemetry_client_init_rejects_null_config);
    RUN_TEST(test_telemetry_client_bind_element_round0_success);
    RUN_TEST(test_telemetry_client_bind_round0_success);
    RUN_TEST(test_telemetry_client_bind_round0_no_source_api_success);
    RUN_TEST(test_telemetry_client_bind_round0_fail_source_api_bind);
    RUN_TEST(test_telemetry_client_bind_round1_success);
    RUN_TEST(test_telemetry_client_get_de_list_initializes_tables);
    RUN_TEST(test_telemetry_client_get_de_list_rejects_null_arguments);
    RUN_TEST(test_telemetry_client_get_de_list_fails_without_source_api);
    RUN_TEST(test_telemetry_client_get_de_list_accepts_zero_des);
    RUN_TEST(test_telemetry_client_get_de_list_rejects_missing_de_desc_table);
    RUN_TEST(test_telemetry_client_get_de_list_rejects_missing_de_config_table);
    RUN_TEST(test_telemetry_client_get_de_list_rejects_missing_de_name);
    RUN_TEST(test_telemetry_client_get_de_list_rejects_missing_metric_callback);
    RUN_TEST(test_telemetry_client_get_de_list_rejects_zero_de_data_size);
    RUN_TEST(test_telemetry_client_get_de_list_rejects_zero_source_payload);
    RUN_TEST(test_telemetry_client_get_de_list_fails_on_table_allocation);
    RUN_TEST(test_telemetry_client_get_de_list_fails_on_raw_buffer_allocation);
    RUN_TEST(test_telemetry_client_get_de_list_fails_on_de_data_allocation);
    RUN_TEST(test_telemetry_client_get_de_name_truncates_to_buffer_size);
    RUN_TEST(test_telemetry_client_get_de_name_rejects_invalid_arguments);
    RUN_TEST(test_telemetry_client_get_de_fch_attr_success);
    RUN_TEST(test_telemetry_client_get_de_fch_attr_rejects_null_and_range);
    RUN_TEST(test_telemetry_client_get_de_line_ts_rate_success);
    RUN_TEST(test_telemetry_client_get_de_line_ts_rate_rejects_null_and_range);
    RUN_TEST(test_telemetry_client_get_data_processes_requested_de);
    RUN_TEST(test_telemetry_client_get_data_preserves_requested_index_order);
    RUN_TEST(
        test_telemetry_client_get_data_preserves_non_contiguous_index_order);
    RUN_TEST(test_telemetry_client_get_data_preserves_sparse_invalidity);
    RUN_TEST(test_telemetry_client_has_no_enable_or_disable_hooks);
    RUN_TEST(test_telemetry_client_get_data_rejects_null_data_array);
    RUN_TEST(test_telemetry_client_get_data_propagates_source_sample_failure);
    RUN_TEST(test_telemetry_client_get_data_skips_metric_when_sample_invalid);
    RUN_TEST(test_telemetry_client_get_data_processes_de_after_invalid_sample);
    RUN_TEST(test_telemetry_client_get_data_invalidates_shared_source_des);
    RUN_TEST(test_telemetry_client_get_data_recovers_after_invalid_sample);
    RUN_TEST(test_telemetry_client_get_data_keeps_timestamp_zero_when_disabled);
    RUN_TEST(test_telemetry_client_get_data_contains_metric_failure);
    RUN_TEST(test_telemetry_client_sensor_max_value_success);
    RUN_TEST(test_telemetry_client_sensor_average_value_success);
    RUN_TEST(test_telemetry_client_sensor_metrics_reject_null_arguments);
    RUN_TEST(test_telemetry_client_sensor_metrics_reject_undersized_buffers);
    RUN_TEST(test_telemetry_client_get_data_validates_requested_indices);
    RUN_TEST(test_telemetry_client_get_de_list_fails_on_source_desc_failure);
    RUN_TEST(test_telemetry_client_process_bind_request_returns_driver_api);
    RUN_TEST(
        test_telemetry_client_process_bind_request_rejects_unknown_requester);
    RUN_TEST(test_telemetry_client_process_bind_request_rejects_null_api);
    RUN_TEST(test_telemetry_client_process_bind_request_rejects_unknown_api);

    return UNITY_END();
}

#if !defined(TEST_ON_TARGET)
int main(void)
{
    return mod_telemetry_client_test_main();
}
#endif
