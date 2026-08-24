/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "scp_unity.h"
#include "unity.h"

#include <Mockfwk_mm.h>
#include <Mockfwk_module.h>
#include <internal/Mockfwk_core_internal.h>

#include <fwk_id.h>
#include <fwk_macros.h>
#include <fwk_status.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include UNIT_TEST_SRC

#define TEST_MODULE_IDX       0U
#define TEST_OTHER_MODULE_IDX 1U

enum test_domain_idx {
    TEST_DOMAIN_CLUSTER0,
    TEST_DOMAIN_CLUSTER1,
    TEST_DOMAIN_ROOT,
    TEST_DOMAIN_COUNT,
};

enum test_capability {
    TEST_CAPABILITY_LATENCY = 0x00010001,
    TEST_CAPABILITY_BANDWIDTH = 0x00020001,
};

static struct qos_domain_ctx test_domain_ctx_table[TEST_DOMAIN_COUNT];
static struct fwk_event test_queued_event;
static int test_put_event_status;
static unsigned int test_put_event_count;

static const struct mod_qos_domain_capability test_capabilities[] = {
    {
        .capability = TEST_CAPABILITY_LATENCY,
        .qos_attribute_1 = 10,
        .qos_attribute_1_min = 0,
        .qos_attribute_1_max = 10,
        .name = "LATENCY",
    },
    {
        .capability = TEST_CAPABILITY_BANDWIDTH,
        .qos_attribute_1 = 100,
        .qos_attribute_1_min = 20,
        .qos_attribute_1_max = 100,
        .name = "BANDWIDTH",
    },
};

static const uint32_t test_cluster0_defaults[] = {
    1,
    20,
};

static const uint32_t test_cluster1_defaults[] = {
    2,
    30,
};

static const struct mod_qos_domain_element_config test_domain_configs[] = {
    [TEST_DOMAIN_CLUSTER0] = {
        .parent_idx = TEST_DOMAIN_ROOT,
        .attributes = {
            .async_qos_config_support = false,
            .qos_only = false,
        },
        .qos_capabilities = test_capabilities,
        .qos_capability_count = FWK_ARRAY_SIZE(test_capabilities),
        .qos_default_values = test_cluster0_defaults,
    },
    [TEST_DOMAIN_CLUSTER1] = {
        .parent_idx = TEST_DOMAIN_ROOT,
        .attributes = {
            .async_qos_config_support = true,
            .qos_only = false,
            .guaranteed_perf_level = 200U,
        },
        .qos_capabilities = test_capabilities,
        .qos_capability_count = FWK_ARRAY_SIZE(test_capabilities),
        .qos_default_values = test_cluster1_defaults,
    },
    [TEST_DOMAIN_ROOT] = {
        .parent_idx = UINT32_MAX,
        .attributes = {
            .async_qos_config_support = false,
            .qos_only = true,
        },
        .qos_capabilities = NULL,
        .qos_capability_count = 0,
        .qos_default_values = NULL,
    },
};

static const struct mod_qos_domain_element_config test_async_cluster0_config = {
    .parent_idx = TEST_DOMAIN_ROOT,
    .attributes = {
        .async_qos_config_support = true,
        .qos_only = false,
    },
    .qos_capabilities = test_capabilities,
    .qos_capability_count = FWK_ARRAY_SIZE(test_capabilities),
    .qos_default_values = test_cluster0_defaults,
};

static const struct mod_qos_domain_capability test_priority_capabilities[] = {
    {
        .capability = QOS_RELATIVE_PRIORITY_TYPE | QOS_PRIORITY_BOOST,
        .qos_attribute_1_min = 0,
        .qos_attribute_1_max = 3,
        .name = "BOOST",
    },
    {
        .capability = QOS_RELATIVE_PRIORITY_TYPE | QOS_PRIORITY_THROTTLE,
        .qos_attribute_1_min = 0,
        .qos_attribute_1_max = 3,
        .name = "THROTTLE",
    },
    {
        .capability = QOS_EDP_TYPE | UINT32_C(0x1),
        .qos_attribute_1_min = 0,
        .qos_attribute_1_max = 255,
        .name = "EDP",
    },
};

static const uint32_t test_requester_priorities[] = { 0, 0, 0 };
static const uint32_t test_victim_priorities[] = { 2, 2, 5 };

static const struct mod_qos_domain_element_config test_priority_configs[] = {
    [TEST_DOMAIN_CLUSTER0] = {
        .parent_idx = TEST_DOMAIN_ROOT,
        .qos_capabilities = test_priority_capabilities,
        .qos_capability_count = FWK_ARRAY_SIZE(test_priority_capabilities),
        .qos_default_values = test_requester_priorities,
    },
    [TEST_DOMAIN_CLUSTER1] = {
        .parent_idx = TEST_DOMAIN_ROOT,
        .qos_capabilities = test_priority_capabilities,
        .qos_capability_count = FWK_ARRAY_SIZE(test_priority_capabilities),
        .qos_default_values = test_victim_priorities,
    },
    [TEST_DOMAIN_ROOT] = {
        .parent_idx = UINT32_MAX,
        .power_budget_reduction = 20,
    },
};

static fwk_id_t test_module_id(void)
{
    fwk_id_t id = FWK_ID_MODULE_INIT(TEST_MODULE_IDX);

    return id;
}

static fwk_id_t test_domain_id(unsigned int domain_idx)
{
    fwk_id_t id = FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, domain_idx);

    return id;
}

static void prepare_module_context(
    size_t domain_count,
    unsigned int agent_count)
{
    qos_domain_ctx.domain_ctx_table = test_domain_ctx_table;
    qos_domain_ctx.domain_count = domain_count;
    qos_domain_ctx.agent_count = agent_count;
}

static void initialize_test_domains(unsigned int agent_count)
{
    unsigned int domain_idx;
    int status;

    prepare_module_context(TEST_DOMAIN_COUNT, agent_count);

    for (domain_idx = 0; domain_idx < TEST_DOMAIN_COUNT; domain_idx++) {
        status = qos_domain_element_init(
            test_domain_id(domain_idx),
            domain_idx,
            &test_domain_configs[domain_idx]);

        TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    }
}

static void initialize_and_bind_test_domains(unsigned int agent_count)
{
    int status;

    initialize_test_domains(agent_count);

    status = qos_domain_bind(test_module_id(), 0);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

static void initialize_priority_domains(void)
{
    unsigned int domain_idx;
    int status;

    prepare_module_context(TEST_DOMAIN_COUNT, 1);
    for (domain_idx = 0U; domain_idx < TEST_DOMAIN_COUNT; domain_idx++) {
        status = qos_domain_element_init(
            test_domain_id(domain_idx),
            0U,
            &test_priority_configs[domain_idx]);
        TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    }

    status = qos_domain_bind(test_module_id(), 0U);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

void setUp(void)
{
    memset(&qos_domain_ctx, 0, sizeof(qos_domain_ctx));
    pending_config = (struct qos_domain_pending_config){ 0 };
    memset(test_domain_ctx_table, 0, sizeof(test_domain_ctx_table));
    test_queued_event = (struct fwk_event){ 0 };
    test_put_event_status = FWK_SUCCESS;
    test_put_event_count = 0U;
}

void tearDown(void)
{
}

void test_qos_domain_decode_config_flags(void)
{
    static const struct {
        uint32_t flags;
        enum mod_qos_domain_config_operation operation;
    } test_cases[] = {
        { 0U, MOD_QOS_DOMAIN_CONFIG_SET },
        { SCMI_PERF_QOS_CONFIG_DOMAIN_RESET_FLAG,
          MOD_QOS_DOMAIN_CONFIG_RESET_DOMAIN },
        { SCMI_PERF_QOS_CONFIG_SIBLING_RESET_FLAG,
          MOD_QOS_DOMAIN_CONFIG_RESET_SIBLING },
        { SCMI_PERF_QOS_CONFIG_PLATFORM_RESET_FLAG,
          MOD_QOS_DOMAIN_CONFIG_RESET_PLATFORM },
        { SCMI_PERF_QOS_CONFIG_RESET_FLAGS,
          MOD_QOS_DOMAIN_CONFIG_RESET_PLATFORM },
    };
    enum mod_qos_domain_config_operation operation;
    size_t idx;
    int status;

    for (idx = 0; idx < FWK_ARRAY_SIZE(test_cases); idx++) {
        status =
            qos_domain_decode_config_flags(test_cases[idx].flags, &operation);
        TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
        TEST_ASSERT_EQUAL(test_cases[idx].operation, operation);
    }

    status = qos_domain_decode_config_flags(
        SCMI_PERF_QOS_CONFIG_ASYNC_FLAG |
            SCMI_PERF_QOS_CONFIG_IGNORE_DELAYED_RESP_FLAG,
        &operation);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(MOD_QOS_DOMAIN_CONFIG_SET, operation);
}

void test_qos_domain_decode_config_flags_invalid(void)
{
    enum mod_qos_domain_config_operation operation;

    TEST_ASSERT_EQUAL(
        FWK_E_RANGE,
        qos_domain_decode_config_flags(UINT32_C(0x20), &operation));
    TEST_ASSERT_EQUAL(FWK_E_PARAM, qos_domain_decode_config_flags(0U, NULL));
}

void test_qos_domain_set_config_operations(void)
{
    fwk_id_t domain_id = test_domain_id(TEST_DOMAIN_CLUSTER0);
    uint32_t value;

    initialize_and_bind_test_domains(1U);

    TEST_ASSERT_EQUAL(
        FWK_E_RANGE,
        qos_domain_set_config(
            domain_id, 0U, TEST_CAPABILITY_LATENCY, 5U, UINT32_C(0x20), NULL));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            domain_id, 0U, TEST_CAPABILITY_LATENCY, 5U, 0U, NULL));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(domain_id, 0U, TEST_CAPABILITY_LATENCY, &value));
    TEST_ASSERT_EQUAL_UINT32(5U, value);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            domain_id,
            0U,
            TEST_CAPABILITY_LATENCY,
            0U,
            SCMI_PERF_QOS_CONFIG_DOMAIN_RESET_FLAG,
            NULL));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(domain_id, 0U, TEST_CAPABILITY_LATENCY, &value));
    TEST_ASSERT_EQUAL_UINT32(test_cluster0_defaults[0], value);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            domain_id,
            0U,
            TEST_CAPABILITY_LATENCY,
            0U,
            SCMI_PERF_QOS_CONFIG_SIBLING_RESET_FLAG,
            NULL));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            FWK_ID_NONE,
            0U,
            TEST_CAPABILITY_LATENCY,
            0U,
            SCMI_PERF_QOS_CONFIG_PLATFORM_RESET_FLAG,
            NULL));
}

static int test_put_event_callback(struct fwk_event *event, int num_calls)
{
    (void)num_calls;

    test_queued_event = *event;
    test_put_event_count++;

    return test_put_event_status;
}

void test_qos_domain_async_config_is_validated_only(void)
{
    const fwk_id_t domain_id = test_domain_id(TEST_DOMAIN_CLUSTER1);
    const struct fwk_event request_event = {
        .id = FWK_ID_EVENT_INIT(TEST_OTHER_MODULE_IDX, 0U),
        .target_id = FWK_ID_MODULE_INIT(TEST_OTHER_MODULE_IDX),
        .params = { 1U, 2U, 3U },
    };
    uint32_t value;

    initialize_and_bind_test_domains(1U);
    __fwk_put_event_Stub(test_put_event_callback);

    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        qos_domain_set_config(
            domain_id,
            0U,
            TEST_CAPABILITY_LATENCY,
            5U,
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG,
            NULL));
    TEST_ASSERT_FALSE(pending_config.active);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            domain_id,
            0U,
            TEST_CAPABILITY_LATENCY,
            11U,
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG,
            &request_event));
    TEST_ASSERT_TRUE(pending_config.active);
    TEST_ASSERT_EQUAL_UINT32(1U, test_put_event_count);
    TEST_ASSERT_EQUAL_UINT32(
        request_event.id.value, test_queued_event.id.value);
    TEST_ASSERT_EQUAL_UINT32(
        request_event.target_id.value, test_queued_event.target_id.value);
    TEST_ASSERT_EQUAL_MEMORY(
        request_event.params,
        test_queued_event.params,
        sizeof(request_event.params));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(domain_id, 0U, TEST_CAPABILITY_LATENCY, &value));
    TEST_ASSERT_EQUAL_UINT32(test_cluster1_defaults[0], value);

    TEST_ASSERT_EQUAL(
        FWK_E_RANGE,
        qos_domain_set_config(
            domain_id,
            0U,
            TEST_CAPABILITY_LATENCY,
            UINT32_MAX,
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG,
            &request_event));
    TEST_ASSERT_EQUAL_UINT32(1U, test_put_event_count);
    TEST_ASSERT_TRUE(pending_config.active);
}

void test_qos_domain_async_config_queue_failure(void)
{
    const fwk_id_t domain_id = test_domain_id(TEST_DOMAIN_CLUSTER1);
    const struct fwk_event request_event = {
        .id = FWK_ID_EVENT_INIT(TEST_OTHER_MODULE_IDX, 0U),
        .target_id = FWK_ID_MODULE_INIT(TEST_OTHER_MODULE_IDX),
    };
    uint32_t value;

    initialize_and_bind_test_domains(1U);
    test_put_event_status = FWK_E_NOMEM;
    __fwk_put_event_Stub(test_put_event_callback);

    TEST_ASSERT_EQUAL(
        FWK_E_NOMEM,
        qos_domain_set_config(
            domain_id,
            0U,
            TEST_CAPABILITY_LATENCY,
            5U,
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG,
            &request_event));
    TEST_ASSERT_FALSE(pending_config.active);
    TEST_ASSERT_EQUAL_UINT32(1U, test_put_event_count);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(domain_id, 0U, TEST_CAPABILITY_LATENCY, &value));
    TEST_ASSERT_EQUAL_UINT32(test_cluster1_defaults[0], value);
}

void test_qos_domain_async_config_unsupported(void)
{
    const uint32_t flags[] = {
        SCMI_PERF_QOS_CONFIG_ASYNC_FLAG,
        SCMI_PERF_QOS_CONFIG_ASYNC_FLAG |
            SCMI_PERF_QOS_CONFIG_DOMAIN_RESET_FLAG,
        SCMI_PERF_QOS_CONFIG_ASYNC_FLAG |
            SCMI_PERF_QOS_CONFIG_SIBLING_RESET_FLAG,
    };
    const struct fwk_event request_event = {
        .id = FWK_ID_EVENT_INIT(TEST_OTHER_MODULE_IDX, 0U),
        .target_id = FWK_ID_MODULE_INIT(TEST_OTHER_MODULE_IDX),
    };
    size_t i;

    initialize_and_bind_test_domains(1U);

    for (i = 0U; i < FWK_ARRAY_SIZE(flags); i++) {
        TEST_ASSERT_EQUAL(
            FWK_E_STATE,
            qos_domain_set_config(
                test_domain_id(TEST_DOMAIN_CLUSTER0),
                0U,
                TEST_CAPABILITY_LATENCY,
                5U,
                flags[i],
                &request_event));
        TEST_ASSERT_FALSE(pending_config.active);
    }
}

void test_qos_domain_platform_reset_async_requires_all_targets(void)
{
    const fwk_id_t domain_id = test_domain_id(TEST_DOMAIN_CLUSTER1);
    const struct fwk_event request_event = {
        .id = FWK_ID_EVENT_INIT(TEST_OTHER_MODULE_IDX, 0U),
        .target_id = FWK_ID_MODULE_INIT(TEST_OTHER_MODULE_IDX),
    };
    uint32_t value;

    initialize_and_bind_test_domains(1U);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            domain_id, 0U, TEST_CAPABILITY_LATENCY, 5U, 0U, NULL));

    TEST_ASSERT_EQUAL(
        FWK_E_STATE,
        qos_domain_set_config(
            FWK_ID_NONE,
            0U,
            TEST_CAPABILITY_LATENCY,
            0U,
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG |
                SCMI_PERF_QOS_CONFIG_PLATFORM_RESET_FLAG,
            &request_event));
    TEST_ASSERT_EQUAL_UINT32(0U, test_put_event_count);
    TEST_ASSERT_FALSE(pending_config.active);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(domain_id, 0U, TEST_CAPABILITY_LATENCY, &value));
    TEST_ASSERT_EQUAL_UINT32(5U, value);

    pending_config.active = true;
    TEST_ASSERT_EQUAL(
        FWK_E_STATE,
        qos_domain_set_config(
            FWK_ID_NONE,
            0U,
            TEST_CAPABILITY_LATENCY,
            0U,
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG |
                SCMI_PERF_QOS_CONFIG_PLATFORM_RESET_FLAG,
            &request_event));
    TEST_ASSERT_TRUE(pending_config.active);
    TEST_ASSERT_EQUAL_UINT32(0U, test_put_event_count);
    pending_config.active = false;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            FWK_ID_NONE,
            0U,
            TEST_CAPABILITY_LATENCY,
            0U,
            SCMI_PERF_QOS_CONFIG_PLATFORM_RESET_FLAG,
            NULL));
}

void test_qos_domain_platform_reset_async_all_targets(void)
{
    const struct fwk_event request_event = {
        .id = FWK_ID_EVENT_INIT(TEST_OTHER_MODULE_IDX, 0U),
        .target_id = FWK_ID_MODULE_INIT(TEST_OTHER_MODULE_IDX),
    };
    struct mod_qos_domain_config_result result;
    uint32_t value;

    initialize_and_bind_test_domains(1U);
    test_domain_ctx_table[TEST_DOMAIN_CLUSTER0].domain_config =
        &test_async_cluster0_config;
    __fwk_put_event_Stub(test_put_event_callback);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0U,
            TEST_CAPABILITY_LATENCY,
            5U,
            0U,
            NULL));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            test_domain_id(TEST_DOMAIN_CLUSTER1),
            0U,
            TEST_CAPABILITY_LATENCY,
            6U,
            0U,
            NULL));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            FWK_ID_NONE,
            0U,
            TEST_CAPABILITY_LATENCY,
            0U,
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG |
                SCMI_PERF_QOS_CONFIG_PLATFORM_RESET_FLAG,
            &request_event));
    TEST_ASSERT_TRUE(pending_config.active);
    TEST_ASSERT_TRUE(
        fwk_id_is_type(pending_config.domain_id, FWK_ID_TYPE_NONE));
    TEST_ASSERT_EQUAL(
        MOD_QOS_DOMAIN_CONFIG_RESET_PLATFORM, pending_config.operation);
    TEST_ASSERT_EQUAL_UINT32(1U, test_put_event_count);

    TEST_ASSERT_EQUAL(
        FWK_E_BUSY,
        qos_domain_set_config(
            FWK_ID_NONE,
            0U,
            TEST_CAPABILITY_LATENCY,
            0U,
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG |
                SCMI_PERF_QOS_CONFIG_PLATFORM_RESET_FLAG,
            &request_event));
    TEST_ASSERT_EQUAL_UINT32(1U, test_put_event_count);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, qos_domain_execute_config(&result));
    TEST_ASSERT_FALSE(pending_config.active);
    TEST_ASSERT_EQUAL(MOD_QOS_DOMAIN_CONFIG_RESET_PLATFORM, result.operation);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0U,
            TEST_CAPABILITY_LATENCY,
            &value));
    TEST_ASSERT_EQUAL_UINT32(test_cluster0_defaults[0], value);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER1),
            0U,
            TEST_CAPABILITY_LATENCY,
            &value));
    TEST_ASSERT_EQUAL_UINT32(test_cluster1_defaults[0], value);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            FWK_ID_NONE,
            0U,
            TEST_CAPABILITY_LATENCY,
            0U,
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG |
                SCMI_PERF_QOS_CONFIG_PLATFORM_RESET_FLAG,
            &request_event));
    TEST_ASSERT_EQUAL(FWK_SUCCESS, qos_domain_execute_config(&result));
    TEST_ASSERT_FALSE(pending_config.active);

    test_put_event_status = FWK_E_NOMEM;
    TEST_ASSERT_EQUAL(
        FWK_E_NOMEM,
        qos_domain_set_config(
            FWK_ID_NONE,
            0U,
            TEST_CAPABILITY_LATENCY,
            0U,
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG |
                SCMI_PERF_QOS_CONFIG_PLATFORM_RESET_FLAG,
            &request_event));
    TEST_ASSERT_FALSE(pending_config.active);
}

void test_qos_domain_platform_reset_capability_absent(void)
{
    const struct fwk_event request_event = {
        .id = FWK_ID_EVENT_INIT(TEST_OTHER_MODULE_IDX, 0U),
        .target_id = FWK_ID_MODULE_INIT(TEST_OTHER_MODULE_IDX),
    };

    initialize_and_bind_test_domains(1U);
    test_domain_ctx_table[TEST_DOMAIN_CLUSTER0].domain_config =
        &test_domain_configs[TEST_DOMAIN_ROOT];
    test_domain_ctx_table[TEST_DOMAIN_CLUSTER1].domain_config =
        &test_domain_configs[TEST_DOMAIN_ROOT];
    __fwk_put_event_Stub(test_put_event_callback);

    TEST_ASSERT_EQUAL(
        FWK_E_SUPPORT,
        qos_domain_set_config(
            FWK_ID_NONE,
            0U,
            TEST_CAPABILITY_LATENCY,
            0U,
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG |
                SCMI_PERF_QOS_CONFIG_PLATFORM_RESET_FLAG,
            &request_event));
    TEST_ASSERT_FALSE(pending_config.active);
    TEST_ASSERT_EQUAL_UINT32(0U, test_put_event_count);
}

void test_qos_domain_execute_config(void)
{
    const fwk_id_t domain_id = test_domain_id(TEST_DOMAIN_CLUSTER1);
    const struct fwk_event request_event = {
        .id = FWK_ID_EVENT_INIT(TEST_OTHER_MODULE_IDX, 0U),
        .target_id = FWK_ID_MODULE_INIT(TEST_OTHER_MODULE_IDX),
    };
    struct mod_qos_domain_config_result result;
    uint32_t value;

    initialize_and_bind_test_domains(1U);
    __fwk_put_event_Stub(test_put_event_callback);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, qos_domain_execute_config(NULL));
    TEST_ASSERT_EQUAL(FWK_E_PARAM, qos_domain_execute_config(&result));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            domain_id,
            0U,
            TEST_CAPABILITY_LATENCY,
            11U,
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG,
            &request_event));
    TEST_ASSERT_EQUAL(FWK_SUCCESS, qos_domain_execute_config(&result));
    TEST_ASSERT_FALSE(pending_config.active);
    TEST_ASSERT_EQUAL_UINT32(TEST_CAPABILITY_LATENCY, result.capability);
    TEST_ASSERT_EQUAL_UINT32(10U, result.qos_value);
    TEST_ASSERT_EQUAL(MOD_QOS_DOMAIN_CONFIG_SET, result.operation);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(domain_id, 0U, TEST_CAPABILITY_LATENCY, &value));
    TEST_ASSERT_EQUAL_UINT32(10U, value);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            domain_id,
            0U,
            TEST_CAPABILITY_LATENCY,
            0U,
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG |
                SCMI_PERF_QOS_CONFIG_DOMAIN_RESET_FLAG,
            &request_event));
    TEST_ASSERT_EQUAL(FWK_SUCCESS, qos_domain_execute_config(&result));
    TEST_ASSERT_FALSE(pending_config.active);
    TEST_ASSERT_EQUAL(MOD_QOS_DOMAIN_CONFIG_RESET_DOMAIN, result.operation);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(domain_id, 0U, TEST_CAPABILITY_LATENCY, &value));
    TEST_ASSERT_EQUAL_UINT32(test_cluster1_defaults[0], value);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            domain_id,
            0U,
            TEST_CAPABILITY_LATENCY,
            0U,
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG |
                SCMI_PERF_QOS_CONFIG_SIBLING_RESET_FLAG,
            &request_event));
    TEST_ASSERT_EQUAL(FWK_SUCCESS, qos_domain_execute_config(&result));
    TEST_ASSERT_FALSE(pending_config.active);
    TEST_ASSERT_EQUAL(MOD_QOS_DOMAIN_CONFIG_RESET_SIBLING, result.operation);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            domain_id,
            0U,
            TEST_CAPABILITY_LATENCY,
            5U,
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG,
            &request_event));
    TEST_ASSERT_EQUAL(
        FWK_E_BUSY,
        qos_domain_set_config(
            domain_id,
            0U,
            TEST_CAPABILITY_LATENCY,
            6U,
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG,
            &request_event));

    pending_config.agent_id = qos_domain_ctx.agent_count;
    TEST_ASSERT_EQUAL(FWK_E_RANGE, qos_domain_execute_config(&result));
    TEST_ASSERT_EQUAL_UINT32(TEST_CAPABILITY_LATENCY, result.capability);
    TEST_ASSERT_EQUAL_UINT32(5U, result.qos_value);
    TEST_ASSERT_EQUAL(MOD_QOS_DOMAIN_CONFIG_SET, result.operation);
    TEST_ASSERT_FALSE(pending_config.active);
}

/*
 * Module initialization tests.
 */

void test_qos_domain_init_null_config(void)
{
    int status;

    status = qos_domain_init(test_module_id(), 1, NULL);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_qos_domain_init_agent_count_above_max(void)
{
    int status;
    const struct mod_qos_domain_config config = {
        .agent_count = MOD_SCMI_PERF_QOS_MAX_AGENTS + 1,
    };

    status = qos_domain_init(test_module_id(), 1, &config);

    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_init_allocation_failure(void)
{
    int status;
    const struct mod_qos_domain_config config = {
        .agent_count = 1,
    };

    fwk_mm_calloc_ExpectAndReturn(1, sizeof(struct qos_domain_ctx), NULL);

    status = qos_domain_init(test_module_id(), 1, &config);

    TEST_ASSERT_EQUAL(FWK_E_NOMEM, status);
}

void test_qos_domain_init_success(void)
{
    int status;
    const struct mod_qos_domain_config config = {
        .agent_count = 2,
    };

    fwk_mm_calloc_ExpectAndReturn(
        TEST_DOMAIN_COUNT,
        sizeof(struct qos_domain_ctx),
        test_domain_ctx_table);

    status = qos_domain_init(test_module_id(), TEST_DOMAIN_COUNT, &config);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_PTR(
        test_domain_ctx_table, qos_domain_ctx.domain_ctx_table);
    TEST_ASSERT_EQUAL_UINT32(TEST_DOMAIN_COUNT, qos_domain_ctx.domain_count);
    TEST_ASSERT_EQUAL_UINT32(2, qos_domain_ctx.agent_count);
}

/*
 * Element initialization tests.
 */

void test_qos_domain_element_init_null_config(void)
{
    int status;

    prepare_module_context(1, 1);

    status = qos_domain_element_init(test_domain_id(0), 0, NULL);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_qos_domain_element_init_index_equal_count(void)
{
    int status;

    prepare_module_context(1, 1);

    status = qos_domain_element_init(
        test_domain_id(1), 1, &test_domain_configs[TEST_DOMAIN_ROOT]);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_qos_domain_element_init_capabilities_null(void)
{
    int status;
    const uint32_t default_value[] = {
        1,
    };
    const struct mod_qos_domain_element_config config = {
        .parent_idx = UINT32_MAX,
        .qos_capabilities = NULL,
        .qos_capability_count = 1,
        .qos_default_values = default_value,
    };

    prepare_module_context(1, 1);

    status = qos_domain_element_init(test_domain_id(0), 0, &config);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_qos_domain_element_init_defaults_null(void)
{
    int status;
    const struct mod_qos_domain_element_config config = {
        .parent_idx = UINT32_MAX,
        .qos_capabilities = test_capabilities,
        .qos_capability_count = 1,
        .qos_default_values = NULL,
    };

    prepare_module_context(1, 1);

    status = qos_domain_element_init(test_domain_id(0), 0, &config);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_qos_domain_element_init_capability_count_above_max(void)
{
    int status;
    struct mod_qos_domain_capability
        capabilities[MOD_SCMI_PERF_QOS_MAX_CAPABILITIES + 1];
    uint32_t defaults[MOD_SCMI_PERF_QOS_MAX_CAPABILITIES + 1];
    const struct mod_qos_domain_element_config config = {
        .parent_idx = UINT32_MAX,
        .qos_capabilities = capabilities,
        .qos_capability_count = MOD_SCMI_PERF_QOS_MAX_CAPABILITIES + 1,
        .qos_default_values = defaults,
    };

    prepare_module_context(1, 1);

    status = qos_domain_element_init(test_domain_id(0), 0, &config);

    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_element_init_topology_only(void)
{
    int status;
    fwk_id_t element_id = test_domain_id(0);

    prepare_module_context(1, 1);

    status = qos_domain_element_init(
        element_id, 0, &test_domain_configs[TEST_DOMAIN_ROOT]);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_TRUE(fwk_id_is_equal(test_domain_ctx_table[0].id, element_id));
    TEST_ASSERT_EQUAL_PTR(
        &test_domain_configs[TEST_DOMAIN_ROOT],
        test_domain_ctx_table[0].domain_config);
}

void test_qos_domain_element_init_default_below_minimum(void)
{
    int status;
    const struct mod_qos_domain_capability capability = {
        .capability = TEST_CAPABILITY_LATENCY,
        .qos_attribute_1_min = 5,
        .qos_attribute_1_max = 10,
        .name = "LATENCY",
    };
    const uint32_t default_value[] = {
        4,
    };
    const struct mod_qos_domain_element_config config = {
        .parent_idx = UINT32_MAX,
        .qos_capabilities = &capability,
        .qos_capability_count = 1,
        .qos_default_values = default_value,
    };

    prepare_module_context(1, 1);

    status = qos_domain_element_init(test_domain_id(0), 0, &config);

    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_element_init_default_above_maximum(void)
{
    int status;
    const struct mod_qos_domain_capability capability = {
        .capability = TEST_CAPABILITY_LATENCY,
        .qos_attribute_1_min = 5,
        .qos_attribute_1_max = 10,
        .name = "LATENCY",
    };
    const uint32_t default_value[] = {
        11,
    };
    const struct mod_qos_domain_element_config config = {
        .parent_idx = UINT32_MAX,
        .qos_capabilities = &capability,
        .qos_capability_count = 1,
        .qos_default_values = default_value,
    };

    prepare_module_context(1, 1);

    status = qos_domain_element_init(test_domain_id(0), 0, &config);

    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_element_init_defaults_at_boundaries(void)
{
    int status;
    const struct mod_qos_domain_capability capabilities[] = {
        {
            .capability = TEST_CAPABILITY_LATENCY,
            .qos_attribute_1_min = 5,
            .qos_attribute_1_max = 10,
            .name = "MINIMUM",
        },
        {
            .capability = TEST_CAPABILITY_BANDWIDTH,
            .qos_attribute_1_min = 20,
            .qos_attribute_1_max = 30,
            .name = "MAXIMUM",
        },
    };
    const uint32_t defaults[] = {
        5,
        30,
    };
    const struct mod_qos_domain_element_config config = {
        .parent_idx = UINT32_MAX,
        .qos_capabilities = capabilities,
        .qos_capability_count = FWK_ARRAY_SIZE(capabilities),
        .qos_default_values = defaults,
    };

    prepare_module_context(1, 1);

    status = qos_domain_element_init(test_domain_id(0), 0, &config);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(
        5, test_domain_ctx_table[0].agent_ctx_table[0].config_values[0]);
    TEST_ASSERT_EQUAL_UINT32(
        30, test_domain_ctx_table[0].agent_ctx_table[0].config_values[1]);
}

void test_qos_domain_element_init_all_agents_receive_defaults(void)
{
    int status;
    unsigned int agent_idx;

    prepare_module_context(1, 3);

    status = qos_domain_element_init(
        test_domain_id(0), 0, &test_domain_configs[TEST_DOMAIN_CLUSTER0]);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    for (agent_idx = 0; agent_idx < 3; agent_idx++) {
        TEST_ASSERT_EQUAL_UINT32(
            test_cluster0_defaults[0],
            test_domain_ctx_table[0]
                .agent_ctx_table[agent_idx]
                .config_values[0]);
        TEST_ASSERT_EQUAL_UINT32(
            test_cluster0_defaults[1],
            test_domain_ctx_table[0]
                .agent_ctx_table[agent_idx]
                .config_values[1]);
    }
}

void test_qos_domain_element_init_domain_specific_defaults(void)
{
    int status;

    prepare_module_context(2, 1);

    status = qos_domain_element_init(
        test_domain_id(0), 0, &test_domain_configs[TEST_DOMAIN_CLUSTER0]);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = qos_domain_element_init(
        test_domain_id(1), 1, &test_domain_configs[TEST_DOMAIN_CLUSTER1]);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    TEST_ASSERT_EQUAL_UINT32(
        test_cluster0_defaults[0],
        test_domain_ctx_table[0].agent_ctx_table[0].config_values[0]);
    TEST_ASSERT_EQUAL_UINT32(
        test_cluster1_defaults[0],
        test_domain_ctx_table[1].agent_ctx_table[0].config_values[0]);
}

/*
 * Topology and binding tests.
 */

void test_qos_domain_bind_valid_parent_relationship(void)
{
    int status;

    initialize_test_domains(1);

    fwk_module_bind_ExpectAnyArgsAndReturn(FWK_SUCCESS);
    status = qos_domain_bind(test_module_id(), 0);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_PTR(
        &test_domain_ctx_table[TEST_DOMAIN_ROOT],
        test_domain_ctx_table[TEST_DOMAIN_CLUSTER0].parent);
    TEST_ASSERT_EQUAL_PTR(
        &test_domain_ctx_table[TEST_DOMAIN_ROOT],
        test_domain_ctx_table[TEST_DOMAIN_CLUSTER1].parent);
}

void test_qos_domain_bind_root_domain(void)
{
    initialize_and_bind_test_domains(1);

    TEST_ASSERT_NULL(test_domain_ctx_table[TEST_DOMAIN_ROOT].parent);
}

void test_qos_domain_bind_invalid_parent(void)
{
    int status;
    const struct mod_qos_domain_element_config invalid_config = {
        .parent_idx = TEST_DOMAIN_COUNT,
        .qos_capabilities = NULL,
        .qos_capability_count = 0,
        .qos_default_values = NULL,
    };

    prepare_module_context(1, 1);

    status = qos_domain_element_init(test_domain_id(0), 0, &invalid_config);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    fwk_module_bind_ExpectAnyArgsAndReturn(FWK_SUCCESS);
    status = qos_domain_bind(test_module_id(), 0);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_qos_domain_bind_element_call_is_ignored(void)
{
    int status;

    initialize_test_domains(1);

    status = qos_domain_bind(test_domain_id(0), 0);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_NULL(test_domain_ctx_table[TEST_DOMAIN_CLUSTER0].parent);
}

void test_qos_domain_bind_nonzero_round_is_ignored(void)
{
    int status;

    initialize_test_domains(1);

    status = qos_domain_bind(test_module_id(), 1);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_NULL(test_domain_ctx_table[TEST_DOMAIN_CLUSTER0].parent);
}

/*
 * Discovery API tests.
 */

void test_qos_domain_get_parent_child(void)
{
    int status;
    fwk_id_t parent_id;

    initialize_and_bind_test_domains(1);

    status = qos_domain_get_parent_id(
        test_domain_id(TEST_DOMAIN_CLUSTER0), &parent_id);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_TRUE(
        fwk_id_is_equal(test_domain_id(TEST_DOMAIN_ROOT), parent_id));
}

void test_qos_domain_get_parent_root(void)
{
    int status;
    fwk_id_t parent_id;

    initialize_and_bind_test_domains(1);

    status =
        qos_domain_get_parent_id(test_domain_id(TEST_DOMAIN_ROOT), &parent_id);

    TEST_ASSERT_EQUAL(FWK_E_SUPPORT, status);
}

void test_qos_domain_get_parent_null_output(void)
{
    int status;

    initialize_and_bind_test_domains(1);

    status =
        qos_domain_get_parent_id(test_domain_id(TEST_DOMAIN_CLUSTER0), NULL);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_qos_domain_get_attributes(void)
{
    int status;
    struct mod_qos_domain_attributes attributes;

    initialize_test_domains(1);

    status = qos_domain_get_attributes(
        test_domain_id(TEST_DOMAIN_CLUSTER1), &attributes);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_TRUE(attributes.async_qos_config_support);
    TEST_ASSERT_FALSE(attributes.qos_only);
    TEST_ASSERT_EQUAL_UINT32(200U, attributes.guaranteed_perf_level);
    TEST_ASSERT_EQUAL_HEX32(0x3U, attributes.qos_capability_types);
}

void test_qos_domain_get_attributes_null_output(void)
{
    int status;

    initialize_test_domains(1);

    status =
        qos_domain_get_attributes(test_domain_id(TEST_DOMAIN_CLUSTER0), NULL);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_qos_domain_get_attributes_no_domain(void)
{
    struct mod_qos_domain_attributes attributes;

    TEST_ASSERT_EQUAL(
        FWK_E_SUPPORT, qos_domain_get_attributes(FWK_ID_NONE, &attributes));
}

void test_qos_domain_get_capability_attributes(void)
{
    int status;
    struct mod_qos_domain_capability capability;

    initialize_test_domains(1);

    status = qos_domain_get_capability_attributes(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        TEST_CAPABILITY_BANDWIDTH,
        &capability);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(TEST_CAPABILITY_BANDWIDTH, capability.capability);
    TEST_ASSERT_EQUAL_UINT32(100, capability.qos_attribute_1);
    TEST_ASSERT_EQUAL_UINT32(20, capability.qos_attribute_1_min);
    TEST_ASSERT_EQUAL_UINT32(100, capability.qos_attribute_1_max);
    TEST_ASSERT_EQUAL_STRING("BANDWIDTH", capability.name);
}

void test_qos_domain_get_capability_attributes_unknown(void)
{
    int status;
    struct mod_qos_domain_capability capability;

    initialize_test_domains(1);

    status = qos_domain_get_capability_attributes(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        UINT32_C(0x00040001),
        &capability);

    TEST_ASSERT_EQUAL(FWK_E_SUPPORT, status);
}

void test_qos_domain_get_capability_attributes_malformed(void)
{
    int status;
    struct mod_qos_domain_capability capability;

    initialize_test_domains(1);

    status = qos_domain_get_capability_attributes(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        UINT32_C(0x01010001),
        &capability);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);

    status = qos_domain_get_capability_attributes(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        UINT32_C(0x00030001),
        &capability);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);

    status = qos_domain_get_capability_attributes(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        UINT32_C(0x00010003),
        &capability);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_get_capability_by_idx(void)
{
    int status;
    struct mod_qos_domain_capability capability;

    initialize_test_domains(1);

    status = qos_domain_get_capability_by_idx(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, &capability);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(TEST_CAPABILITY_LATENCY, capability.capability);
    TEST_ASSERT_EQUAL_STRING("LATENCY", capability.name);
}

void test_qos_domain_get_capability_by_idx_equal_count(void)
{
    int status;
    struct mod_qos_domain_capability capability;

    initialize_test_domains(1);

    status = qos_domain_get_capability_by_idx(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        FWK_ARRAY_SIZE(test_capabilities),
        &capability);

    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_get_capability_subtypes(void)
{
    int status;
    uint32_t capability_subtypes;

    initialize_test_domains(1);

    status = qos_domain_get_capability_subtypes(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 1U, &capability_subtypes);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(1U, capability_subtypes);
}

void test_qos_domain_get_capability_subtypes_malformed(void)
{
    int status;
    uint32_t capability_subtypes;

    initialize_test_domains(1);

    status = qos_domain_get_capability_subtypes(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        SCMI_PERF_QOS_CAPABILITY_TYPE_RESERVED_MASK,
        &capability_subtypes);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);

    status = qos_domain_get_capability_subtypes(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0U, &capability_subtypes);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);

    status = qos_domain_get_capability_subtypes(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 3U, &capability_subtypes);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_get_capability_subtypes_unsupported(void)
{
    int status;
    uint32_t capability_subtypes;

    initialize_test_domains(1);

    status = qos_domain_get_capability_subtypes(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 4U, &capability_subtypes);

    TEST_ASSERT_EQUAL(FWK_E_SUPPORT, status);
    TEST_ASSERT_EQUAL_UINT32(0U, capability_subtypes);
}

void test_qos_domain_get_capability_subtypes_without_subtype(void)
{
    int status;
    uint32_t capability_subtypes;
    static const struct mod_qos_domain_capability capability = {
        .capability = UINT32_C(0x00040000),
    };
    static const struct mod_qos_domain_element_config domain_config = {
        .qos_capabilities = &capability,
        .qos_capability_count = 1U,
    };

    initialize_test_domains(1);
    test_domain_ctx_table[TEST_DOMAIN_CLUSTER0].domain_config = &domain_config;

    status = qos_domain_get_capability_subtypes(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 4U, &capability_subtypes);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(0U, capability_subtypes);
}

/*
 * Runtime configuration tests.
 */

void test_qos_domain_get_config_returns_default(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(1);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_LATENCY,
        &qos_value);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(test_cluster0_defaults[0], qos_value);
}

void test_qos_domain_set_get_config(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(1);

    status = qos_domain_set_value(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, TEST_CAPABILITY_LATENCY, 7);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_LATENCY,
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(7, qos_value);
}

void test_qos_domain_set_config_at_boundaries(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(1);

    status = qos_domain_set_value(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, TEST_CAPABILITY_LATENCY, 0);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = qos_domain_set_value(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_BANDWIDTH,
        100);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_LATENCY,
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(0, qos_value);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_BANDWIDTH,
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(100, qos_value);
}

void test_qos_domain_set_config_below_minimum(void)
{
    int status;

    initialize_test_domains(1);

    status = qos_domain_set_value(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, TEST_CAPABILITY_BANDWIDTH, 19);

    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_set_config_above_maximum(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(1);

    status = qos_domain_set_value(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, TEST_CAPABILITY_LATENCY, 11);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_LATENCY,
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(10, qos_value);

    status = qos_domain_set_value(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_BANDWIDTH,
        101);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_BANDWIDTH,
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(100, qos_value);
}

void test_qos_domain_set_failure_preserves_old_value(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(1);

    status = qos_domain_set_value(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, TEST_CAPABILITY_LATENCY, 7);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = qos_domain_set_value(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_LATENCY,
        UINT32_MAX);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_LATENCY,
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(7, qos_value);
}

void test_qos_domain_rejects_edp_above_maximum(void)
{
    int status;

    initialize_priority_domains();

    status = qos_domain_set_value(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0U,
        QOS_EDP_TYPE | UINT32_C(0x1),
        256U);

    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_set_config_invalid_agent(void)
{
    int status;

    initialize_test_domains(1);

    status = qos_domain_set_value(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 1, TEST_CAPABILITY_LATENCY, 7);

    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_get_config_invalid_agent(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(1);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        1,
        TEST_CAPABILITY_LATENCY,
        &qos_value);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_qos_domain_set_config_unknown_capability(void)
{
    int status;

    initialize_test_domains(1);

    status = qos_domain_set_value(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, UINT32_C(0x00040001), 1);

    TEST_ASSERT_EQUAL(FWK_E_SUPPORT, status);
}

void test_qos_domain_set_config_reserved_type_bits(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(1);

    status = qos_domain_set_value(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, TEST_CAPABILITY_LATENCY, 7);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = qos_domain_set_value(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, UINT32_C(0x01010001), 1);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_LATENCY,
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(7, qos_value);
}

void test_qos_domain_set_config_reserved_subtype_bits(void)
{
    int status;

    initialize_test_domains(1);

    status = qos_domain_set_value(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, UINT32_C(0x00010101), 1);

    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_set_config_requires_one_type(void)
{
    int status;

    initialize_test_domains(1);

    status = qos_domain_set_value(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, UINT32_C(0x00000001), 1);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);

    status = qos_domain_set_value(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, UINT32_C(0x00030001), 1);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_set_config_allows_at_most_one_subtype(void)
{
    int status;

    initialize_test_domains(1);

    status = qos_domain_set_value(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, UINT32_C(0x00010003), 1);

    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_get_config_unknown_capability(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(1);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        UINT32_C(0x00040001),
        &qos_value);

    TEST_ASSERT_EQUAL(FWK_E_SUPPORT, status);
}

void test_qos_domain_get_config_malformed_capability(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(1);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        UINT32_C(0x01010001),
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        UINT32_C(0x00030001),
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        UINT32_C(0x00010003),
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_get_config_null_output(void)
{
    int status;

    initialize_test_domains(1);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, TEST_CAPABILITY_LATENCY, NULL);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_qos_domain_per_agent_isolation(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(2);

    status = qos_domain_set_value(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, TEST_CAPABILITY_LATENCY, 7);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_LATENCY,
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(7, qos_value);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        1,
        TEST_CAPABILITY_LATENCY,
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(test_cluster0_defaults[0], qos_value);
}

void test_qos_domain_per_domain_isolation(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(1);

    status = qos_domain_set_value(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, TEST_CAPABILITY_LATENCY, 7);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER1),
        0,
        TEST_CAPABILITY_LATENCY,
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(test_cluster1_defaults[0], qos_value);
}

void test_qos_domain_per_capability_isolation(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(1);

    status = qos_domain_set_value(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, TEST_CAPABILITY_LATENCY, 7);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_BANDWIDTH,
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(test_cluster0_defaults[1], qos_value);
}

void test_qos_domain_reset_domain_isolated(void)
{
    uint32_t value;

    initialize_test_domains(2);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_value(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0,
            TEST_CAPABILITY_LATENCY,
            7));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_value(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            1,
            TEST_CAPABILITY_LATENCY,
            8));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_value(
            test_domain_id(TEST_DOMAIN_CLUSTER1),
            0,
            TEST_CAPABILITY_LATENCY,
            9));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_value(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0,
            TEST_CAPABILITY_BANDWIDTH,
            80));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_reset_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0,
            TEST_CAPABILITY_LATENCY,
            MOD_QOS_DOMAIN_CONFIG_RESET_DOMAIN));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0,
            TEST_CAPABILITY_LATENCY,
            &value));
    TEST_ASSERT_EQUAL_UINT32(test_cluster0_defaults[0], value);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            1,
            TEST_CAPABILITY_LATENCY,
            &value));
    TEST_ASSERT_EQUAL_UINT32(8, value);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER1),
            0,
            TEST_CAPABILITY_LATENCY,
            &value));
    TEST_ASSERT_EQUAL_UINT32(9, value);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0,
            TEST_CAPABILITY_BANDWIDTH,
            &value));
    TEST_ASSERT_EQUAL_UINT32(80, value);
}

void test_qos_domain_reset_siblings(void)
{
    uint32_t value;

    initialize_and_bind_test_domains(2);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_value(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0,
            TEST_CAPABILITY_LATENCY,
            7));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_value(
            test_domain_id(TEST_DOMAIN_CLUSTER1),
            0,
            TEST_CAPABILITY_LATENCY,
            8));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_value(
            test_domain_id(TEST_DOMAIN_CLUSTER1),
            1,
            TEST_CAPABILITY_LATENCY,
            9));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_reset_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0,
            TEST_CAPABILITY_LATENCY,
            MOD_QOS_DOMAIN_CONFIG_RESET_SIBLING));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0,
            TEST_CAPABILITY_LATENCY,
            &value));
    TEST_ASSERT_EQUAL_UINT32(test_cluster0_defaults[0], value);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER1),
            0,
            TEST_CAPABILITY_LATENCY,
            &value));
    TEST_ASSERT_EQUAL_UINT32(test_cluster1_defaults[0], value);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER1),
            1,
            TEST_CAPABILITY_LATENCY,
            &value));
    TEST_ASSERT_EQUAL_UINT32(9, value);
}

void test_qos_domain_reset_siblings_rejects_unsupported_target(void)
{
    uint32_t value;
    const struct mod_qos_domain_element_config configs[] = {
        [TEST_DOMAIN_CLUSTER0] = {
            .parent_idx = TEST_DOMAIN_ROOT,
        },
        [TEST_DOMAIN_CLUSTER1] = {
            .parent_idx = TEST_DOMAIN_ROOT,
            .qos_capabilities = test_capabilities,
            .qos_capability_count = FWK_ARRAY_SIZE(test_capabilities),
            .qos_default_values = test_cluster1_defaults,
        },
        [TEST_DOMAIN_ROOT] = {
            .parent_idx = UINT32_MAX,
        },
    };

    prepare_module_context(TEST_DOMAIN_COUNT, 1U);
    for (unsigned int domain_idx = 0U; domain_idx < TEST_DOMAIN_COUNT;
         domain_idx++) {
        TEST_ASSERT_EQUAL(
            FWK_SUCCESS,
            qos_domain_element_init(
                test_domain_id(domain_idx), 0U, &configs[domain_idx]));
    }
    fwk_module_bind_ExpectAnyArgsAndReturn(FWK_SUCCESS);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, qos_domain_bind(test_module_id(), 0U));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_value(
            test_domain_id(TEST_DOMAIN_CLUSTER1),
            0U,
            TEST_CAPABILITY_LATENCY,
            7U));

    TEST_ASSERT_EQUAL(
        FWK_E_SUPPORT,
        qos_domain_reset_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0U,
            TEST_CAPABILITY_LATENCY,
            MOD_QOS_DOMAIN_CONFIG_RESET_SIBLING));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER1),
            0U,
            TEST_CAPABILITY_LATENCY,
            &value));
    TEST_ASSERT_EQUAL_UINT32(7U, value);
}

void test_qos_domain_reset_sibling_without_parent(void)
{
    uint32_t value;
    const struct mod_qos_domain_element_config config = {
        .parent_idx = UINT32_MAX,
        .qos_capabilities = test_capabilities,
        .qos_capability_count = FWK_ARRAY_SIZE(test_capabilities),
        .qos_default_values = test_cluster0_defaults,
    };

    prepare_module_context(1U, 1U);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, qos_domain_element_init(test_domain_id(0U), 0U, &config));
    fwk_module_bind_ExpectAnyArgsAndReturn(FWK_SUCCESS);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, qos_domain_bind(test_module_id(), 0U));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_value(
            test_domain_id(0U), 0U, TEST_CAPABILITY_LATENCY, 7U));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_reset_config(
            test_domain_id(0U),
            0U,
            TEST_CAPABILITY_LATENCY,
            MOD_QOS_DOMAIN_CONFIG_RESET_SIBLING));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(0U), 0U, TEST_CAPABILITY_LATENCY, &value));
    TEST_ASSERT_EQUAL_UINT32(test_cluster0_defaults[0], value);
}

void test_qos_domain_rejects_foreign_module_element(void)
{
    struct qos_domain_ctx *domain_ctx;
    fwk_id_t foreign_domain_id =
        FWK_ID_ELEMENT_INIT(TEST_OTHER_MODULE_IDX, TEST_DOMAIN_CLUSTER0);

    initialize_test_domains(1U);

    TEST_ASSERT_EQUAL(
        FWK_E_PARAM, qos_domain_get_ctx(foreign_domain_id, &domain_ctx));
}

void test_qos_domain_reset_platform(void)
{
    uint32_t value;

    initialize_and_bind_test_domains(2);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_value(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0,
            TEST_CAPABILITY_LATENCY,
            7));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_value(
            test_domain_id(TEST_DOMAIN_CLUSTER1),
            0,
            TEST_CAPABILITY_LATENCY,
            8));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_value(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            1,
            TEST_CAPABILITY_LATENCY,
            9));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_reset_config(
            FWK_ID_NONE,
            0,
            TEST_CAPABILITY_LATENCY,
            MOD_QOS_DOMAIN_CONFIG_RESET_PLATFORM));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0,
            TEST_CAPABILITY_LATENCY,
            &value));
    TEST_ASSERT_EQUAL_UINT32(test_cluster0_defaults[0], value);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER1),
            0,
            TEST_CAPABILITY_LATENCY,
            &value));
    TEST_ASSERT_EQUAL_UINT32(test_cluster1_defaults[0], value);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            1,
            TEST_CAPABILITY_LATENCY,
            &value));
    TEST_ASSERT_EQUAL_UINT32(9, value);
}

void test_qos_domain_reset_validation(void)
{
    initialize_and_bind_test_domains(1);

    TEST_ASSERT_EQUAL(
        FWK_E_RANGE,
        qos_domain_reset_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            1,
            TEST_CAPABILITY_LATENCY,
            MOD_QOS_DOMAIN_CONFIG_RESET_DOMAIN));
    TEST_ASSERT_EQUAL(
        FWK_E_RANGE,
        qos_domain_reset_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0,
            UINT32_C(0x00030001),
            MOD_QOS_DOMAIN_CONFIG_RESET_DOMAIN));
    TEST_ASSERT_EQUAL(
        FWK_E_SUPPORT,
        qos_domain_reset_config(
            FWK_ID_NONE,
            0,
            UINT32_C(0x00040001),
            MOD_QOS_DOMAIN_CONFIG_RESET_PLATFORM));
    TEST_ASSERT_EQUAL(
        FWK_E_SUPPORT,
        qos_domain_reset_config(
            test_domain_id(TEST_DOMAIN_ROOT),
            0,
            TEST_CAPABILITY_LATENCY,
            MOD_QOS_DOMAIN_CONFIG_RESET_SIBLING));
}

void test_qos_power_request_admitted_with_available_budget(void)
{
    int status;
    struct mod_qos_domain_power_decision decision;
    const struct mod_qos_domain_power_state states[] = {
        {
            .domain_id = FWK_ID_ELEMENT_INIT(
                TEST_MODULE_IDX, TEST_DOMAIN_CLUSTER0),
            .current_power = 30,
            .max_power = 50,
            .floor_power = 20,
        },
        {
            .domain_id = FWK_ID_ELEMENT_INIT(
                TEST_MODULE_IDX, TEST_DOMAIN_CLUSTER1),
            .current_power = 30,
            .max_power = 50,
            .floor_power = 20,
        },
    };

    initialize_priority_domains();
    status = qos_domain_evaluate_power_request(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0U,
        50U,
        states,
        FWK_ARRAY_SIZE(states),
        &decision);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(MOD_QOS_DOMAIN_POWER_ADMIT, decision.action);
    TEST_ASSERT_EQUAL_UINT64(
        80U, qos_domain_ctx.domain_ctx_table[TEST_DOMAIN_ROOT].power_budget);
}

void test_qos_power_policy_prefers_edp_then_reclaimable_power(void)
{
    TEST_ASSERT_TRUE(qos_domain_is_preferred_victim(
        QOS_RELATIVE_PRIORITY_TYPE, 3U, 5U, 10U, 2U, 9U, 50U));
    TEST_ASSERT_TRUE(qos_domain_is_preferred_victim(
        QOS_RELATIVE_PRIORITY_TYPE, 3U, 5U, 10U, 3U, 3U, 50U));
    TEST_ASSERT_TRUE(qos_domain_is_preferred_victim(
        QOS_RELATIVE_PRIORITY_TYPE, 3U, 5U, 50U, 3U, 5U, 10U));
    TEST_ASSERT_FALSE(qos_domain_is_preferred_victim(
        QOS_RELATIVE_PRIORITY_TYPE, 2U, 9U, 50U, 3U, 5U, 10U));
    TEST_ASSERT_TRUE(qos_domain_is_preferred_victim(
        QOS_PROPORTIONAL_PRIORITY_TYPE, 1U, 3U, 10U, 2U, 9U, 50U));
}

void test_qos_power_request_combines_reclaim_and_orders_victims(void)
{
    int status;
    const uint32_t requester_values[] = { 0U, 0U, 0U };
    const uint32_t victim1_values[] = { 0U, 3U, 0U };
    const uint32_t victim2_values[] = { 0U, 2U, 0U };
    const struct mod_qos_domain_element_config configs[] = {
        {
            .parent_idx = 3U,
            .qos_capabilities = test_priority_capabilities,
            .qos_capability_count = FWK_ARRAY_SIZE(test_priority_capabilities),
            .qos_default_values = requester_values,
        },
        {
            .parent_idx = 3U,
            .qos_capabilities = test_priority_capabilities,
            .qos_capability_count = FWK_ARRAY_SIZE(test_priority_capabilities),
            .qos_default_values = victim1_values,
        },
        {
            .parent_idx = 3U,
            .qos_capabilities = test_priority_capabilities,
            .qos_capability_count = FWK_ARRAY_SIZE(test_priority_capabilities),
            .qos_default_values = victim2_values,
        },
        {
            .parent_idx = UINT32_MAX,
            .power_budget_reduction = 40U,
        },
    };
    struct qos_domain_ctx contexts[FWK_ARRAY_SIZE(configs)] = { 0 };
    const struct mod_qos_domain_power_state states[] = {
        {
            .domain_id = FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, 0U),
            .current_power = 30U,
            .max_power = 50U,
            .floor_power = 20U,
        },
        {
            .domain_id = FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, 1U),
            .current_power = 40U,
            .max_power = 50U,
            .floor_level = 1000U,
            .floor_power = 34U,
        },
        {
            .domain_id = FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, 2U),
            .current_power = 40U,
            .max_power = 50U,
            .floor_level = 1000U,
            .floor_power = 34U,
        },
    };
    struct mod_qos_domain_power_decision decision;
    size_t idx;

    qos_domain_ctx.domain_ctx_table = contexts;
    qos_domain_ctx.domain_count = FWK_ARRAY_SIZE(contexts);
    qos_domain_ctx.agent_count = 1U;
    for (idx = 0U; idx < FWK_ARRAY_SIZE(contexts); idx++) {
        contexts[idx].id = test_domain_id(idx);
        contexts[idx].domain_config = &configs[idx];
        if (idx < 3U) {
            contexts[idx].parent = &contexts[3];
            memcpy(
                contexts[idx].agent_ctx_table[0].config_values,
                configs[idx].qos_default_values,
                sizeof(requester_values));
        }
    }

    status = qos_domain_evaluate_power_request(
        test_domain_id(0U), 0U, 40U, states, FWK_ARRAY_SIZE(states), &decision);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(MOD_QOS_DOMAIN_POWER_THROTTLE, decision.action);
    TEST_ASSERT_TRUE(
        fwk_id_is_equal(states[1].domain_id, decision.victim_domain_id));

    contexts[1].agent_ctx_table[0].config_values[1] = 2U;
    contexts[2].agent_ctx_table[0].config_values[1] = 3U;
    status = qos_domain_evaluate_power_request(
        test_domain_id(0U), 0U, 40U, states, FWK_ARRAY_SIZE(states), &decision);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(MOD_QOS_DOMAIN_POWER_THROTTLE, decision.action);
    TEST_ASSERT_TRUE(
        fwk_id_is_equal(states[2].domain_id, decision.victim_domain_id));
}

void test_qos_power_request_selects_lower_priority_victim(void)
{
    int status;
    struct mod_qos_domain_power_decision decision;
    const struct mod_qos_domain_power_state states[] = {
        {
            .domain_id = FWK_ID_ELEMENT_INIT(
                TEST_MODULE_IDX, TEST_DOMAIN_CLUSTER0),
            .current_power = 30,
            .max_power = 50,
            .floor_power = 20,
        },
        {
            .domain_id = FWK_ID_ELEMENT_INIT(
                TEST_MODULE_IDX, TEST_DOMAIN_CLUSTER1),
            .current_power = 80,
            .max_power = 50,
            .floor_level = 1000,
            .floor_power = 30,
        },
    };

    initialize_priority_domains();
    status = qos_domain_evaluate_power_request(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0U,
        50U,
        states,
        FWK_ARRAY_SIZE(states),
        &decision);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(MOD_QOS_DOMAIN_POWER_THROTTLE, decision.action);
    TEST_ASSERT_TRUE(fwk_id_is_equal(
        states[1].domain_id, decision.victim_domain_id));
    TEST_ASSERT_EQUAL_UINT32(1000U, decision.victim_target_level);
}

void test_qos_power_request_denied_when_reclaim_is_insufficient(void)
{
    int status;
    struct mod_qos_domain_power_decision decision;
    const struct mod_qos_domain_power_state states[] = {
        {
            .domain_id = FWK_ID_ELEMENT_INIT(
                TEST_MODULE_IDX, TEST_DOMAIN_CLUSTER0),
            .current_power = 30,
            .max_power = 50,
            .floor_power = 20,
        },
        {
            .domain_id = FWK_ID_ELEMENT_INIT(
                TEST_MODULE_IDX, TEST_DOMAIN_CLUSTER1),
            .current_power = 50,
            .max_power = 20,
            .floor_power = 40,
        },
    };

    initialize_priority_domains();
    status = qos_domain_evaluate_power_request(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0U,
        60U,
        states,
        FWK_ARRAY_SIZE(states),
        &decision);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(MOD_QOS_DOMAIN_POWER_DENY, decision.action);
}

/*
 * API binding tests.
 */

void test_qos_domain_bind_request_discovery_api(void)
{
    int status;
    const void *api = NULL;
    fwk_id_t source_id = FWK_ID_MODULE_INIT(TEST_OTHER_MODULE_IDX);
    fwk_id_t api_id = FWK_ID_API_INIT(
        TEST_MODULE_IDX, MOD_SCMI_PERF_QOS_DOMAIN_API_IDX_DISCOVERY);

    status = qos_domain_process_bind_request(
        source_id, test_module_id(), api_id, &api);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_PTR(&qos_domain_discovery_api, api);
}

void test_qos_domain_bind_request_configuration_api(void)
{
    int status;
    const void *api = NULL;
    fwk_id_t source_id = FWK_ID_MODULE_INIT(TEST_OTHER_MODULE_IDX);
    fwk_id_t api_id = FWK_ID_API_INIT(
        TEST_MODULE_IDX, MOD_SCMI_PERF_QOS_DOMAIN_API_IDX_CONFIGURATION);

    status = qos_domain_process_bind_request(
        source_id, test_module_id(), api_id, &api);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_PTR(&qos_domain_configuration_api, api);
}

void test_qos_domain_bind_request_unknown_api(void)
{
    int status;
    const void *api = NULL;
    fwk_id_t source_id = FWK_ID_MODULE_INIT(TEST_OTHER_MODULE_IDX);
    fwk_id_t api_id = FWK_ID_API_INIT(
        TEST_MODULE_IDX, MOD_SCMI_PERF_QOS_DOMAIN_API_IDX_COUNT);

    status = qos_domain_process_bind_request(
        source_id, test_module_id(), api_id, &api);

    TEST_ASSERT_EQUAL(FWK_E_SUPPORT, status);
}

void test_qos_domain_bind_request_element_target(void)
{
    int status;
    const void *api = NULL;
    fwk_id_t source_id = FWK_ID_MODULE_INIT(TEST_OTHER_MODULE_IDX);
    fwk_id_t api_id = FWK_ID_API_INIT(
        TEST_MODULE_IDX, MOD_SCMI_PERF_QOS_DOMAIN_API_IDX_DISCOVERY);

    status = qos_domain_process_bind_request(
        source_id, test_domain_id(0), api_id, &api);

    TEST_ASSERT_EQUAL(FWK_E_SUPPORT, status);
}

void test_qos_domain_bind_request_null_output(void)
{
    int status;
    fwk_id_t source_id = FWK_ID_MODULE_INIT(TEST_OTHER_MODULE_IDX);
    fwk_id_t api_id = FWK_ID_API_INIT(
        TEST_MODULE_IDX, MOD_SCMI_PERF_QOS_DOMAIN_API_IDX_DISCOVERY);

    status = qos_domain_process_bind_request(
        source_id, test_module_id(), api_id, NULL);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_qos_domain_public_module_descriptor(void)
{
    TEST_ASSERT_EQUAL(
        FWK_MODULE_TYPE_SERVICE, module_scmi_perf_qos_domain.type);
    TEST_ASSERT_EQUAL_UINT32(
        MOD_SCMI_PERF_QOS_DOMAIN_API_IDX_COUNT,
        module_scmi_perf_qos_domain.api_count);
    TEST_ASSERT_EQUAL_PTR(qos_domain_init, module_scmi_perf_qos_domain.init);
    TEST_ASSERT_EQUAL_PTR(
        qos_domain_element_init, module_scmi_perf_qos_domain.element_init);
    TEST_ASSERT_EQUAL_PTR(qos_domain_bind, module_scmi_perf_qos_domain.bind);
    TEST_ASSERT_EQUAL_PTR(
        qos_domain_process_bind_request,
        module_scmi_perf_qos_domain.process_bind_request);
    TEST_ASSERT_EQUAL_UINT32(0U, module_scmi_perf_qos_domain.event_count);
    TEST_ASSERT_NULL(module_scmi_perf_qos_domain.process_event);
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_qos_domain_decode_config_flags);
    RUN_TEST(test_qos_domain_decode_config_flags_invalid);
    RUN_TEST(test_qos_domain_set_config_operations);
    RUN_TEST(test_qos_domain_async_config_is_validated_only);
    RUN_TEST(test_qos_domain_async_config_queue_failure);
    RUN_TEST(test_qos_domain_async_config_unsupported);
    RUN_TEST(test_qos_domain_platform_reset_async_requires_all_targets);
    RUN_TEST(test_qos_domain_platform_reset_async_all_targets);
    RUN_TEST(test_qos_domain_platform_reset_capability_absent);
    RUN_TEST(test_qos_domain_execute_config);

    RUN_TEST(test_qos_domain_init_null_config);
    RUN_TEST(test_qos_domain_init_agent_count_above_max);
    RUN_TEST(test_qos_domain_init_allocation_failure);
    RUN_TEST(test_qos_domain_init_success);

    RUN_TEST(test_qos_domain_element_init_null_config);
    RUN_TEST(test_qos_domain_element_init_index_equal_count);
    RUN_TEST(test_qos_domain_element_init_capabilities_null);
    RUN_TEST(test_qos_domain_element_init_defaults_null);
    RUN_TEST(test_qos_domain_element_init_capability_count_above_max);
    RUN_TEST(test_qos_domain_element_init_topology_only);
    RUN_TEST(test_qos_domain_element_init_default_below_minimum);
    RUN_TEST(test_qos_domain_element_init_default_above_maximum);
    RUN_TEST(test_qos_domain_element_init_defaults_at_boundaries);
    RUN_TEST(test_qos_domain_element_init_all_agents_receive_defaults);
    RUN_TEST(test_qos_domain_element_init_domain_specific_defaults);

    RUN_TEST(test_qos_domain_bind_valid_parent_relationship);
    RUN_TEST(test_qos_domain_bind_root_domain);
    RUN_TEST(test_qos_domain_bind_invalid_parent);
    RUN_TEST(test_qos_domain_bind_element_call_is_ignored);
    RUN_TEST(test_qos_domain_bind_nonzero_round_is_ignored);

    RUN_TEST(test_qos_domain_get_parent_child);
    RUN_TEST(test_qos_domain_get_parent_root);
    RUN_TEST(test_qos_domain_get_parent_null_output);
    RUN_TEST(test_qos_domain_get_attributes);
    RUN_TEST(test_qos_domain_get_attributes_null_output);
    RUN_TEST(test_qos_domain_get_attributes_no_domain);
    RUN_TEST(test_qos_domain_get_capability_attributes);
    RUN_TEST(test_qos_domain_get_capability_attributes_unknown);
    RUN_TEST(test_qos_domain_get_capability_attributes_malformed);
    RUN_TEST(test_qos_domain_get_capability_by_idx);
    RUN_TEST(test_qos_domain_get_capability_by_idx_equal_count);
    RUN_TEST(test_qos_domain_get_capability_subtypes);
    RUN_TEST(test_qos_domain_get_capability_subtypes_malformed);
    RUN_TEST(test_qos_domain_get_capability_subtypes_unsupported);
    RUN_TEST(test_qos_domain_get_capability_subtypes_without_subtype);

    RUN_TEST(test_qos_domain_get_config_returns_default);
    RUN_TEST(test_qos_domain_set_get_config);
    RUN_TEST(test_qos_domain_set_config_at_boundaries);
    RUN_TEST(test_qos_domain_set_config_below_minimum);
    RUN_TEST(test_qos_domain_set_config_above_maximum);
    RUN_TEST(test_qos_domain_set_failure_preserves_old_value);
    RUN_TEST(test_qos_domain_rejects_edp_above_maximum);
    RUN_TEST(test_qos_domain_set_config_invalid_agent);
    RUN_TEST(test_qos_domain_set_config_reserved_type_bits);
    RUN_TEST(test_qos_domain_set_config_reserved_subtype_bits);
    RUN_TEST(test_qos_domain_set_config_requires_one_type);
    RUN_TEST(test_qos_domain_set_config_allows_at_most_one_subtype);
    RUN_TEST(test_qos_domain_get_config_invalid_agent);
    RUN_TEST(test_qos_domain_set_config_unknown_capability);
    RUN_TEST(test_qos_domain_get_config_unknown_capability);
    RUN_TEST(test_qos_domain_get_config_malformed_capability);
    RUN_TEST(test_qos_domain_get_config_null_output);
    RUN_TEST(test_qos_domain_per_agent_isolation);
    RUN_TEST(test_qos_domain_per_domain_isolation);
    RUN_TEST(test_qos_domain_per_capability_isolation);
    RUN_TEST(test_qos_domain_reset_domain_isolated);
    RUN_TEST(test_qos_domain_reset_siblings);
    RUN_TEST(test_qos_domain_reset_siblings_rejects_unsupported_target);
    RUN_TEST(test_qos_domain_reset_sibling_without_parent);
    RUN_TEST(test_qos_domain_rejects_foreign_module_element);
    RUN_TEST(test_qos_domain_reset_platform);
    RUN_TEST(test_qos_domain_reset_validation);
    RUN_TEST(test_qos_power_request_admitted_with_available_budget);
    RUN_TEST(test_qos_power_policy_prefers_edp_then_reclaimable_power);
    RUN_TEST(test_qos_power_request_combines_reclaim_and_orders_victims);
    RUN_TEST(test_qos_power_request_selects_lower_priority_victim);
    RUN_TEST(test_qos_power_request_denied_when_reclaim_is_insufficient);
    RUN_TEST(test_qos_domain_bind_request_discovery_api);
    RUN_TEST(test_qos_domain_bind_request_configuration_api);
    RUN_TEST(test_qos_domain_bind_request_unknown_api);
    RUN_TEST(test_qos_domain_bind_request_element_target);
    RUN_TEST(test_qos_domain_bind_request_null_output);
    RUN_TEST(test_qos_domain_public_module_descriptor);

    return UNITY_END();
}
