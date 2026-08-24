/*
 * Arm SCP/MCP Software
 * Copyright (c) 2022-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "scp_unity.h"
#include "unity.h"

#include <internal/scmi_perf.h>

#ifdef TEST_ON_TARGET
#    include <fwk_id.h>
#    include <fwk_module.h>
#else
#    include <Mockfwk_id.h>
#    include <Mockfwk_mm.h>
#    include <Mockfwk_module.h>
#    include <internal/Mockfwk_core_internal.h>
#endif

#include <Mockmod_scmi_perf_protocol_ops_extra.h>
#include <config_scmi_perf.h>

#include <mod_dvfs.h>
#include <mod_scmi_perf.h>
#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
#    include <mod_scmi_perf_qos_domain.h>
#endif

#include <fwk_element.h>
#include <fwk_macros.h>

#include <string.h>

#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
#    include <scmi_perf_fastchannels.c>
#endif

#include UNIT_TEST_SRC

#ifdef BUILD_HAS_SCMI_PERF_PROTOCOL_OPS
#    include <scmi_perf_protocol_ops.c>
#endif

static int return_status;
static uint32_t expected_range_min;
static uint32_t expected_range_max;
static uint32_t expected_level;
static uint32_t expected_sustained_perf_level;
static bool expected_level_indexing;
static unsigned int test_agent_id_value;
static size_t level_id_return_values[8];
static size_t level_id_return_count;

static struct mod_scmi_perf_ctx scmi_perf_ctx;
static struct scmi_perf_domain_ctx
    domain_ctx_table[SCMI_PERF_ELEMENT_IDX_COUNT];
static struct perf_operations perf_ops_table[SCMI_PERF_ELEMENT_IDX_COUNT];

struct mod_scmi_to_protocol_api *to_protocol_api = NULL;

#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
static unsigned int test_delayed_response_count;
static fwk_id_t test_delayed_response_service_id;
static int32_t test_delayed_response_scmi_status;
static uint32_t test_delayed_response_domain_id;
static uint32_t test_delayed_response_capability;
static uint32_t test_delayed_response_flags;
static uint32_t test_delayed_response_qos_value;
static int test_delayed_response_status;

static int test_delayed_response(
    fwk_id_t service_id,
    const void *payload,
    size_t size)
{
    const struct scmi_perf_qos_config_complete_p2a {
        int32_t status;
        uint32_t domain_id;
        uint32_t capability;
        uint32_t flags;
        uint32_t qos_value;
    } *response = payload;

    TEST_ASSERT_EQUAL_UINT32(sizeof(*response), size);
    test_delayed_response_count++;
    test_delayed_response_service_id = service_id;
    test_delayed_response_scmi_status = response->status;
    test_delayed_response_domain_id = response->domain_id;
    test_delayed_response_capability = response->capability;
    test_delayed_response_flags = response->flags;
    test_delayed_response_qos_value = response->qos_value;

    return test_delayed_response_status;
}
#endif

struct mod_scmi_from_protocol_api from_protocol_api = {
    .get_agent_count = mod_scmi_from_protocol_api_get_agent_count,
    .get_agent_id = mod_scmi_from_protocol_api_get_agent_id,
    .get_agent_type = mod_scmi_from_protocol_api_get_agent_type,
    .get_max_payload_size = mod_scmi_from_protocol_api_get_max_payload_size,
    .write_payload = mod_scmi_from_protocol_api_write_payload,
    .respond = mod_scmi_from_protocol_api_respond,
    .scmi_message_validation = mod_scmi_from_protocol_api_scmi_frame_validation,
    .notify = mod_scmi_from_protocol_api_notify,
#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
    .delayed_response = test_delayed_response,
#endif
};

static const struct mod_dvfs_domain_api dvfs_domain_api = {
    .get_current_opp = mod_dvfs_domain_api_get_current_opp,
    .get_sustained_opp = mod_dvfs_domain_api_get_sustained_opp,
    .get_nth_opp = mod_dvfs_domain_api_get_nth_opp,
    .get_level_id = mod_dvfs_domain_api_get_level_id,
    .get_opp_count = mod_dvfs_domain_api_get_opp_count,
    .get_latency = mod_dvfs_domain_api_get_latency,
    .set_level = mod_dvfs_domain_api_set_level,
};

#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN

#    define TEST_QOS_CAPABILITY_COUNT 3U

enum test_qos_config_operation {
    TEST_QOS_CONFIG_SET,
    TEST_QOS_CONFIG_RESET_DOMAIN,
    TEST_QOS_CONFIG_RESET_SIBLING,
    TEST_QOS_CONFIG_RESET_PLATFORM,
};

static struct mod_qos_domain_capability
    test_qos_capabilities[TEST_QOS_CAPABILITY_COUNT];

static size_t test_qos_capability_count;
static int32_t expected_qos_status;
static uint32_t expected_qos_subtypes;
static uint32_t test_qos_subtypes;
static int test_qos_get_capability_subtypes_status;
static struct mod_qos_domain_attributes test_qos_domain_attributes;
static int test_qos_get_attributes_status;
static unsigned int test_qos_get_attributes_call_count;
static int test_qos_get_parent_id_status;
static fwk_id_t test_qos_parent_id;
static enum test_qos_config_operation test_qos_config_operation;

static uint32_t expected_qos_attribute_1;
static uint32_t expected_qos_capability;
static const char *expected_qos_name;
static int test_qos_get_capability_attributes_status;
static uint32_t expected_qos_value;
static uint32_t test_qos_value;
static int test_qos_get_config_status;
static int test_qos_set_config_status;
static int test_qos_set_config_api_status;
static unsigned int test_qos_set_config_api_call_count;
static unsigned int test_qos_set_config_call_count;
static fwk_id_t test_qos_set_domain_id;
static unsigned int test_qos_set_agent_id;
static uint32_t test_qos_set_capability;
static uint32_t test_qos_set_value;
static int test_qos_reset_config_status;
static unsigned int test_qos_reset_config_call_count;
static fwk_id_t test_qos_reset_domain_id;
static unsigned int test_qos_reset_agent_id;
static uint32_t test_qos_reset_capability;
static enum test_qos_config_operation test_qos_reset_scope;
static struct fwk_event test_qos_request_event;

static int test_qos_get_capability_by_idx(
    fwk_id_t domain_id,
    size_t capability_idx,
    struct mod_qos_domain_capability *capability_config)
{
    (void)domain_id;

    if (capability_config == NULL) {
        return FWK_E_PARAM;
    }

    if (capability_idx >= test_qos_capability_count) {
        return FWK_E_RANGE;
    }

    *capability_config = test_qos_capabilities[capability_idx];

    return FWK_SUCCESS;
}

static int test_qos_get_attributes(
    fwk_id_t domain_id,
    struct mod_qos_domain_attributes *attributes)
{
    (void)domain_id;

    test_qos_get_attributes_call_count++;

    if (attributes == NULL) {
        return FWK_E_PARAM;
    }

    if (test_qos_get_attributes_status != FWK_SUCCESS) {
        return test_qos_get_attributes_status;
    }

    *attributes = test_qos_domain_attributes;

    return FWK_SUCCESS;
}

static int test_qos_get_parent_id(fwk_id_t domain_id, fwk_id_t *parent_id)
{
    (void)domain_id;

    if (test_qos_get_parent_id_status == FWK_SUCCESS) {
        *parent_id = test_qos_parent_id;
    }

    return test_qos_get_parent_id_status;
}

static int test_qos_get_capability_attributes(
    fwk_id_t domain_id,
    uint32_t capability,
    struct mod_qos_domain_capability *capability_config)
{
    (void)domain_id;

    if (capability_config == NULL) {
        return FWK_E_PARAM;
    }

    TEST_ASSERT_EQUAL_UINT32(expected_qos_capability, capability);

    if (test_qos_get_capability_attributes_status != FWK_SUCCESS) {
        return test_qos_get_capability_attributes_status;
    }

    *capability_config = test_qos_capabilities[0];

    return FWK_SUCCESS;
}

static int test_qos_get_capability_subtypes(
    fwk_id_t domain_id,
    uint32_t capability_type,
    uint32_t *capability_subtypes)
{
    (void)domain_id;
    (void)capability_type;

    if (capability_subtypes == NULL) {
        return FWK_E_PARAM;
    }

    if (test_qos_get_capability_subtypes_status != FWK_SUCCESS) {
        return test_qos_get_capability_subtypes_status;
    }

    *capability_subtypes = test_qos_subtypes;

    return FWK_SUCCESS;
}

static int test_qos_get_config(
    fwk_id_t domain_id,
    unsigned int agent_id,
    uint32_t capability,
    uint32_t *qos_value)
{
    (void)domain_id;
    (void)agent_id;
    (void)capability;

    if (qos_value == NULL) {
        return FWK_E_PARAM;
    }

    if (test_qos_get_config_status != FWK_SUCCESS) {
        return test_qos_get_config_status;
    }

    *qos_value = test_qos_value;

    return FWK_SUCCESS;
}

static int test_qos_set_backend(
    fwk_id_t domain_id,
    unsigned int agent_id,
    uint32_t capability,
    uint32_t qos_value)
{
    test_qos_set_config_call_count++;
    test_qos_set_domain_id = domain_id;
    test_qos_set_agent_id = agent_id;
    test_qos_set_capability = capability;
    test_qos_set_value = qos_value;

    return test_qos_set_config_status;
}

static int test_qos_reset_config(
    fwk_id_t domain_id,
    unsigned int agent_id,
    uint32_t capability,
    enum test_qos_config_operation scope)
{
    test_qos_reset_config_call_count++;
    test_qos_reset_domain_id = domain_id;
    test_qos_reset_agent_id = agent_id;
    test_qos_reset_capability = capability;
    test_qos_reset_scope = scope;

    return test_qos_reset_config_status;
}

static int test_qos_set_config(
    fwk_id_t domain_id,
    unsigned int agent_id,
    uint32_t capability,
    uint32_t qos_value,
    uint32_t flags,
    const struct fwk_event *request_event)
{
    test_qos_set_config_api_call_count++;

    if (test_qos_set_config_api_status != FWK_SUCCESS) {
        return test_qos_set_config_api_status;
    }

    if ((flags & SCMI_PERF_QOS_CONFIG_ASYNC_FLAG) != 0U) {
        TEST_ASSERT_NOT_NULL(request_event);
        test_qos_request_event = *request_event;
        test_qos_set_domain_id = domain_id;
        test_qos_set_agent_id = agent_id;
        test_qos_set_capability = capability;
        test_qos_set_value = qos_value;
        return FWK_SUCCESS;
    }

    if (test_qos_config_operation == TEST_QOS_CONFIG_SET) {
        return test_qos_set_backend(domain_id, agent_id, capability, qos_value);
    }

    return test_qos_reset_config(
        domain_id, agent_id, capability, test_qos_config_operation);
}

static int test_qos_execute_config(struct mod_qos_domain_config_result *result)
{
    *result = (struct mod_qos_domain_config_result){
        .capability = test_qos_set_capability,
        .qos_value = test_qos_set_value,
        .operation =
            (enum mod_qos_domain_config_operation)test_qos_config_operation,
    };

    if (result->operation == MOD_QOS_DOMAIN_CONFIG_SET) {
        return test_qos_set_backend(
            test_qos_set_domain_id,
            test_qos_set_agent_id,
            test_qos_set_capability,
            test_qos_set_value);
    }

    return test_qos_reset_config(
        test_qos_set_domain_id,
        test_qos_set_agent_id,
        test_qos_set_capability,
        test_qos_config_operation);
}

static const struct mod_qos_domain_discovery_api test_qos_discovery_api = {
    .get_parent_id = test_qos_get_parent_id,
    .get_attributes = test_qos_get_attributes,
    .get_capability_by_idx = test_qos_get_capability_by_idx,
    .get_capability_attributes = test_qos_get_capability_attributes,
    .get_capability_subtypes = test_qos_get_capability_subtypes,
};

static const struct mod_qos_domain_configuration_api
    test_qos_configuration_api = {
        .set_config = test_qos_set_config,
        .execute_config = test_qos_execute_config,
        .get_config = test_qos_get_config,
    };

#endif

char *name = "Test Name";
char *extended_name = "Test Domain Name Greater Than Sixteen Bytes";

void setUp(void)
{
    size_t i;

    scmi_perf_ctx.scmi_api = &from_protocol_api;

    perf_prot_ctx.scmi_perf_ctx = &scmi_perf_ctx;
    to_protocol_api = &scmi_perf_mod_scmi_to_protocol_api;

    scmi_perf_ctx.config = config_scmi_perf.data;
    scmi_perf_ctx.domain_count = scmi_perf_ctx.config->perf_doms_count;
    scmi_perf_ctx.domain_ctx_table = domain_ctx_table;
    perf_prot_ctx.perf_ops_table = perf_ops_table;

    memset(domain_ctx_table, 0, sizeof(domain_ctx_table));
    memset(perf_ops_table, 0, sizeof(perf_ops_table));
    test_agent_id_value = TEST_SCMI_AGENT_IDX_0;
    level_id_return_count = 0U;

#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
    test_delayed_response_count = 0U;
    test_delayed_response_service_id = FWK_ID_NONE;
    test_delayed_response_scmi_status = SCMI_GENERIC_ERROR;
    test_delayed_response_domain_id = 0U;
    test_delayed_response_capability = 0U;
    test_delayed_response_flags = 0U;
    test_delayed_response_qos_value = 0U;
    test_delayed_response_status = FWK_SUCCESS;
    scmi_perf_ctx.qos_domain_discovery_api = NULL;
    scmi_perf_ctx.qos_domain_configuration_api = NULL;
    memset(test_qos_capabilities, 0, sizeof(test_qos_capabilities));
    test_qos_capability_count = 0U;
    expected_qos_status = (int32_t)SCMI_SUCCESS;
    expected_qos_subtypes = 0U;
    test_qos_subtypes = 0U;
    test_qos_get_capability_subtypes_status = FWK_SUCCESS;
    test_qos_domain_attributes = (struct mod_qos_domain_attributes){
        .async_qos_config_support = true,
    };
    test_qos_get_attributes_status = FWK_SUCCESS;
    test_qos_get_attributes_call_count = 0U;
    test_qos_get_parent_id_status = FWK_E_SUPPORT;
    test_qos_parent_id = FWK_ID_NONE;
    test_qos_config_operation = TEST_QOS_CONFIG_SET;
    expected_qos_attribute_1 = 0U;
    expected_qos_capability = 0U;
    expected_qos_name = NULL;
    test_qos_get_capability_attributes_status = FWK_SUCCESS;
    expected_qos_value = 0U;
    test_qos_value = 0U;
    test_qos_get_config_status = FWK_SUCCESS;
    test_qos_set_config_status = FWK_SUCCESS;
    test_qos_set_config_api_status = FWK_SUCCESS;
    test_qos_set_config_api_call_count = 0U;
    test_qos_set_config_call_count = 0U;
    test_qos_set_domain_id = FWK_ID_NONE;
    test_qos_set_agent_id = 0U;
    test_qos_set_capability = 0U;
    test_qos_set_value = 0U;
    test_qos_reset_config_status = FWK_SUCCESS;
    test_qos_reset_config_call_count = 0U;
    test_qos_reset_domain_id = FWK_ID_NONE;
    test_qos_reset_agent_id = 0U;
    test_qos_reset_capability = 0U;
    test_qos_reset_scope = TEST_QOS_CONFIG_RESET_DOMAIN;
    test_qos_request_event = (struct fwk_event){ 0 };
#endif

    for (i = 0; i < FWK_ARRAY_SIZE(perf_ops_table); i++) {
        perf_ops_table[i].service_id = FWK_ID_NONE;
    }
    for (i = 0; i < FWK_ARRAY_SIZE(perf_prot_ctx.agent_version); i++) {
        perf_prot_ctx.agent_version[i] = SCMI_PROTOCOL_VERSION_PERF_V4;
    }

#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
    perf_fch_ctx.perf_ctx = &scmi_perf_ctx;
#endif

    scmi_perf_ctx.dvfs_api = &dvfs_domain_api;
}

void tearDown(void)
{
}

static void expect_test_agent_id(void)
{
    test_agent_id_value = TEST_SCMI_AGENT_IDX_0;

    mod_scmi_from_protocol_api_get_agent_id_ExpectAnyArgsAndReturn(FWK_SUCCESS);
    mod_scmi_from_protocol_api_get_agent_id_ReturnThruPtr_agent_id(
        &test_agent_id_value);
}

#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
static void expect_unauthorized_qos_agent_id(void)
{
    test_agent_id_value = TEST_SCMI_AGENT_IDX_1;

    mod_scmi_from_protocol_api_get_agent_id_ExpectAnyArgsAndReturn(FWK_SUCCESS);
    mod_scmi_from_protocol_api_get_agent_id_ReturnThruPtr_agent_id(
        &test_agent_id_value);
}
#endif

static void expect_level_id(fwk_id_t domain_id, uint32_t level, size_t level_id)
{
    size_t *return_value;

    TEST_ASSERT_TRUE(
        level_id_return_count < FWK_ARRAY_SIZE(level_id_return_values));

    return_value = &level_id_return_values[level_id_return_count++];
    *return_value = level_id;

    mod_dvfs_domain_api_get_level_id_ExpectAndReturn(
        domain_id, level, NULL, FWK_SUCCESS);
    mod_dvfs_domain_api_get_level_id_IgnoreArg_level_id();
    mod_dvfs_domain_api_get_level_id_ReturnThruPtr_level_id(return_value);
}

int version_handler_respond_callback(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int NumCalls)
{
    struct scmi_protocol_version_p2a *return_values;
    return_values = (struct scmi_protocol_version_p2a *)payload;

    TEST_ASSERT_EQUAL((int32_t)SCMI_SUCCESS, return_values->status);
    TEST_ASSERT_EQUAL(SCMI_PROTOCOL_VERSION_PERF_V4_1, return_values->version);

    return FWK_SUCCESS;
}

int version_handler_respond_callback_fail(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int NumCalls)
{
    struct scmi_protocol_version_p2a *return_values;
    return_values = (struct scmi_protocol_version_p2a *)payload;

    TEST_ASSERT_EQUAL(size, sizeof(int32_t));
    TEST_ASSERT_EQUAL(return_status, return_values->status);

    return FWK_SUCCESS;
}

void utest_scmi_perf_process_bind_request_protocol_api(void)
{
    int status;
    fwk_id_t source_id, target_id, api_id;
    struct mod_scmi_to_protocol_api *api;

    source_id = fwk_module_id_scmi;
    target_id = fwk_module_id_scmi_perf;
    api_id = FWK_ID_API(FWK_MODULE_IDX_SCMI_PERF, MOD_SCMI_PERF_PROTOCOL_API);

    fwk_id_get_api_idx_ExpectAnyArgsAndReturn(MOD_SCMI_PERF_PROTOCOL_API);
    status = scmi_perf_process_bind_request(
        source_id, target_id, api_id, (const void **)&api);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(&scmi_perf_mod_scmi_to_protocol_api, api);
}

void utest_scmi_perf_protocol_version_handler(void)
{
    int status;
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);

    uint32_t payload = 0;

    /*
     * Whenever the mocked function mod_scmi_from_protocol_api_respond is
     * encountered, the function version_handler_respond_callback will be called
     */
    mod_scmi_from_protocol_api_respond_Stub(version_handler_respond_callback);
    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    status = to_protocol_api->message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PROTOCOL_VERSION],
        MOD_SCMI_PROTOCOL_VERSION);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

/*
 * Test that the scmi_perf_protocol_attributes_handler function returns the
 * correct attributes associated with this protocol.
 */
int attributes_handler_respond_callback(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int NumCalls)
{
    struct scmi_perf_protocol_attributes_p2a *return_values;
    return_values = (struct scmi_perf_protocol_attributes_p2a *)payload;

    TEST_ASSERT_EQUAL((int32_t)SCMI_SUCCESS, return_values->status);
    TEST_ASSERT_EQUAL(
        SCMI_PERF_PROTOCOL_ATTRIBUTES(
            SCMI_PERF_POWER_CONSUMPTION_UNIT_MILLIWATT,
            scmi_perf_ctx.domain_count),
        return_values->attributes);
    TEST_ASSERT_EQUAL(0, return_values->statistics_len);

    return FWK_SUCCESS;
}

void utest_scmi_perf_protocol_attributes_handler(void)
{
    int status;
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);
    struct scmi_protocol_attributes_p2a payload = {};

    expect_test_agent_id();
    mod_scmi_from_protocol_api_respond_Stub(
        attributes_handler_respond_callback);
    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    status = to_protocol_api->message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PROTOCOL_ATTRIBUTES],
        MOD_SCMI_PROTOCOL_ATTRIBUTES);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

/* Test the message_attributes_handler function with a valid message_id */
int message_attributes_handler_valid_param_respond_callback(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int NumCalls)
{
    struct scmi_protocol_message_attributes_p2a *return_values;
    return_values = (struct scmi_protocol_message_attributes_p2a *)payload;

    TEST_ASSERT_EQUAL((int32_t)SCMI_SUCCESS, return_values->status);

#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
    TEST_ASSERT_EQUAL(1, return_values->attributes);
#else
    TEST_ASSERT_EQUAL(0, return_values->attributes);
#endif

    return FWK_SUCCESS;
}

void utest_scmi_perf_protocol_message_attributes_handler_valid_param(void)
{
    int status;
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);

    struct scmi_protocol_message_attributes_a2p payload = {
        .message_id = MOD_SCMI_PERF_LIMITS_GET,
    };

    mod_scmi_from_protocol_api_respond_Stub(
        message_attributes_handler_valid_param_respond_callback);
    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    status = to_protocol_api->message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PROTOCOL_MESSAGE_ATTRIBUTES],
        MOD_SCMI_PROTOCOL_MESSAGE_ATTRIBUTES);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

/* Test the message_attributes_handler function with an invalid message_id */
int message_attributes_handler_invalid_param_respond_callback(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int NumCalls)
{
    struct scmi_protocol_message_attributes_p2a *return_values;
    return_values = (struct scmi_protocol_message_attributes_p2a *)payload;

    TEST_ASSERT_EQUAL((int32_t)SCMI_NOT_FOUND, return_values->status);

    return FWK_SUCCESS;
}

void utest_scmi_perf_protocol_message_attributes_handler_invalid_param(void)
{
    int status;
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);

    struct scmi_protocol_message_attributes_a2p payload = {
        .message_id = FWK_ARRAY_SIZE(handler_table),
    };

    mod_scmi_from_protocol_api_respond_Stub(
        message_attributes_handler_invalid_param_respond_callback);
    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    status = to_protocol_api->message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PROTOCOL_MESSAGE_ATTRIBUTES],
        MOD_SCMI_PROTOCOL_MESSAGE_ATTRIBUTES);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

/* Test the domain_attributes_handler function with a valid domain_id */
int domain_attributes_handler_valid_param_respond_callback(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int NumCalls)
{
    struct scmi_perf_domain_attributes_p2a *return_values;
    return_values = (struct scmi_perf_domain_attributes_p2a *)payload;

    TEST_ASSERT_EQUAL(sizeof(*return_values), size);
    TEST_ASSERT_EQUAL((int32_t)SCMI_SUCCESS, return_values->status);

    bool notifications = false;
    bool fast_channels = false;

#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
    fast_channels = true;
#endif

    uint32_t permissions = ((uint32_t)MOD_SCMI_PERF_PERMS_SET_LIMITS) |
        ((uint32_t)MOD_SCMI_PERF_PERMS_SET_LEVEL);

    uint32_t expected_attributes = SCMI_PERF_DOMAIN_ATTRIBUTES(
        (uint32_t)notifications,
        (uint32_t)notifications,
        ((permissions & (uint32_t)MOD_SCMI_PERF_PERMS_SET_LEVEL) !=
         (uint32_t)0) ?
            1U :
            0U,
        ((permissions & (uint32_t)MOD_SCMI_PERF_PERMS_SET_LIMITS) !=
         (uint32_t)0) ?
            1U :
            0U,
        (uint32_t)fast_channels,
        0U,
        0U,
        0U,
        0U,
        0U,
        0U);

    TEST_ASSERT_EQUAL(expected_attributes, return_values->attributes);

    TEST_ASSERT_EQUAL(0, return_values->rate_limit);

    struct mod_dvfs_opp expected_opp_values = test_dvfs_config.opps[0];

    TEST_ASSERT_EQUAL(
        expected_opp_values.frequency, return_values->sustained_freq);
    TEST_ASSERT_EQUAL(
        expected_opp_values.level, return_values->sustained_perf_level);

    TEST_ASSERT_EQUAL_STRING(name, (char *)return_values->name);

    return FWK_SUCCESS;
}

void utest_scmi_perf_domain_attributes_handler_valid_param(void)
{
    int status;

    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);

    struct scmi_perf_domain_attributes_a2p payload = {
        .domain_id = 0,
    };

    unsigned int agent_id = TEST_SCMI_AGENT_IDX_0;

    mod_scmi_from_protocol_api_get_agent_id_ExpectAnyArgsAndReturn(FWK_SUCCESS);
    mod_scmi_from_protocol_api_get_agent_id_ReturnThruPtr_agent_id(&agent_id);

    struct mod_dvfs_opp test_opp_values = test_dvfs_config.opps[0];

    mod_dvfs_domain_api_get_sustained_opp_ExpectAnyArgsAndReturn(FWK_SUCCESS);
    mod_dvfs_domain_api_get_sustained_opp_ReturnThruPtr_opp(&test_opp_values);

    fwk_module_get_element_name_ExpectAnyArgsAndReturn(name);
    fwk_id_build_element_id_ExpectAnyArgsAndReturn(
        FWK_ID_ELEMENT(FWK_MODULE_IDX_SCMI_PERF, payload.domain_id));
    fwk_id_get_element_idx_ExpectAnyArgsAndReturn(0);

    mod_scmi_from_protocol_api_respond_Stub(
        domain_attributes_handler_valid_param_respond_callback);
    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    status = to_protocol_api->message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PERF_DOMAIN_ATTRIBUTES],
        MOD_SCMI_PERF_DOMAIN_ATTRIBUTES);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
static int domain_attributes_handler_async_qos_respond_callback(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int num_calls)
{
    const struct scmi_perf_domain_attributes_v4_1_p2a *return_values = payload;
    bool async_qos_config;

    (void)service_id;
    (void)num_calls;

    TEST_ASSERT_EQUAL(
        sizeof(struct scmi_perf_domain_attributes_v4_1_p2a), size);
    TEST_ASSERT_EQUAL((int32_t)SCMI_SUCCESS, return_values->common.status);

    async_qos_config =
        (return_values->common.attributes &
         SCMI_PERF_DOMAIN_ATTRIBUTES_ASYNC_QOS_CONFIG_MASK) != 0U;
    TEST_ASSERT_EQUAL(
        test_qos_domain_attributes.async_qos_config_support, async_qos_config);
    TEST_ASSERT_EQUAL_UINT32(
        test_qos_domain_attributes.guaranteed_perf_level,
        return_values->guaranteed_perf_level);
    TEST_ASSERT_EQUAL_HEX32(
        test_qos_domain_attributes.qos_capability_types,
        return_values->qos_capability_types);
    TEST_ASSERT_EQUAL_UINT32(UINT32_MAX, return_values->qos_parent_id);

    return FWK_SUCCESS;
}

static int domain_attributes_handler_error_respond_callback(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int num_calls)
{
    const struct scmi_perf_domain_attributes_p2a *return_values = payload;

    (void)service_id;
    (void)num_calls;

    TEST_ASSERT_EQUAL(sizeof(return_values->status), size);
    TEST_ASSERT_EQUAL((int32_t)SCMI_GENERIC_ERROR, return_values->status);

    return FWK_SUCCESS;
}

static void run_domain_attributes_async_qos_test(bool async_qos_config_support)
{
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);
    struct scmi_perf_domain_attributes_a2p payload = {
        .domain_id = SCMI_PERF_ELEMENT_IDX_0,
    };
    struct mod_dvfs_opp test_opp_values = test_dvfs_config.opps[0];

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;
    scmi_perf_ctx.qos_domain_discovery_api = &test_qos_discovery_api;
    test_qos_domain_attributes.async_qos_config_support =
        async_qos_config_support;
    test_qos_domain_attributes.guaranteed_perf_level = 2000000000U;
    test_qos_domain_attributes.qos_capability_types = UINT32_C(0xF);

    expect_test_agent_id();
    fwk_id_is_type_ExpectAnyArgsAndReturn(true);
    mod_dvfs_domain_api_get_sustained_opp_ExpectAnyArgsAndReturn(FWK_SUCCESS);
    mod_dvfs_domain_api_get_sustained_opp_ReturnThruPtr_opp(&test_opp_values);
    fwk_module_get_element_name_ExpectAnyArgsAndReturn(name);
    fwk_id_build_element_id_ExpectAnyArgsAndReturn(
        FWK_ID_ELEMENT(FWK_MODULE_IDX_SCMI_PERF, payload.domain_id));
    fwk_id_get_element_idx_ExpectAnyArgsAndReturn(0);
    mod_scmi_from_protocol_api_respond_Stub(
        domain_attributes_handler_async_qos_respond_callback);
    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        to_protocol_api->message_handler(
            (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
            service_id,
            (const uint32_t *)&payload,
            payload_size_table[MOD_SCMI_PERF_DOMAIN_ATTRIBUTES],
            MOD_SCMI_PERF_DOMAIN_ATTRIBUTES));
    TEST_ASSERT_EQUAL_UINT32(1U, test_qos_get_attributes_call_count);
}

void utest_scmi_perf_domain_attributes_async_qos_supported(void)
{
    run_domain_attributes_async_qos_test(true);
}

void utest_scmi_perf_domain_attributes_async_qos_unsupported(void)
{
    run_domain_attributes_async_qos_test(false);
}

void utest_scmi_perf_domain_attributes_async_qos_missing_discovery_api(void)
{
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);
    struct scmi_perf_domain_attributes_a2p payload = {
        .domain_id = SCMI_PERF_ELEMENT_IDX_0,
    };

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    expect_test_agent_id();
    mod_scmi_from_protocol_api_respond_Stub(
        domain_attributes_handler_error_respond_callback);
    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        to_protocol_api->message_handler(
            (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
            service_id,
            (const uint32_t *)&payload,
            payload_size_table[MOD_SCMI_PERF_DOMAIN_ATTRIBUTES],
            MOD_SCMI_PERF_DOMAIN_ATTRIBUTES));
    TEST_ASSERT_EQUAL_UINT32(0U, test_qos_get_attributes_call_count);
}
#endif

int domain_attributes_handler_level_indexing_respond_callback(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int NumCalls)
{
    struct scmi_perf_domain_attributes_p2a *return_values;
    bool level_indexing;

    return_values = (struct scmi_perf_domain_attributes_p2a *)payload;
    level_indexing =
        (return_values->attributes &
         SCMI_PERF_DOMAIN_ATTRIBUTES_LEVEL_INDEXING_MODE_MASK) != 0U;

    TEST_ASSERT_EQUAL((int32_t)SCMI_SUCCESS, return_values->status);
    TEST_ASSERT_EQUAL(expected_level_indexing, level_indexing);
    TEST_ASSERT_EQUAL(
        expected_sustained_perf_level, return_values->sustained_perf_level);

    return FWK_SUCCESS;
}

void utest_scmi_perf_domain_attributes_handler_level_indexing_v4(void)
{
    int status;
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);
    fwk_id_t domain_id =
        FWK_ID_ELEMENT(FWK_MODULE_IDX_DVFS, SCMI_PERF_ELEMENT_IDX_0);
    struct scmi_perf_domain_attributes_a2p payload = {
        .domain_id = SCMI_PERF_ELEMENT_IDX_0,
    };
    struct mod_dvfs_opp test_opp_values = test_dvfs_config.opps[2];

    domain_ctx_table[payload.domain_id].level_indexing_enabled = true;
    expected_level_indexing = true;
    expected_sustained_perf_level = 2U;

    expect_test_agent_id();

    mod_dvfs_domain_api_get_sustained_opp_ExpectAnyArgsAndReturn(FWK_SUCCESS);
    mod_dvfs_domain_api_get_sustained_opp_ReturnThruPtr_opp(&test_opp_values);

    fwk_module_get_element_name_ExpectAnyArgsAndReturn(name);
    fwk_id_build_element_id_ExpectAnyArgsAndReturn(
        FWK_ID_ELEMENT(FWK_MODULE_IDX_SCMI_PERF, payload.domain_id));
    fwk_id_get_element_idx_ExpectAnyArgsAndReturn(0);

    expect_level_id(domain_id, test_opp_values.level, 2U);

    mod_scmi_from_protocol_api_respond_Stub(
        domain_attributes_handler_level_indexing_respond_callback);
    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    status = to_protocol_api->message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PERF_DOMAIN_ATTRIBUTES],
        MOD_SCMI_PERF_DOMAIN_ATTRIBUTES);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

void utest_scmi_perf_domain_attributes_handler_level_indexing_v3(void)
{
    int status;
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);
    struct scmi_perf_domain_attributes_a2p payload = {
        .domain_id = SCMI_PERF_ELEMENT_IDX_0,
    };
    struct mod_dvfs_opp test_opp_values = test_dvfs_config.opps[2];

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V3;
    domain_ctx_table[payload.domain_id].level_indexing_enabled = true;
    expected_level_indexing = false;
    expected_sustained_perf_level = test_opp_values.level;

    expect_test_agent_id();

    mod_dvfs_domain_api_get_sustained_opp_ExpectAnyArgsAndReturn(FWK_SUCCESS);
    mod_dvfs_domain_api_get_sustained_opp_ReturnThruPtr_opp(&test_opp_values);

    fwk_module_get_element_name_ExpectAnyArgsAndReturn(name);
    fwk_id_build_element_id_ExpectAnyArgsAndReturn(
        FWK_ID_ELEMENT(FWK_MODULE_IDX_SCMI_PERF, payload.domain_id));
    fwk_id_get_element_idx_ExpectAnyArgsAndReturn(0);

    mod_scmi_from_protocol_api_respond_Stub(
        domain_attributes_handler_level_indexing_respond_callback);
    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    status = to_protocol_api->message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PERF_DOMAIN_ATTRIBUTES],
        MOD_SCMI_PERF_DOMAIN_ATTRIBUTES);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

/* Test the domain_attributes_handler function with an invalid domain_id */
int domain_attributes_handler_invalid_param_respond_callback(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int NumCalls)
{
    struct scmi_perf_domain_attributes_p2a *return_values;
    return_values = (struct scmi_perf_domain_attributes_p2a *)payload;

    TEST_ASSERT_EQUAL((int32_t)SCMI_NOT_FOUND, return_values->status);

    return FWK_SUCCESS;
}

void utest_scmi_perf_domain_attributes_handler_invalid_param(void)
{
    int status;

    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);

    struct scmi_perf_domain_attributes_a2p payload = {
        .domain_id = scmi_perf_ctx.domain_count,
    };

    mod_scmi_from_protocol_api_respond_Stub(
        domain_attributes_handler_invalid_param_respond_callback);
    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    status = to_protocol_api->message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PERF_DOMAIN_ATTRIBUTES],
        MOD_SCMI_PERF_DOMAIN_ATTRIBUTES);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

/* Test the domain_name_get_handler function with a valid domain_id */
int domain_name_get_handler_valid_param_respond_callback(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int NumCalls)
{
    struct scmi_perf_domain_name_p2a *return_values;
    return_values = (struct scmi_perf_domain_name_p2a *)payload;

    TEST_ASSERT_EQUAL(sizeof(*return_values), size);
    TEST_ASSERT_EQUAL((int32_t)SCMI_SUCCESS, return_values->status);
    TEST_ASSERT_EQUAL(0U, return_values->flags);
    TEST_ASSERT_EQUAL_STRING(extended_name, return_values->domain_name);

    return FWK_SUCCESS;
}

void utest_scmi_perf_domain_name_get_handler_valid_param(void)
{
    int status;

    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);

    struct scmi_perf_domain_name_a2p payload = {
        .domain_id = 0,
    };

    expect_test_agent_id();

    fwk_module_get_element_name_ExpectAnyArgsAndReturn(extended_name);
    fwk_id_build_element_id_ExpectAnyArgsAndReturn(
        FWK_ID_ELEMENT(FWK_MODULE_IDX_SCMI_PERF, payload.domain_id));
    fwk_id_get_element_idx_ExpectAnyArgsAndReturn(0);

    mod_scmi_from_protocol_api_respond_Stub(
        domain_name_get_handler_valid_param_respond_callback);
    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    status = to_protocol_api->message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PERF_DOMAIN_NAME_GET],
        MOD_SCMI_PERF_DOMAIN_NAME_GET);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

/* Test the domain_name_get_handler function with an invalid domain_id */
int domain_name_get_handler_invalid_param_respond_callback(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int NumCalls)
{
    struct scmi_perf_domain_name_p2a *return_values;
    return_values = (struct scmi_perf_domain_name_p2a *)payload;

    TEST_ASSERT_EQUAL(sizeof(return_values->status), size);
    TEST_ASSERT_EQUAL((int32_t)SCMI_NOT_FOUND, return_values->status);

    return FWK_SUCCESS;
}

void utest_scmi_perf_domain_name_get_handler_invalid_param(void)
{
    int status;

    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);

    struct scmi_perf_domain_name_a2p payload = {
        .domain_id = scmi_perf_ctx.domain_count,
    };

    mod_scmi_from_protocol_api_respond_Stub(
        domain_name_get_handler_invalid_param_respond_callback);
    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    status = to_protocol_api->message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PERF_DOMAIN_NAME_GET],
        MOD_SCMI_PERF_DOMAIN_NAME_GET);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN

static int qos_capability_subtypes_respond_callback(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int NumCalls)
{
    const struct scmi_perf_qos_capability_subtypes_p2a *return_values =
        (const struct scmi_perf_qos_capability_subtypes_p2a *)payload;

    (void)service_id;
    (void)NumCalls;

    TEST_ASSERT_EQUAL(expected_qos_status, return_values->status);

    if (expected_qos_status == (int32_t)SCMI_SUCCESS) {
        TEST_ASSERT_EQUAL(sizeof(*return_values), size);
        TEST_ASSERT_EQUAL(
            expected_qos_subtypes, return_values->capability_subtypes);
    } else {
        TEST_ASSERT_EQUAL(sizeof(return_values->status), size);
    }

    return FWK_SUCCESS;
}

static int qos_attributes_respond_callback(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int NumCalls)
{
    const struct scmi_perf_qos_attributes_p2a *return_values =
        (const struct scmi_perf_qos_attributes_p2a *)payload;

    (void)service_id;
    (void)NumCalls;

    TEST_ASSERT_EQUAL(expected_qos_status, return_values->status);

    if (expected_qos_status == (int32_t)SCMI_SUCCESS) {
        TEST_ASSERT_EQUAL(sizeof(*return_values), size);
        TEST_ASSERT_EQUAL(
            expected_qos_attribute_1, return_values->qos_attribute_1);
        TEST_ASSERT_EQUAL_STRING(
            expected_qos_name, (char *)return_values->name);
        TEST_ASSERT_EQUAL_UINT8('\0', return_values->name[15]);
    } else {
        TEST_ASSERT_EQUAL(sizeof(return_values->status), size);
    }

    return FWK_SUCCESS;
}

static int qos_config_get_respond_callback(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int NumCalls)
{
    const struct scmi_perf_qos_config_get_p2a *return_values =
        (const struct scmi_perf_qos_config_get_p2a *)payload;

    (void)service_id;
    (void)NumCalls;

    TEST_ASSERT_EQUAL(expected_qos_status, return_values->status);

    if (expected_qos_status == (int32_t)SCMI_SUCCESS) {
        TEST_ASSERT_EQUAL(sizeof(*return_values), size);
        TEST_ASSERT_EQUAL(expected_qos_value, return_values->qos_value);
    } else {
        TEST_ASSERT_EQUAL(sizeof(return_values->status), size);
    }

    return FWK_SUCCESS;
}

static int qos_config_set_respond_callback(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int NumCalls)
{
    const struct scmi_perf_qos_config_set_p2a *return_values =
        (const struct scmi_perf_qos_config_set_p2a *)payload;

    (void)service_id;
    (void)NumCalls;

    TEST_ASSERT_EQUAL(sizeof(*return_values), size);
    TEST_ASSERT_EQUAL(expected_qos_status, return_values->status);

    return FWK_SUCCESS;
}

static int send_qos_capability_subtypes_request(
    uint32_t domain_id,
    uint32_t capability_type)
{
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);

    struct scmi_perf_qos_capability_subtypes_a2p payload = {
        .domain_id = domain_id,
        .capability_type = capability_type,
    };

    mod_scmi_from_protocol_api_respond_Stub(
        qos_capability_subtypes_respond_callback);

    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    return to_protocol_api->message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PERF_QOS_CAPABILITY_SUBTYPES],
        MOD_SCMI_PERF_QOS_CAPABILITY_SUBTYPES);
}

static int send_qos_attributes_request(uint32_t domain_id, uint32_t capability)
{
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);

    struct scmi_perf_qos_attributes_a2p payload = {
        .domain_id = domain_id,
        .capability = capability,
    };

    mod_scmi_from_protocol_api_respond_Stub(qos_attributes_respond_callback);

    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    return to_protocol_api->message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PERF_QOS_ATTRIBUTES],
        MOD_SCMI_PERF_QOS_ATTRIBUTES);
}

static int send_qos_config_get_request(uint32_t domain_id, uint32_t capability)
{
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);

    struct scmi_perf_qos_config_get_a2p payload = {
        .domain_id = domain_id,
        .capability = capability,
    };

    mod_scmi_from_protocol_api_respond_Stub(qos_config_get_respond_callback);

    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    return to_protocol_api->message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PERF_QOS_CONFIG_GET],
        MOD_SCMI_PERF_QOS_CONFIG_GET);
}

static int send_qos_config_set_request(
    uint32_t domain_id,
    uint32_t capability,
    uint32_t flags,
    uint32_t qos_value)
{
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);
    struct scmi_perf_qos_config_set_a2p payload = {
        .domain_id = domain_id,
        .capability = capability,
        .flags = flags,
        .qos_value = qos_value,
    };

    mod_scmi_from_protocol_api_respond_Stub(qos_config_set_respond_callback);
    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    return to_protocol_api->message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PERF_QOS_CONFIG_SET],
        MOD_SCMI_PERF_QOS_CONFIG_SET);
}

/* The requested Performance domain does not exist. */
void utest_scmi_perf_qos_capability_subtypes_invalid_domain(void)
{
    scmi_perf_ctx.qos_domain_discovery_api = &test_qos_discovery_api;
    expect_test_agent_id();

    expected_qos_status = (int32_t)SCMI_NOT_FOUND;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_capability_subtypes_request(
            scmi_perf_ctx.domain_count, UINT32_C(0x1)));
}

/* QoS discovery is restricted to the configured SCMI agent. */
void utest_scmi_perf_qos_capability_subtypes_unauthorized_agent(void)
{
    scmi_perf_ctx.qos_domain_discovery_api = &test_qos_discovery_api;
    expect_unauthorized_qos_agent_id();
    expected_qos_status = (int32_t)SCMI_DENIED;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_capability_subtypes_request(0U, UINT32_C(0x1)));
}

/* Performance protocol v4.0 does not support this v4.1 command. */
void utest_scmi_perf_qos_capability_subtypes_unsupported_version(void)
{
    scmi_perf_ctx.qos_domain_discovery_api = &test_qos_discovery_api;

    expect_test_agent_id();

    expected_qos_status = (int32_t)SCMI_NOT_SUPPORTED;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_capability_subtypes_request(0U, UINT32_C(0x1)));
}

/* More than one capability type cannot be requested. */
void utest_scmi_perf_qos_capability_subtypes_invalid_type(void)
{
    scmi_perf_ctx.qos_domain_discovery_api = &test_qos_discovery_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    expect_test_agent_id();
    fwk_id_is_type_ExpectAnyArgsAndReturn(true);

    test_qos_get_capability_subtypes_status = FWK_E_RANGE;

    expected_qos_status = (int32_t)SCMI_INVALID_PARAMETERS;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_capability_subtypes_request(0U, UINT32_C(0x3)));
}

/* Matching subtype bitmaps are combined in the response. */
void utest_scmi_perf_qos_capability_subtypes_success(void)
{
    scmi_perf_ctx.qos_domain_discovery_api = &test_qos_discovery_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    /*
     * Type 1, subtype 0.
     * Encoded type is stored in bits [23:16].
     */
    test_qos_capabilities[0].capability = UINT32_C(0x00010001);

    /*
     * Type 2, subtype 1.
     * This entry must be ignored because Type 1 is requested.
     */
    test_qos_capabilities[1].capability = UINT32_C(0x00020002);

    /*
     * Type 1, subtype 2.
     */
    test_qos_capabilities[2].capability = UINT32_C(0x00010004);

    test_qos_capability_count = TEST_QOS_CAPABILITY_COUNT;
    test_qos_subtypes = UINT32_C(0x5);

    expect_test_agent_id();

    fwk_id_is_type_ExpectAnyArgsAndReturn(true);

    expected_qos_status = (int32_t)SCMI_SUCCESS;
    expected_qos_subtypes = UINT32_C(0x5);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_capability_subtypes_request(0U, UINT32_C(0x1)));
}

/* Capability attributes are returned successfully. */
void utest_scmi_perf_qos_attributes_success(void)
{
    scmi_perf_ctx.qos_domain_discovery_api = &test_qos_discovery_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    /*
     * Configure a capability returned by the fake QoS discovery API.
     */
    test_qos_capabilities[0].capability = UINT32_C(0x00010001);
    test_qos_capabilities[0].qos_attribute_1 = UINT32_C(1234);
    test_qos_capabilities[0].name = "rel-priority";

    expect_test_agent_id();

    fwk_id_is_type_ExpectAnyArgsAndReturn(true);

    expected_qos_status = (int32_t)SCMI_SUCCESS;
    expected_qos_attribute_1 = UINT32_C(1234);
    expected_qos_capability = UINT32_C(0x00010001);
    expected_qos_name = "rel-priority";

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_attributes_request(0U, UINT32_C(0x00010001)));
}

/* QoS attributes are restricted to the configured SCMI agent. */
void utest_scmi_perf_qos_attributes_unauthorized_agent(void)
{
    scmi_perf_ctx.qos_domain_discovery_api = &test_qos_discovery_api;
    expect_unauthorized_qos_agent_id();
    expected_qos_status = (int32_t)SCMI_DENIED;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_attributes_request(0U, UINT32_C(0x00010001)));
}

/* An existing Performance domain without a QoS domain is not supported. */
void utest_scmi_perf_qos_attributes_no_qos_domain(void)
{
    scmi_perf_ctx.qos_domain_discovery_api = &test_qos_discovery_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    expect_test_agent_id();
    fwk_id_is_type_ExpectAnyArgsAndReturn(false);

    expected_qos_status = (int32_t)SCMI_NOT_SUPPORTED;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_attributes_request(0U, UINT32_C(0x00010001)));
}

/* Capability attributes with no subtype are returned successfully. */
void utest_scmi_perf_qos_attributes_zero_subtype(void)
{
    scmi_perf_ctx.qos_domain_discovery_api = &test_qos_discovery_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    test_qos_capabilities[0].capability = UINT32_C(0x00080000);
    test_qos_capabilities[0].qos_attribute_1 = UINT32_C(2);
    test_qos_capabilities[0].name = "op-mode";

    expect_test_agent_id();
    fwk_id_is_type_ExpectAnyArgsAndReturn(true);

    expected_qos_status = (int32_t)SCMI_SUCCESS;
    expected_qos_attribute_1 = UINT32_C(2);
    expected_qos_capability = UINT32_C(0x00080000);
    expected_qos_name = "op-mode";

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_attributes_request(0U, UINT32_C(0x00080000)));
}

/* The requested Performance domain does not exist. */
void utest_scmi_perf_qos_attributes_invalid_domain(void)
{
    scmi_perf_ctx.qos_domain_discovery_api = &test_qos_discovery_api;
    expect_test_agent_id();

    expected_qos_status = (int32_t)SCMI_NOT_FOUND;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_attributes_request(
            scmi_perf_ctx.domain_count, UINT32_C(0x00010001)));
}

/* Performance protocol v4.0 does not support this v4.1 command. */
void utest_scmi_perf_qos_attributes_unsupported_version(void)
{
    scmi_perf_ctx.qos_domain_discovery_api = &test_qos_discovery_api;

    expect_test_agent_id();

    expected_qos_status = (int32_t)SCMI_NOT_SUPPORTED;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_attributes_request(0U, UINT32_C(0x00010001)));
}

/* Reserved capability bits must be zero. */
void utest_scmi_perf_qos_attributes_invalid_reserved_bits(void)
{
    scmi_perf_ctx.qos_domain_discovery_api = &test_qos_discovery_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    expect_test_agent_id();
    fwk_id_is_type_ExpectAnyArgsAndReturn(true);

    expected_qos_capability = UINT32_C(0x01010001);
    test_qos_get_capability_attributes_status = FWK_E_RANGE;

    expected_qos_status = (int32_t)SCMI_INVALID_PARAMETERS;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_attributes_request(0U, UINT32_C(0x01010001)));
}

/* More than one capability type cannot be requested. */
void utest_scmi_perf_qos_attributes_invalid_type(void)
{
    scmi_perf_ctx.qos_domain_discovery_api = &test_qos_discovery_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    expect_test_agent_id();
    fwk_id_is_type_ExpectAnyArgsAndReturn(true);

    expected_qos_capability = UINT32_C(0x00030001);
    test_qos_get_capability_attributes_status = FWK_E_RANGE;

    expected_qos_status = (int32_t)SCMI_INVALID_PARAMETERS;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_attributes_request(0U, UINT32_C(0x00030001)));
}

/* More than one capability subtype cannot be requested. */
void utest_scmi_perf_qos_attributes_invalid_subtype(void)
{
    scmi_perf_ctx.qos_domain_discovery_api = &test_qos_discovery_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    expect_test_agent_id();
    fwk_id_is_type_ExpectAnyArgsAndReturn(true);

    expected_qos_capability = UINT32_C(0x00010003);
    test_qos_get_capability_attributes_status = FWK_E_RANGE;

    expected_qos_status = (int32_t)SCMI_INVALID_PARAMETERS;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_attributes_request(0U, UINT32_C(0x00010003)));
}

/* An unsupported capability is reported as not found. */
void utest_scmi_perf_qos_attributes_not_found(void)
{
    scmi_perf_ctx.qos_domain_discovery_api = &test_qos_discovery_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    test_qos_get_capability_attributes_status = FWK_E_SUPPORT;
    expected_qos_capability = UINT32_C(0x00010001);

    expect_test_agent_id();
    fwk_id_is_type_ExpectAnyArgsAndReturn(true);

    expected_qos_status = (int32_t)SCMI_NOT_FOUND;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_attributes_request(0U, UINT32_C(0x00010001)));
}

/* Unexpected QoS-domain failures are reported as generic errors. */
void utest_scmi_perf_qos_attributes_generic_error(void)
{
    scmi_perf_ctx.qos_domain_discovery_api = &test_qos_discovery_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    test_qos_get_capability_attributes_status = FWK_E_STATE;
    expected_qos_capability = UINT32_C(0x00010001);

    expect_test_agent_id();
    fwk_id_is_type_ExpectAnyArgsAndReturn(true);

    expected_qos_status = (int32_t)SCMI_GENERIC_ERROR;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_attributes_request(0U, UINT32_C(0x00010001)));
}

/* A capability without a name cannot produce a valid response. */
void utest_scmi_perf_qos_attributes_null_name(void)
{
    scmi_perf_ctx.qos_domain_discovery_api = &test_qos_discovery_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    test_qos_capabilities[0].capability = UINT32_C(0x00010001);
    test_qos_capabilities[0].qos_attribute_1 = UINT32_C(1234);
    test_qos_capabilities[0].name = NULL;
    expected_qos_capability = UINT32_C(0x00010001);

    expect_test_agent_id();
    fwk_id_is_type_ExpectAnyArgsAndReturn(true);

    expected_qos_status = (int32_t)SCMI_GENERIC_ERROR;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_attributes_request(0U, UINT32_C(0x00010001)));
}

/* Capability names longer than 15 characters are safely truncated. */
void utest_scmi_perf_qos_attributes_long_name(void)
{
    scmi_perf_ctx.qos_domain_discovery_api = &test_qos_discovery_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    test_qos_capabilities[0].capability = UINT32_C(0x00010001);
    test_qos_capabilities[0].qos_attribute_1 = UINT32_C(1234);
    test_qos_capabilities[0].name = "12345678901234567890";

    expect_test_agent_id();
    fwk_id_is_type_ExpectAnyArgsAndReturn(true);

    expected_qos_status = (int32_t)SCMI_SUCCESS;
    expected_qos_attribute_1 = UINT32_C(1234);
    expected_qos_capability = UINT32_C(0x00010001);
    expected_qos_name = "123456789012345";

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_attributes_request(0U, UINT32_C(0x00010001)));
}

/* The agent-specific QoS configuration value is returned successfully. */
void utest_scmi_perf_qos_config_get_success(void)
{
    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    expect_test_agent_id();

    fwk_id_is_type_ExpectAnyArgsAndReturn(true);

    test_qos_value = UINT32_C(1234);
    expected_qos_value = UINT32_C(1234);
    expected_qos_status = (int32_t)SCMI_SUCCESS;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_config_get_request(0U, UINT32_C(0x00010001)));
}

/* QoS configuration reads are restricted to the configured SCMI agent. */
void utest_scmi_perf_qos_config_get_unauthorized_agent(void)
{
    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;
    expect_unauthorized_qos_agent_id();
    expected_qos_status = (int32_t)SCMI_DENIED;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_config_get_request(0U, UINT32_C(0x00010001)));
}

/* The requested Performance domain does not exist. */
void utest_scmi_perf_qos_config_get_invalid_domain(void)
{
    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;
    expect_test_agent_id();

    expected_qos_status = (int32_t)SCMI_NOT_FOUND;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_get_request(
            scmi_perf_ctx.domain_count, UINT32_C(0x00010001)));
}

/* Failure to resolve the requesting SCMI agent is an internal error. */
void utest_scmi_perf_qos_config_get_agent_lookup_failure(void)
{
    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;

    mod_scmi_from_protocol_api_get_agent_id_ExpectAnyArgsAndReturn(FWK_E_STATE);

    expected_qos_status = (int32_t)SCMI_GENERIC_ERROR;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_config_get_request(0U, UINT32_C(0x00010001)));
}

/* An SCMI agent ID outside the supported range is an internal error. */
void utest_scmi_perf_qos_config_get_agent_id_out_of_range(void)
{
    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;

    test_agent_id_value = MOD_SCMI_AGENT_ID_MAX + 1U;

    mod_scmi_from_protocol_api_get_agent_id_ExpectAnyArgsAndReturn(FWK_SUCCESS);
    mod_scmi_from_protocol_api_get_agent_id_ReturnThruPtr_agent_id(
        &test_agent_id_value);

    expected_qos_status = (int32_t)SCMI_GENERIC_ERROR;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_config_get_request(0U, UINT32_C(0x00010001)));
}

/* Performance protocol v4.0 does not support this v4.1 command. */
void utest_scmi_perf_qos_config_get_unsupported_version(void)
{
    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;

    expect_test_agent_id();

    expected_qos_status = (int32_t)SCMI_NOT_SUPPORTED;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_config_get_request(0U, UINT32_C(0x00010001)));
}

/* Reserved Type bits must be zero. */
void utest_scmi_perf_qos_config_get_reserved_type_bits(void)
{
    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    expect_test_agent_id();
    fwk_id_is_type_ExpectAnyArgsAndReturn(true);

    test_qos_get_config_status = FWK_E_RANGE;

    expected_qos_status = (int32_t)SCMI_INVALID_PARAMETERS;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_config_get_request(0U, UINT32_C(0x01010001)));
}

/* Reserved Subtype bits must be zero. */
void utest_scmi_perf_qos_config_get_reserved_subtype_bits(void)
{
    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    expect_test_agent_id();
    fwk_id_is_type_ExpectAnyArgsAndReturn(true);

    test_qos_get_config_status = FWK_E_RANGE;

    expected_qos_status = (int32_t)SCMI_INVALID_PARAMETERS;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_config_get_request(0U, UINT32_C(0x00010101)));
}

/* A capability selector must contain one Type bit. */
void utest_scmi_perf_qos_config_get_zero_type(void)
{
    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    expect_test_agent_id();
    fwk_id_is_type_ExpectAnyArgsAndReturn(true);

    test_qos_get_config_status = FWK_E_RANGE;

    expected_qos_status = (int32_t)SCMI_INVALID_PARAMETERS;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_config_get_request(0U, UINT32_C(0x00000001)));
}

/* More than one capability Type cannot be requested. */
void utest_scmi_perf_qos_config_get_multiple_types(void)
{
    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    expect_test_agent_id();
    fwk_id_is_type_ExpectAnyArgsAndReturn(true);

    test_qos_get_config_status = FWK_E_RANGE;

    expected_qos_status = (int32_t)SCMI_INVALID_PARAMETERS;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_config_get_request(0U, UINT32_C(0x00030001)));
}

/* More than one capability Subtype cannot be requested. */
void utest_scmi_perf_qos_config_get_multiple_subtypes(void)
{
    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    expect_test_agent_id();
    fwk_id_is_type_ExpectAnyArgsAndReturn(true);

    test_qos_get_config_status = FWK_E_RANGE;

    expected_qos_status = (int32_t)SCMI_INVALID_PARAMETERS;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_config_get_request(0U, UINT32_C(0x00010003)));
}

/* A capability with no Subtype bit is valid. */
void utest_scmi_perf_qos_config_get_zero_subtype_success(void)
{
    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    expect_test_agent_id();

    fwk_id_is_type_ExpectAnyArgsAndReturn(true);

    test_qos_value = UINT32_C(5678);
    expected_qos_value = UINT32_C(5678);
    expected_qos_status = (int32_t)SCMI_SUCCESS;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_config_get_request(0U, UINT32_C(0x00010000)));
}

/* The Performance domain must be associated with a QoS domain. */
void utest_scmi_perf_qos_config_get_missing_qos_domain(void)
{
    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    expect_test_agent_id();

    fwk_id_is_type_ExpectAnyArgsAndReturn(false);

    expected_qos_status = (int32_t)SCMI_NOT_SUPPORTED;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_config_get_request(0U, UINT32_C(0x00010001)));
}

/* An unsupported exact capability is reported as not found. */
void utest_scmi_perf_qos_config_get_not_found(void)
{
    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    test_qos_get_config_status = FWK_E_SUPPORT;

    expect_test_agent_id();

    fwk_id_is_type_ExpectAnyArgsAndReturn(true);

    expected_qos_status = (int32_t)SCMI_NOT_FOUND;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_config_get_request(0U, UINT32_C(0x00010001)));
}

/* QoS agent-range failures indicate inconsistent internal configuration. */
void utest_scmi_perf_qos_config_get_agent_range_error(void)
{
    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    test_qos_get_config_status = FWK_E_PARAM;

    expect_test_agent_id();

    fwk_id_is_type_ExpectAnyArgsAndReturn(true);

    expected_qos_status = (int32_t)SCMI_GENERIC_ERROR;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_config_get_request(0U, UINT32_C(0x00010001)));
}

/* Unexpected QoS-domain failures are reported as generic errors. */
void utest_scmi_perf_qos_config_get_generic_error(void)
{
    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;

    test_qos_get_config_status = FWK_E_STATE;

    expect_test_agent_id();

    fwk_id_is_type_ExpectAnyArgsAndReturn(true);

    expected_qos_status = (int32_t)SCMI_GENERIC_ERROR;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, send_qos_config_get_request(0U, UINT32_C(0x00010001)));
}

static void setup_qos_config_set(void)
{
    scmi_perf_ctx.qos_domain_discovery_api = &test_qos_discovery_api;
    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;
    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V4_1;
    expect_test_agent_id();
}

static void expect_qos_config_set_domain(void)
{
    fwk_id_is_type_ExpectAnyArgsAndReturn(true);
}

/* A normal synchronous SET is forwarded with the requesting agent. */
void utest_scmi_perf_qos_config_set_success(void)
{
    setup_qos_config_set();
    expect_qos_config_set_domain();
    expected_qos_status = (int32_t)SCMI_SUCCESS;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(0U, UINT32_C(0x00010001), 0U, UINT32_C(2)));
    TEST_ASSERT_EQUAL(1U, test_qos_set_config_call_count);
    TEST_ASSERT_EQUAL_UINT32(1U, test_qos_set_config_api_call_count);
    TEST_ASSERT_EQUAL(TEST_SCMI_AGENT_IDX_0, test_qos_set_agent_id);
    TEST_ASSERT_EQUAL(UINT32_C(0x00010001), test_qos_set_capability);
    TEST_ASSERT_EQUAL(UINT32_C(2), test_qos_set_value);
}

/* QoS configuration writes are restricted to the configured SCMI agent. */
void utest_scmi_perf_qos_config_set_unauthorized_agent(void)
{
    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;
    expect_unauthorized_qos_agent_id();
    expected_qos_status = (int32_t)SCMI_DENIED;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(0U, UINT32_C(0x00010001), 0U, UINT32_C(2)));
    TEST_ASSERT_EQUAL(0U, test_qos_set_config_call_count);
}

/* Ignore-delayed-response is ignored for a synchronous request. */
void utest_scmi_perf_qos_config_set_sync_ignore_delayed_response(void)
{
    setup_qos_config_set();
    expect_qos_config_set_domain();
    expected_qos_status = (int32_t)SCMI_SUCCESS;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(
            0U,
            UINT32_C(0x00010001),
            SCMI_PERF_QOS_CONFIG_IGNORE_DELAYED_RESP_FLAG,
            UINT32_C(2)));
    TEST_ASSERT_EQUAL(1U, test_qos_set_config_call_count);
}

/* Minimum and maximum values accepted by the QoS API are successful. */
void utest_scmi_perf_qos_config_set_min_max(void)
{
    setup_qos_config_set();
    expect_qos_config_set_domain();
    expected_qos_status = (int32_t)SCMI_SUCCESS;
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(0U, UINT32_C(0x00010001), 0U, UINT32_C(0)));

    setup_qos_config_set();
    expect_qos_config_set_domain();
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(0U, UINT32_C(0x00010001), 0U, UINT32_C(3)));
    TEST_ASSERT_EQUAL(2U, test_qos_set_config_call_count);
}

/* Unsupported values below the range are invalid parameters. */
void utest_scmi_perf_qos_config_set_below_min(void)
{
    setup_qos_config_set();
    expect_qos_config_set_domain();
    test_qos_set_config_status = FWK_E_RANGE;
    expected_qos_status = (int32_t)SCMI_INVALID_PARAMETERS;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(0U, UINT32_C(0x00020001), 0U, UINT32_C(0)));
}

/* Unsupported values above the range are invalid parameters. */
void utest_scmi_perf_qos_config_set_above_max(void)
{
    setup_qos_config_set();
    expect_qos_config_set_domain();
    test_qos_set_config_status = FWK_E_RANGE;
    expected_qos_status = (int32_t)SCMI_INVALID_PARAMETERS;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(0U, UINT32_C(0x00010001), 0U, UINT32_C(4)));
}

void utest_scmi_perf_qos_config_set_invalid_domain(void)
{
    setup_qos_config_set();
    test_qos_set_config_api_status = FWK_E_SUPPORT;
    expected_qos_status = (int32_t)SCMI_NOT_FOUND;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(
            scmi_perf_ctx.domain_count, UINT32_C(0x00010001), 0U, UINT32_C(1)));
}

void utest_scmi_perf_qos_config_set_agent_lookup_failure(void)
{
    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;
    mod_scmi_from_protocol_api_get_agent_id_ExpectAnyArgsAndReturn(FWK_E_STATE);
    expected_qos_status = (int32_t)SCMI_GENERIC_ERROR;
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(0U, UINT32_C(0x00010001), 0U, UINT32_C(1)));
}

void utest_scmi_perf_qos_config_set_invalid_agent(void)
{
    test_agent_id_value = MOD_SCMI_AGENT_ID_MAX + 1U;
    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;
    mod_scmi_from_protocol_api_get_agent_id_ExpectAnyArgsAndReturn(FWK_SUCCESS);
    mod_scmi_from_protocol_api_get_agent_id_ReturnThruPtr_agent_id(
        &test_agent_id_value);
    expected_qos_status = (int32_t)SCMI_GENERIC_ERROR;
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(0U, UINT32_C(0x00010001), 0U, UINT32_C(1)));
}

void utest_scmi_perf_qos_config_set_unsupported_version(void)
{
    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;
    expect_test_agent_id();
    expected_qos_status = (int32_t)SCMI_NOT_SUPPORTED;
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(0U, UINT32_C(0x00010001), 0U, UINT32_C(1)));
}

void utest_scmi_perf_qos_config_set_unsupported_capability(void)
{
    setup_qos_config_set();
    expect_qos_config_set_domain();
    test_qos_set_config_status = FWK_E_SUPPORT;
    expected_qos_status = (int32_t)SCMI_NOT_FOUND;
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(0U, UINT32_C(0x00010001), 0U, UINT32_C(1)));
}

/* Unexpected parameter errors from the QoS API are generic errors. */
void utest_scmi_perf_qos_config_set_api_param_error(void)
{
    setup_qos_config_set();
    expect_qos_config_set_domain();
    test_qos_set_config_status = FWK_E_PARAM;
    expected_qos_status = (int32_t)SCMI_GENERIC_ERROR;
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(0U, UINT32_C(0x00010001), 0U, UINT32_C(1)));
}

void utest_scmi_perf_qos_config_set_missing_qos_domain(void)
{
    setup_qos_config_set();
    fwk_id_is_type_ExpectAnyArgsAndReturn(false);
    test_qos_set_config_status = FWK_E_SUPPORT;
    expected_qos_status = (int32_t)SCMI_NOT_SUPPORTED;
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(0U, UINT32_C(0x00010001), 0U, UINT32_C(1)));
}

void utest_scmi_perf_qos_config_set_api_failure(void)
{
    setup_qos_config_set();
    expect_qos_config_set_domain();
    test_qos_set_config_status = FWK_E_STATE;
    expected_qos_status = (int32_t)SCMI_GENERIC_ERROR;
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(0U, UINT32_C(0x00010001), 0U, UINT32_C(1)));
}

/* Unknown flag bits are rejected. */
void utest_scmi_perf_qos_config_set_invalid_flags(void)
{
    const uint32_t invalid_flags[] = {
        UINT32_C(0x20),
    };
    size_t i;

    expected_qos_status = (int32_t)SCMI_INVALID_PARAMETERS;
    for (i = 0U; i < FWK_ARRAY_SIZE(invalid_flags); i++) {
        setup_qos_config_set();
        expect_qos_config_set_domain();
        test_qos_set_config_api_status = FWK_E_RANGE;
        TEST_ASSERT_EQUAL(
            FWK_SUCCESS,
            send_qos_config_set_request(0U, 0U, invalid_flags[i], 0U));
    }
    TEST_ASSERT_EQUAL(0U, test_qos_set_config_call_count);
}

void utest_scmi_perf_qos_config_set_async_accept(void)
{
    const uint32_t domain_id = 0U;
    const uint32_t capability = UINT32_C(0x00010001);
    const uint32_t qos_value = UINT32_C(2);
    const fwk_id_t expected_event_id = FWK_ID_EVENT_INIT(
        FWK_MODULE_IDX_SCMI_PERF, SCMI_PERF_EVENT_IDX_QOS_CONFIG_SET_REQUEST);

    setup_qos_config_set();
    expect_qos_config_set_domain();
    expected_qos_status = (int32_t)SCMI_SUCCESS;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(
            domain_id, capability, SCMI_PERF_QOS_CONFIG_ASYNC_FLAG, qos_value));

    TEST_ASSERT_EQUAL_UINT32(1U, test_qos_set_config_api_call_count);
    TEST_ASSERT_EQUAL_UINT32(0U, test_qos_get_attributes_call_count);
    TEST_ASSERT_EQUAL_UINT32(0U, test_qos_set_config_call_count);
    TEST_ASSERT_EQUAL_UINT32(
        expected_event_id.value, test_qos_request_event.id.value);
    TEST_ASSERT_EQUAL_UINT32(
        fwk_module_id_scmi_perf.value, test_qos_request_event.target_id.value);
    const struct scmi_perf_qos_config_set_event_params *event_params =
        (const struct scmi_perf_qos_config_set_event_params *)
            test_qos_request_event.params;
    TEST_ASSERT_EQUAL_UINT32(domain_id, event_params->domain_id);
    TEST_ASSERT_FALSE(event_params->ignore_delayed_response);
    TEST_ASSERT_EQUAL_UINT32(capability, test_qos_set_capability);
    TEST_ASSERT_EQUAL_UINT32(qos_value, test_qos_set_value);
}

void utest_scmi_perf_qos_config_set_async_completion(void)
{
    struct fwk_event event = {
        .source_id =
            FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0),
    };
    const fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);
    struct scmi_perf_qos_config_set_event_params *event_params =
        (struct scmi_perf_qos_config_set_event_params *)event.params;

    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;
    event_params->domain_id = 3U;
    test_qos_set_capability = UINT32_C(0x00010001);
    test_qos_set_value = 7U;
    test_qos_set_config_status = FWK_E_RANGE;
    fwk_id_get_event_idx_ExpectAnyArgsAndReturn(
        SCMI_PERF_EVENT_IDX_QOS_CONFIG_SET_REQUEST);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, process_request_event(&event));
    TEST_ASSERT_EQUAL_UINT32(1U, test_delayed_response_count);
    TEST_ASSERT_EQUAL_MEMORY(
        &service_id, &test_delayed_response_service_id, sizeof(service_id));
    TEST_ASSERT_EQUAL_INT32(
        SCMI_INVALID_PARAMETERS, test_delayed_response_scmi_status);
    TEST_ASSERT_EQUAL_UINT32(3U, test_delayed_response_domain_id);
    TEST_ASSERT_EQUAL_UINT32(
        UINT32_C(0x00010001), test_delayed_response_capability);
    TEST_ASSERT_EQUAL_UINT32(0U, test_delayed_response_flags);
    TEST_ASSERT_EQUAL_UINT32(7U, test_delayed_response_qos_value);
}

void utest_scmi_perf_qos_config_set_async_completion_ignored(void)
{
    struct fwk_event event = { 0 };
    struct scmi_perf_qos_config_set_event_params *event_params =
        (struct scmi_perf_qos_config_set_event_params *)event.params;

    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;
    event_params->ignore_delayed_response = true;
    fwk_id_get_event_idx_ExpectAnyArgsAndReturn(
        SCMI_PERF_EVENT_IDX_QOS_CONFIG_SET_REQUEST);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, process_request_event(&event));
    TEST_ASSERT_EQUAL_UINT32(0U, test_delayed_response_count);
}

void utest_scmi_perf_qos_config_set_async_completion_response_failure(void)
{
    struct fwk_event event = { 0 };

    scmi_perf_ctx.qos_domain_configuration_api = &test_qos_configuration_api;
    test_delayed_response_status = FWK_E_DEVICE;
    fwk_id_get_event_idx_ExpectAnyArgsAndReturn(
        SCMI_PERF_EVENT_IDX_QOS_CONFIG_SET_REQUEST);

    TEST_ASSERT_EQUAL(FWK_E_DEVICE, process_request_event(&event));
    TEST_ASSERT_EQUAL_UINT32(1U, test_delayed_response_count);
}

void utest_scmi_perf_qos_config_set_async_unsupported(void)
{
    setup_qos_config_set();
    expect_qos_config_set_domain();
    test_qos_set_config_api_status = FWK_E_STATE;
    expected_qos_status = (int32_t)SCMI_NOT_SUPPORTED;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(
            0U,
            UINT32_C(0x00010001),
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG,
            UINT32_C(2)));

    TEST_ASSERT_EQUAL_UINT32(0U, test_qos_get_attributes_call_count);
    TEST_ASSERT_EQUAL_UINT32(0U, test_qos_set_config_call_count);
}

void utest_scmi_perf_qos_config_set_async_platform_reset_unsupported(void)
{
    setup_qos_config_set();
    test_qos_set_config_api_status = FWK_E_STATE;
    expected_qos_status = (int32_t)SCMI_NOT_SUPPORTED;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(
            UINT32_MAX,
            UINT32_C(0x00010001),
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG |
                SCMI_PERF_QOS_CONFIG_PLATFORM_RESET_FLAG,
            UINT32_C(2)));
}

void utest_scmi_perf_qos_config_set_async_busy(void)
{
    setup_qos_config_set();
    expect_qos_config_set_domain();
    test_qos_set_config_api_status = FWK_E_BUSY;
    expected_qos_status = (int32_t)SCMI_BUSY;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(
            0U,
            UINT32_C(0x00010001),
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG,
            UINT32_C(2)));

    TEST_ASSERT_EQUAL_UINT32(1U, test_qos_set_config_api_call_count);
}

void utest_scmi_perf_qos_config_set_validation_precedes_busy(void)
{
    setup_qos_config_set();
    test_qos_set_config_api_status = FWK_E_BUSY;
    expected_qos_status = (int32_t)SCMI_NOT_FOUND;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(
            UINT32_MAX,
            UINT32_C(0x00010001),
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG,
            UINT32_C(2)));

    TEST_ASSERT_EQUAL_UINT32(0U, test_qos_set_config_api_call_count);
}

void utest_scmi_perf_qos_config_set_async_missing_discovery_api(void)
{
    setup_qos_config_set();
    scmi_perf_ctx.qos_domain_discovery_api = NULL;
    expect_qos_config_set_domain();
    expected_qos_status = (int32_t)SCMI_SUCCESS;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(
            0U,
            UINT32_C(0x00010001),
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG,
            UINT32_C(2)));

    TEST_ASSERT_EQUAL_UINT32(0U, test_qos_get_attributes_call_count);
    TEST_ASSERT_EQUAL_UINT32(0U, test_qos_set_config_call_count);
}

void utest_scmi_perf_qos_config_set_sync_when_async_unsupported(void)
{
    setup_qos_config_set();
    expect_qos_config_set_domain();
    test_qos_domain_attributes.async_qos_config_support = false;
    expected_qos_status = (int32_t)SCMI_SUCCESS;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(0U, UINT32_C(0x00010001), 0U, UINT32_C(2)));

    TEST_ASSERT_EQUAL_UINT32(0U, test_qos_get_attributes_call_count);
    TEST_ASSERT_EQUAL_UINT32(1U, test_qos_set_config_call_count);
}

void utest_scmi_perf_qos_config_set_async_event_queue_failure(void)
{
    const uint32_t domain_id = 0U;
    setup_qos_config_set();
    expect_qos_config_set_domain();
    expected_qos_status = (int32_t)SCMI_GENERIC_ERROR;
    test_qos_set_config_api_status = FWK_E_NOMEM;
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(
            domain_id,
            UINT32_C(0x00010001),
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG,
            UINT32_C(2)));

    TEST_ASSERT_EQUAL_UINT32(0U, test_qos_set_config_call_count);
}

static void run_qos_config_set_sync_reset_test(
    uint32_t domain_id,
    uint32_t flags,
    enum test_qos_config_operation expected_scope)
{
    const uint32_t capability = UINT32_C(0x00010001);
    fwk_id_t expected_domain_id = FWK_ID_NONE;

    test_qos_reset_config_call_count = 0U;
    setup_qos_config_set();
    test_qos_config_operation = expected_scope;
    if (expected_scope != TEST_QOS_CONFIG_RESET_PLATFORM) {
        expect_qos_config_set_domain();
        expected_domain_id =
            (*scmi_perf_ctx.config->domains)[domain_id].qos_domain_id;
    }
    expected_qos_status = (int32_t)SCMI_SUCCESS;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(
            domain_id, capability, flags, UINT32_C(0xDEADBEEF)));

    TEST_ASSERT_EQUAL_UINT32(0U, test_qos_set_config_call_count);
    TEST_ASSERT_EQUAL_UINT32(1U, test_qos_reset_config_call_count);
    TEST_ASSERT_EQUAL_MEMORY(
        &expected_domain_id,
        &test_qos_reset_domain_id,
        sizeof(expected_domain_id));
    TEST_ASSERT_EQUAL_UINT32(TEST_SCMI_AGENT_IDX_0, test_qos_reset_agent_id);
    TEST_ASSERT_EQUAL_UINT32(capability, test_qos_reset_capability);
    TEST_ASSERT_EQUAL(expected_scope, test_qos_reset_scope);
}

void utest_scmi_perf_qos_config_set_domain_reset(void)
{
    run_qos_config_set_sync_reset_test(
        0U,
        SCMI_PERF_QOS_CONFIG_DOMAIN_RESET_FLAG,
        TEST_QOS_CONFIG_RESET_DOMAIN);
}

void utest_scmi_perf_qos_config_set_sibling_reset(void)
{
    run_qos_config_set_sync_reset_test(
        0U,
        SCMI_PERF_QOS_CONFIG_SIBLING_RESET_FLAG,
        TEST_QOS_CONFIG_RESET_SIBLING);
}

void utest_scmi_perf_qos_config_set_platform_reset(void)
{
    run_qos_config_set_sync_reset_test(
        UINT32_MAX,
        SCMI_PERF_QOS_CONFIG_PLATFORM_RESET_FLAG,
        TEST_QOS_CONFIG_RESET_PLATFORM);
}

void utest_scmi_perf_qos_config_set_reset_precedence(void)
{
    run_qos_config_set_sync_reset_test(
        0U,
        SCMI_PERF_QOS_CONFIG_DOMAIN_RESET_FLAG |
            SCMI_PERF_QOS_CONFIG_SIBLING_RESET_FLAG,
        TEST_QOS_CONFIG_RESET_SIBLING);
    run_qos_config_set_sync_reset_test(
        UINT32_MAX,
        SCMI_PERF_QOS_CONFIG_DOMAIN_RESET_FLAG |
            SCMI_PERF_QOS_CONFIG_PLATFORM_RESET_FLAG,
        TEST_QOS_CONFIG_RESET_PLATFORM);
    run_qos_config_set_sync_reset_test(
        UINT32_MAX,
        SCMI_PERF_QOS_CONFIG_SIBLING_RESET_FLAG |
            SCMI_PERF_QOS_CONFIG_PLATFORM_RESET_FLAG,
        TEST_QOS_CONFIG_RESET_PLATFORM);
    run_qos_config_set_sync_reset_test(
        UINT32_MAX,
        SCMI_PERF_QOS_CONFIG_RESET_FLAGS,
        TEST_QOS_CONFIG_RESET_PLATFORM);
}

void utest_scmi_perf_qos_config_set_reset_status_mapping(void)
{
    setup_qos_config_set();
    expect_qos_config_set_domain();
    test_qos_config_operation = TEST_QOS_CONFIG_RESET_DOMAIN;
    test_qos_reset_config_status = FWK_E_RANGE;
    expected_qos_status = (int32_t)SCMI_INVALID_PARAMETERS;
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(
            0U,
            UINT32_C(0x00030001),
            SCMI_PERF_QOS_CONFIG_DOMAIN_RESET_FLAG,
            0U));

    setup_qos_config_set();
    expect_qos_config_set_domain();
    test_qos_config_operation = TEST_QOS_CONFIG_RESET_DOMAIN;
    test_qos_reset_config_status = FWK_E_SUPPORT;
    expected_qos_status = (int32_t)SCMI_NOT_FOUND;
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(
            0U,
            UINT32_C(0x00040001),
            SCMI_PERF_QOS_CONFIG_DOMAIN_RESET_FLAG,
            0U));
}

static void run_qos_config_set_async_reset_test(
    uint32_t domain_id,
    uint32_t request_reset_flags,
    uint32_t effective_reset_flag,
    enum test_qos_config_operation expected_scope,
    int reset_status,
    int32_t expected_scmi_status)
{
    const uint32_t capability = UINT32_C(0x00010001);
    const uint32_t qos_value = UINT32_C(0xDEADBEEF);

    test_qos_reset_config_call_count = 0U;
    setup_qos_config_set();
    test_qos_config_operation = expected_scope;
    test_qos_reset_config_status = reset_status;
    if (expected_scope != TEST_QOS_CONFIG_RESET_PLATFORM) {
        expect_qos_config_set_domain();
    }
    expected_qos_status = (int32_t)SCMI_SUCCESS;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        send_qos_config_set_request(
            domain_id,
            capability,
            SCMI_PERF_QOS_CONFIG_ASYNC_FLAG | request_reset_flags,
            qos_value));
    TEST_ASSERT_EQUAL_UINT32(0U, test_qos_reset_config_call_count);
    fwk_id_get_event_idx_ExpectAnyArgsAndReturn(
        SCMI_PERF_EVENT_IDX_QOS_CONFIG_SET_REQUEST);
    test_qos_request_event.source_id =
        FWK_ID_ELEMENT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, process_request_event(&test_qos_request_event));
    TEST_ASSERT_EQUAL_UINT32(1U, test_qos_reset_config_call_count);
    TEST_ASSERT_EQUAL_INT32(
        expected_scmi_status, test_delayed_response_scmi_status);
    TEST_ASSERT_EQUAL_UINT32(effective_reset_flag, test_delayed_response_flags);
    TEST_ASSERT_EQUAL_UINT32(capability, test_delayed_response_capability);
    TEST_ASSERT_EQUAL_UINT32(qos_value, test_delayed_response_qos_value);
    TEST_ASSERT_EQUAL_UINT32(
        (expected_scope == TEST_QOS_CONFIG_RESET_PLATFORM) ? UINT32_MAX :
                                                             domain_id,
        test_delayed_response_domain_id);
}

void utest_scmi_perf_qos_config_set_async_resets(void)
{
    run_qos_config_set_async_reset_test(
        0U,
        SCMI_PERF_QOS_CONFIG_DOMAIN_RESET_FLAG,
        SCMI_PERF_QOS_CONFIG_DOMAIN_RESET_FLAG,
        TEST_QOS_CONFIG_RESET_DOMAIN,
        FWK_SUCCESS,
        (int32_t)SCMI_SUCCESS);
    run_qos_config_set_async_reset_test(
        0U,
        SCMI_PERF_QOS_CONFIG_DOMAIN_RESET_FLAG |
            SCMI_PERF_QOS_CONFIG_SIBLING_RESET_FLAG,
        SCMI_PERF_QOS_CONFIG_SIBLING_RESET_FLAG,
        TEST_QOS_CONFIG_RESET_SIBLING,
        FWK_SUCCESS,
        (int32_t)SCMI_SUCCESS);
    run_qos_config_set_async_reset_test(
        UINT32_MAX,
        SCMI_PERF_QOS_CONFIG_RESET_FLAGS,
        SCMI_PERF_QOS_CONFIG_PLATFORM_RESET_FLAG,
        TEST_QOS_CONFIG_RESET_PLATFORM,
        FWK_SUCCESS,
        (int32_t)SCMI_SUCCESS);
}

void utest_scmi_perf_qos_config_set_async_reset_failure(void)
{
    run_qos_config_set_async_reset_test(
        0U,
        SCMI_PERF_QOS_CONFIG_DOMAIN_RESET_FLAG,
        SCMI_PERF_QOS_CONFIG_DOMAIN_RESET_FLAG,
        TEST_QOS_CONFIG_RESET_DOMAIN,
        FWK_E_RANGE,
        (int32_t)SCMI_INVALID_PARAMETERS);
}

void utest_scmi_perf_qos_config_set_async_reset_ignore_delayed_response(void)
{
    const struct {
        uint32_t domain_id;
        uint32_t reset_flag;
        enum test_qos_config_operation reset_scope;
    } test_cases[] = {
        {
            .domain_id = 0U,
            .reset_flag = SCMI_PERF_QOS_CONFIG_DOMAIN_RESET_FLAG,
            .reset_scope = TEST_QOS_CONFIG_RESET_DOMAIN,
        },
        {
            .domain_id = 0U,
            .reset_flag = SCMI_PERF_QOS_CONFIG_SIBLING_RESET_FLAG,
            .reset_scope = TEST_QOS_CONFIG_RESET_SIBLING,
        },
        {
            .domain_id = UINT32_MAX,
            .reset_flag = SCMI_PERF_QOS_CONFIG_PLATFORM_RESET_FLAG,
            .reset_scope = TEST_QOS_CONFIG_RESET_PLATFORM,
        },
    };
    size_t i;

    for (i = 0U; i < FWK_ARRAY_SIZE(test_cases); i++) {
        test_qos_reset_config_call_count = 0U;
        setup_qos_config_set();
        test_qos_config_operation = test_cases[i].reset_scope;
        if (test_cases[i].reset_scope != TEST_QOS_CONFIG_RESET_PLATFORM) {
            expect_qos_config_set_domain();
        }
        expected_qos_status = (int32_t)SCMI_SUCCESS;
        TEST_ASSERT_EQUAL(
            FWK_SUCCESS,
            send_qos_config_set_request(
                test_cases[i].domain_id,
                UINT32_C(0x00010001),
                SCMI_PERF_QOS_CONFIG_ASYNC_FLAG |
                    SCMI_PERF_QOS_CONFIG_IGNORE_DELAYED_RESP_FLAG |
                    test_cases[i].reset_flag,
                UINT32_C(0xDEADBEEF)));
        fwk_id_get_event_idx_ExpectAnyArgsAndReturn(
            SCMI_PERF_EVENT_IDX_QOS_CONFIG_SET_REQUEST);
        test_qos_request_event.source_id =
            FWK_ID_ELEMENT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);
        TEST_ASSERT_EQUAL(
            FWK_SUCCESS, process_request_event(&test_qos_request_event));
        TEST_ASSERT_EQUAL_UINT32(0U, test_delayed_response_count);
    }
}

#endif

int limits_get_handler_respond_callback(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int NumCalls)
{
    struct scmi_perf_limits_get_p2a *return_values;

    return_values = (struct scmi_perf_limits_get_p2a *)payload;

    TEST_ASSERT_EQUAL(sizeof(*return_values), size);
    TEST_ASSERT_EQUAL((int32_t)SCMI_SUCCESS, return_values->status);
    TEST_ASSERT_EQUAL(expected_range_min, return_values->range_min);
    TEST_ASSERT_EQUAL(expected_range_max, return_values->range_max);

    return FWK_SUCCESS;
}

void utest_scmi_perf_limits_get_handler_level_indexing_v4(void)
{
    int status;
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);
    fwk_id_t domain_id =
        FWK_ID_ELEMENT(FWK_MODULE_IDX_DVFS, SCMI_PERF_ELEMENT_IDX_2);
    struct scmi_perf_limits_get_a2p payload = {
        .domain_id = SCMI_PERF_ELEMENT_IDX_2,
    };

    domain_ctx_table[SCMI_PERF_ELEMENT_IDX_1].level_indexing_enabled = false;
    domain_ctx_table[payload.domain_id].level_indexing_enabled = true;
    domain_ctx_table[payload.domain_id].level_limits.minimum =
        test_dvfs_config.opps[1].level;
    domain_ctx_table[payload.domain_id].level_limits.maximum =
        test_dvfs_config.opps[4].level;

    expected_range_min = 1U;
    expected_range_max = 4U;

    expect_test_agent_id();
    expect_level_id(
        domain_id,
        domain_ctx_table[payload.domain_id].level_limits.minimum,
        1U);
    expect_level_id(
        domain_id,
        domain_ctx_table[payload.domain_id].level_limits.maximum,
        4U);

    mod_scmi_from_protocol_api_respond_Stub(
        limits_get_handler_respond_callback);
    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    status = to_protocol_api->message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PERF_LIMITS_GET],
        MOD_SCMI_PERF_LIMITS_GET);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

void utest_scmi_perf_limits_get_handler_level_indexing_v3(void)
{
    int status;
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);
    struct scmi_perf_limits_get_a2p payload = {
        .domain_id = SCMI_PERF_ELEMENT_IDX_0,
    };

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V3;
    domain_ctx_table[payload.domain_id].level_indexing_enabled = true;
    domain_ctx_table[payload.domain_id].level_limits.minimum =
        test_dvfs_config.opps[1].level;
    domain_ctx_table[payload.domain_id].level_limits.maximum =
        test_dvfs_config.opps[4].level;

    expected_range_min =
        domain_ctx_table[payload.domain_id].level_limits.minimum;
    expected_range_max =
        domain_ctx_table[payload.domain_id].level_limits.maximum;

    expect_test_agent_id();

    mod_scmi_from_protocol_api_respond_Stub(
        limits_get_handler_respond_callback);
    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    status = to_protocol_api->message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PERF_LIMITS_GET],
        MOD_SCMI_PERF_LIMITS_GET);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

int level_get_handler_respond_callback(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int NumCalls)
{
    struct scmi_perf_level_get_p2a *return_values;

    return_values = (struct scmi_perf_level_get_p2a *)payload;

    TEST_ASSERT_EQUAL(sizeof(*return_values), size);
    TEST_ASSERT_EQUAL((int32_t)SCMI_SUCCESS, return_values->status);
    TEST_ASSERT_EQUAL(expected_level, return_values->performance_level);

    return FWK_SUCCESS;
}

static void setup_pending_level_get(
    fwk_id_t service_id,
    unsigned int dvfs_idx,
    uint32_t scmi_domain_id)
{
    perf_prot_ctx.perf_ops_table[dvfs_idx].service_id = service_id;
    perf_prot_ctx.perf_ops_table[dvfs_idx].scmi_domain_id = scmi_domain_id;
}

void utest_scmi_perf_level_get_sync_level_indexing_v4(void)
{
    int status;
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);
    fwk_id_t domain_id =
        FWK_ID_ELEMENT(FWK_MODULE_IDX_DVFS, SCMI_PERF_ELEMENT_IDX_0);
    struct mod_dvfs_opp opp = test_dvfs_config.opps[2];
    struct fwk_event event = {
        .id = scmi_perf_get_level,
    };
    struct scmi_perf_event_parameters *params =
        (struct scmi_perf_event_parameters *)event.params;

    params->domain_id = domain_id;
    params->service_id = service_id;
    params->scmi_domain_id = SCMI_PERF_ELEMENT_IDX_0;

    domain_ctx_table[params->scmi_domain_id].level_indexing_enabled = true;
    expected_level = 2U;

    setup_pending_level_get(
        service_id, SCMI_PERF_ELEMENT_IDX_0, params->scmi_domain_id);

    fwk_id_get_event_idx_ExpectAnyArgsAndReturn(
        SCMI_PERF_EVENT_IDX_LEVEL_GET_REQUEST);
    fwk_id_is_equal_ExpectAnyArgsAndReturn(true);
    mod_dvfs_domain_api_get_current_opp_ExpectAndReturn(
        domain_id, NULL, FWK_SUCCESS);
    mod_dvfs_domain_api_get_current_opp_IgnoreArg_opp();
    mod_dvfs_domain_api_get_current_opp_ReturnThruPtr_opp(&opp);
    expect_test_agent_id();
    expect_level_id(domain_id, opp.level, expected_level);

    fwk_id_get_element_idx_ExpectAnyArgsAndReturn(SCMI_PERF_ELEMENT_IDX_0);
    mod_scmi_from_protocol_api_respond_Stub(level_get_handler_respond_callback);

    status = process_request_event(&event);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

void utest_scmi_perf_level_get_sync_level_indexing_v3(void)
{
    int status;
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);
    fwk_id_t domain_id =
        FWK_ID_ELEMENT(FWK_MODULE_IDX_DVFS, SCMI_PERF_ELEMENT_IDX_0);
    struct mod_dvfs_opp opp = test_dvfs_config.opps[2];
    struct fwk_event event = {
        .id = scmi_perf_get_level,
    };
    struct scmi_perf_event_parameters *params =
        (struct scmi_perf_event_parameters *)event.params;

    perf_prot_ctx.agent_version[TEST_SCMI_AGENT_IDX_0] =
        SCMI_PROTOCOL_VERSION_PERF_V3;
    params->domain_id = domain_id;
    params->service_id = service_id;
    params->scmi_domain_id = SCMI_PERF_ELEMENT_IDX_0;

    domain_ctx_table[params->scmi_domain_id].level_indexing_enabled = true;
    expected_level = opp.level;

    setup_pending_level_get(
        service_id, SCMI_PERF_ELEMENT_IDX_0, params->scmi_domain_id);

    fwk_id_get_event_idx_ExpectAnyArgsAndReturn(
        SCMI_PERF_EVENT_IDX_LEVEL_GET_REQUEST);
    fwk_id_is_equal_ExpectAnyArgsAndReturn(true);
    mod_dvfs_domain_api_get_current_opp_ExpectAndReturn(
        domain_id, NULL, FWK_SUCCESS);
    mod_dvfs_domain_api_get_current_opp_IgnoreArg_opp();
    mod_dvfs_domain_api_get_current_opp_ReturnThruPtr_opp(&opp);
    expect_test_agent_id();

    fwk_id_get_element_idx_ExpectAnyArgsAndReturn(SCMI_PERF_ELEMENT_IDX_0);
    mod_scmi_from_protocol_api_respond_Stub(level_get_handler_respond_callback);

    status = process_request_event(&event);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

void utest_scmi_perf_level_get_pending_level_indexing_v4(void)
{
    int status;
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);
    fwk_id_t domain_id =
        FWK_ID_ELEMENT(FWK_MODULE_IDX_DVFS, SCMI_PERF_ELEMENT_IDX_0);
    struct fwk_event request_event = {
        .id = scmi_perf_get_level,
    };
    struct fwk_event response_event = {
        .id = mod_dvfs_event_id_get_opp,
        .source_id = domain_id,
    };
    struct scmi_perf_event_parameters *request_params =
        (struct scmi_perf_event_parameters *)request_event.params;
    struct mod_dvfs_params_response *response_params =
        (struct mod_dvfs_params_response *)response_event.params;

    request_params->domain_id = domain_id;
    request_params->service_id = service_id;
    request_params->scmi_domain_id = SCMI_PERF_ELEMENT_IDX_0;

    response_params->status = SCMI_SUCCESS;
    response_params->performance_level = test_dvfs_config.opps[2].level;

    domain_ctx_table[request_params->scmi_domain_id].level_indexing_enabled =
        true;
    expected_level = 2U;

    setup_pending_level_get(
        service_id, SCMI_PERF_ELEMENT_IDX_0, request_params->scmi_domain_id);

    fwk_id_get_event_idx_ExpectAnyArgsAndReturn(
        SCMI_PERF_EVENT_IDX_LEVEL_GET_REQUEST);
    fwk_id_is_equal_ExpectAnyArgsAndReturn(true);
    mod_dvfs_domain_api_get_current_opp_ExpectAndReturn(
        domain_id, NULL, FWK_PENDING);
    mod_dvfs_domain_api_get_current_opp_IgnoreArg_opp();

    status = process_request_event(&request_event);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    fwk_id_is_equal_ExpectAnyArgsAndReturn(true);
    fwk_id_get_element_idx_ExpectAnyArgsAndReturn(SCMI_PERF_ELEMENT_IDX_0);
    expect_test_agent_id();
    expect_level_id(
        domain_id, response_params->performance_level, expected_level);
    fwk_id_get_element_idx_ExpectAnyArgsAndReturn(SCMI_PERF_ELEMENT_IDX_0);
    mod_scmi_from_protocol_api_respond_Stub(level_get_handler_respond_callback);

    status = process_response_event(&response_event);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

/*
 * As the dvfs_get_nth_opp function is mocked, we must manually return the
 * requested OPP
 */
int get_nth_opp_callback(
    fwk_id_t domain_id,
    size_t n,
    struct mod_dvfs_opp *opp,
    int NumCalls)
{
    *opp = test_dvfs_config.opps[n];
    return FWK_SUCCESS;
}

/*
 * Check that each of the returned levels is correct. Also, check that the
 * final returned status and number of levels is correct.
 */
int describe_levels_handler_valid_param_write_payload_callback(
    fwk_id_t service_id,
    size_t offset,
    const void *payload,
    size_t size,
    int NumCalls)
{
    if (NumCalls < TEST_OPP_COUNT) {
        struct scmi_perf_level *returned_perf_level =
            (struct scmi_perf_level *)payload;

        TEST_ASSERT_EQUAL(
            test_dvfs_config.opps[NumCalls].power,
            returned_perf_level->power_cost);
        TEST_ASSERT_EQUAL(
            test_dvfs_config.opps[NumCalls].level,
            returned_perf_level->performance_level);
        TEST_ASSERT_EQUAL(
            test_dvfs_config.latency, returned_perf_level->attributes);

    } else if (NumCalls == TEST_OPP_COUNT) {
        struct scmi_perf_describe_levels_p2a *return_values =
            (struct scmi_perf_describe_levels_p2a *)payload;
        TEST_ASSERT_EQUAL(SCMI_SUCCESS, return_values->status);
        TEST_ASSERT_EQUAL(TEST_OPP_COUNT, return_values->num_levels);

    } else {
        return FWK_E_RANGE;
    }

    return FWK_SUCCESS;
}

void utest_scmi_perf_describe_levels_handler_valid_param(void)
{
    int status;

    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);

    struct scmi_perf_describe_levels_a2p payload = {
        .domain_id = 0,
        .level_index = 0,
    };

    size_t size = UINT16_MAX;
    size_t opp_count = TEST_OPP_COUNT;
    uint16_t latency = test_dvfs_config.latency;

    /*
     * Return an arbitrarily large max_payload_size as we are just testing
     * whether the returned levels are correct and in the right order
     */
    mod_scmi_from_protocol_api_get_max_payload_size_ExpectAnyArgsAndReturn(
        FWK_SUCCESS);
    mod_scmi_from_protocol_api_get_max_payload_size_ReturnThruPtr_size(&size);

    mod_dvfs_domain_api_get_opp_count_ExpectAnyArgsAndReturn(FWK_SUCCESS);
    mod_dvfs_domain_api_get_opp_count_ReturnThruPtr_opp_count(&opp_count);

    expect_test_agent_id();

    mod_dvfs_domain_api_get_latency_ExpectAnyArgsAndReturn(FWK_SUCCESS);
    mod_dvfs_domain_api_get_latency_ReturnThruPtr_latency(&latency);

    mod_dvfs_domain_api_get_nth_opp_Stub(get_nth_opp_callback);

    mod_scmi_from_protocol_api_write_payload_Stub(
        describe_levels_handler_valid_param_write_payload_callback);

    /* Disable the previous callback for this function */
    mod_scmi_from_protocol_api_respond_Stub(NULL);
    mod_scmi_from_protocol_api_respond_ExpectAnyArgsAndReturn(FWK_SUCCESS);
    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    status = to_protocol_api->message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PERF_DESCRIBE_LEVELS],
        MOD_SCMI_PERF_DESCRIBE_LEVELS);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

/* Test the describe_levels_handler function with an invalid domain_id */
int describe_levels_handler_invalid_domain_id_respond_callback(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int NumCalls)
{
    int32_t *status = (int32_t *)payload;
    TEST_ASSERT_EQUAL((int32_t)SCMI_NOT_FOUND, *status);

    return FWK_SUCCESS;
}

void utest_scmi_perf_describe_levels_handler_invalid_domain_id(void)
{
    int status;

    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);

    struct scmi_perf_describe_levels_a2p payload = {
        .domain_id = scmi_perf_ctx.domain_count,
        .level_index = 0,
    };

    size_t size = UINT16_MAX;

    mod_scmi_from_protocol_api_get_max_payload_size_ExpectAnyArgsAndReturn(
        FWK_SUCCESS);
    mod_scmi_from_protocol_api_get_max_payload_size_ReturnThruPtr_size(&size);

    mod_scmi_from_protocol_api_respond_Stub(
        describe_levels_handler_invalid_domain_id_respond_callback);
    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    status = to_protocol_api->message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PERF_DESCRIBE_LEVELS],
        MOD_SCMI_PERF_DESCRIBE_LEVELS);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

/* Test the describe_levels_handler function with an invalid level_index */
int describe_levels_handler_invalid_level_index_respond_callback(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int NumCalls)
{
    int32_t *status = (int32_t *)payload;
    TEST_ASSERT_EQUAL((int32_t)SCMI_INVALID_PARAMETERS, *status);

    return FWK_SUCCESS;
}

void utest_scmi_perf_describe_levels_handler_invalid_level_index(void)
{
    int status;

    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);

    struct scmi_perf_describe_levels_a2p payload = {
        .domain_id = 0,
        .level_index = TEST_OPP_COUNT,
    };

    size_t size = UINT16_MAX;
    size_t opp_count = TEST_OPP_COUNT;

    mod_scmi_from_protocol_api_get_max_payload_size_ExpectAnyArgsAndReturn(
        FWK_SUCCESS);
    mod_scmi_from_protocol_api_get_max_payload_size_ReturnThruPtr_size(&size);

    mod_dvfs_domain_api_get_opp_count_ExpectAnyArgsAndReturn(FWK_SUCCESS);
    mod_dvfs_domain_api_get_opp_count_ReturnThruPtr_opp_count(&opp_count);

    expect_test_agent_id();

    mod_scmi_from_protocol_api_respond_Stub(
        describe_levels_handler_invalid_level_index_respond_callback);
    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    status = to_protocol_api->message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PERF_DESCRIBE_LEVELS],
        MOD_SCMI_PERF_DESCRIBE_LEVELS);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
/*
 * Test the scmi_perf_describe_fast_channels function with a set of valid
 * parameters
 */

int describe_fast_channels_valid_params_respond_callback(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int NumCalls)
{
    struct scmi_perf_describe_fc_p2a *return_values =
        (struct scmi_perf_describe_fc_p2a *)payload;

    TEST_ASSERT_EQUAL((int32_t)SCMI_SUCCESS, return_values->status);
    TEST_ASSERT_EQUAL(0, return_values->attributes);
    int chan_index = (uint32_t)MOD_SCMI_PERF_FAST_CHANNEL_LEVEL_GET;

#    ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
    TEST_ASSERT_EQUAL(
        (uint32_t)(FAKE_FCH0_AP_ADDRESS & ~0UL), return_values->chan_addr_low);
    TEST_ASSERT_EQUAL(
        (uint32_t)(FAKE_FCH0_AP_ADDRESS >> 32), return_values->chan_addr_high);
#    endif
    TEST_ASSERT_EQUAL(
        fast_channel_elem_size[chan_index], return_values->chan_size);

    return FWK_SUCCESS;
}

void utest_scmi_perf_describe_fast_channels_valid_params(void)
{
    int status;
#    if defined(BUILD_HAS_SCMI_PERF_FAST_CHANNELS)
    struct scmi_perf_domain_ctx domain0_ctx;
    struct fast_channel_ctx *fch0_ctx =
        &domain0_ctx.fch_ctx[MOD_SCMI_PERF_FAST_CHANNEL_LEVEL_GET];

    fch0_ctx->fch_address.target_view_address = FAKE_FCH0_AP_ADDRESS;
    fch0_ctx->fch_address.local_view_address = FAKE_FCH0_SCP_ADDRESS;
    fch0_ctx->fch_address.length = sizeof(uint32_t);

    scmi_perf_ctx.domain_ctx_table = &domain0_ctx;
#    endif
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);

    struct scmi_perf_describe_fc_a2p payload = {
        .domain_id = 0,
        .message_id = MOD_SCMI_PERF_LEVEL_GET,
    };

    mod_scmi_from_protocol_api_respond_Stub(
        describe_fast_channels_valid_params_respond_callback);
    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    status = to_protocol_api->message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PERF_DESCRIBE_FAST_CHANNEL],
        MOD_SCMI_PERF_DESCRIBE_FAST_CHANNEL);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

/*
 * Test the scmi_perf_describe_fast_channels function with an invalid
 * domain_id.
 */
int describe_fast_channels_invalid_domain_id_respond_callback(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int NumCalls)
{
    struct scmi_perf_describe_fc_p2a *return_values =
        (struct scmi_perf_describe_fc_p2a *)payload;

    TEST_ASSERT_EQUAL((int32_t)SCMI_NOT_FOUND, return_values->status);

    return FWK_SUCCESS;
}

void utest_scmi_perf_describe_fast_channels_invalid_domain_id(void)
{
    int status;

    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);

    struct scmi_perf_describe_fc_a2p payload = {
        .domain_id = scmi_perf_ctx.domain_count,
        .message_id = MOD_SCMI_PERF_LEVEL_GET,
    };

    mod_scmi_from_protocol_api_respond_Stub(
        describe_fast_channels_invalid_domain_id_respond_callback);
    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    status = to_protocol_api->message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PERF_DESCRIBE_FAST_CHANNEL],
        MOD_SCMI_PERF_DESCRIBE_FAST_CHANNEL);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

/*
 * Test the scmi_perf_describe_fast_channels function with an invalid
 * message_id.
 */

int describe_fast_channels_invalid_message_id_respond_callback(
    fwk_id_t service_id,
    const void *payload,
    size_t size,
    int NumCalls)
{
    struct scmi_perf_describe_fc_p2a *return_values =
        (struct scmi_perf_describe_fc_p2a *)payload;

    TEST_ASSERT_EQUAL((int32_t)SCMI_NOT_FOUND, return_values->status);

    return FWK_SUCCESS;
}

void utest_scmi_perf_describe_fast_channels_invalid_message_id(void)
{
    int status;

    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);

    struct scmi_perf_describe_fc_a2p payload = {
        .domain_id = 0,
        .message_id = MOD_SCMI_PERF_COMMAND_COUNT,
    };

    mod_scmi_from_protocol_api_respond_Stub(
        describe_fast_channels_invalid_message_id_respond_callback);
    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_SUCCESS);

    status = to_protocol_api->message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PERF_DESCRIBE_FAST_CHANNEL],
        MOD_SCMI_PERF_DESCRIBE_FAST_CHANNEL);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}
#endif

/*
 * Test the find_opp_for_level function with a valid level, without
 * use_nearest.
 */
void utest_find_opp_for_level_valid_level(void)
{
    int status;
    uint32_t valid_level = test_dvfs_config.opps[1].level;

    struct perf_opp_table opp_table = {
        .opps = test_dvfs_config.opps,
        .opp_count = TEST_OPP_COUNT,
    };

    struct mod_scmi_perf_level_limits level_limits = {
        .minimum = test_dvfs_config.opps[0].level,
        .maximum = test_dvfs_config.opps[TEST_OPP_COUNT - 1].level,
    };

    struct scmi_perf_domain_ctx domain_ctx = {
        .level_limits = level_limits,
        .opp_table = &opp_table,
    };

    status = find_opp_for_level(&domain_ctx, &valid_level, false);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(opp_table.opps[1].level, valid_level);
}

/*
 * Test the find_opp_for_level function with an invalid level, without
 * use_nearest.
 */
void utest_find_opp_for_level_invalid_level(void)
{
    int status;
    uint32_t invalid_level = test_dvfs_config.opps[1].level + 1000000UL;

    struct perf_opp_table opp_table = {
        .opps = test_dvfs_config.opps,
        .opp_count = TEST_OPP_COUNT,
    };

    struct mod_scmi_perf_level_limits level_limits = {
        .minimum = test_dvfs_config.opps[0].level,
        .maximum = test_dvfs_config.opps[TEST_OPP_COUNT - 1].level,
    };

    struct scmi_perf_domain_ctx domain_ctx = {
        .level_limits = level_limits,
        .opp_table = &opp_table,
    };

    status = find_opp_for_level(&domain_ctx, &invalid_level, false);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

/*
 * Test the find_opp_for_level function with use_nearest. In this case, expect
 * an OPP to be found for any level.
 */
void utest_find_opp_for_level_use_nearest(void)
{
    int status;

    struct perf_opp_table opp_table = {
        .opps = test_dvfs_config.opps,
        .opp_count = TEST_OPP_COUNT,
    };

    struct mod_scmi_perf_level_limits level_limits = {
        .minimum = test_dvfs_config.opps[0].level,
        .maximum = test_dvfs_config.opps[TEST_OPP_COUNT - 1].level,
    };

    struct scmi_perf_domain_ctx domain_ctx = {
        .level_limits = level_limits,
        .opp_table = &opp_table,
    };

    uint32_t approximate_level = level_limits.maximum + 1000000UL;

    status = find_opp_for_level(&domain_ctx, &approximate_level, true);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(level_limits.maximum, approximate_level);
}

/*
 * Test the validate_new_limits function with a valid set of limits, without
 * approximating the level.
 */
void utest_validate_new_limits_valid_limits(void)
{
    int status;

    struct perf_opp_table opp_table = {
        .opps = test_dvfs_config.opps,
        .opp_count = TEST_OPP_COUNT,
    };

    struct mod_scmi_perf_level_limits level_limits = {
        .minimum = test_dvfs_config.opps[0].level,
        .maximum = test_dvfs_config.opps[TEST_OPP_COUNT - 1].level,
    };

    struct scmi_perf_domain_ctx domain_ctx = {
        .level_limits = level_limits,
        .opp_table = &opp_table,
    };

    struct mod_scmi_perf_level_limits valid_level_limits = {
        .minimum = test_dvfs_config.opps[1].level,
        .maximum = test_dvfs_config.opps[TEST_OPP_COUNT - 1].level,
    };

    status = validate_new_limits(&domain_ctx, &valid_level_limits);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

/*
 * Test the validate_new_limits function with an invalid set of limits, without
 * approximating the level.
 */
void utest_validate_new_limits_invalid_limits(void)
{
    int status;

    struct perf_opp_table opp_table = {
        .opps = test_dvfs_config.opps,
        .opp_count = TEST_OPP_COUNT,
    };

    struct mod_scmi_perf_level_limits level_limits = {
        .minimum = test_dvfs_config.opps[0].level,
        .maximum = test_dvfs_config.opps[TEST_OPP_COUNT - 1].level,
    };

    struct scmi_perf_domain_ctx domain_ctx = {
        .level_limits = level_limits,
        .opp_table = &opp_table,
    };

    struct mod_scmi_perf_level_limits invalid_level_limits = {
        .minimum = test_dvfs_config.opps[0].level + 1000000UL,
        .maximum = test_dvfs_config.opps[TEST_OPP_COUNT - 1].level,
    };

    status = validate_new_limits(&domain_ctx, &invalid_level_limits);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

/*
 * Test the validate_new_limits function, approximating the level. In this
 * case, expect any set of limits to succeed.
 */
void utest_validate_new_limits_approximate_level(void)
{
    int status;

    struct fwk_module_config config_scmi_perf_approximate_level = {
        .data = &((struct mod_scmi_perf_config){
            .domains = &domains,
            .perf_doms_count = FWK_ARRAY_SIZE(domains),
            .approximate_level = true,
        }),
    };

    scmi_perf_ctx.config = config_scmi_perf_approximate_level.data;

    struct perf_opp_table opp_table = {
        .opps = test_dvfs_config.opps,
        .opp_count = TEST_OPP_COUNT,
    };
    struct mod_scmi_perf_level_limits level_limits = {
        .minimum = test_dvfs_config.opps[0].level - 1000000UL,
        .maximum = test_dvfs_config.opps[TEST_OPP_COUNT - 1].level + 1000000UL,
    };

    struct scmi_perf_domain_ctx domain_ctx = {
        .level_limits = level_limits,
        .opp_table = &opp_table,
    };

    status = validate_new_limits(&domain_ctx, &level_limits);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

void utest_scmi_perf_message_handler_bad_message_id(void)
{
    int status;
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);
    struct scmi_protocol_version_p2a payload = { 0 };

    mod_scmi_from_protocol_api_respond_Stub(
        version_handler_respond_callback_fail);

    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_NOT_SUPPORTED);

    return_status = SCMI_NOT_SUPPORTED;

    status = scmi_perf_message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PROTOCOL_VERSION],
        MOD_SCMI_PERF_DESCRIBE_FAST_CHANNEL);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

void utest_scmi_perf_message_handler_not_found(void)
{
    int status;
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, TEST_SCMI_AGENT_IDX_0);
    struct scmi_protocol_version_p2a payload = { 0 };

    mod_scmi_from_protocol_api_respond_Stub(
        version_handler_respond_callback_fail);

    mod_scmi_from_protocol_api_scmi_frame_validation_ExpectAnyArgsAndReturn(
        SCMI_NOT_FOUND);

    return_status = SCMI_NOT_FOUND;

    status = scmi_perf_message_handler(
        (fwk_id_t)MOD_SCMI_PROTOCOL_ID_PERF,
        service_id,
        (const uint32_t *)&payload,
        payload_size_table[MOD_SCMI_PROTOCOL_VERSION],
        FWK_ARRAY_SIZE(handler_table));

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

int scmi_perf_protocol_ops_test_main(void)
{
    UNITY_BEGIN();

    RUN_TEST(utest_scmi_perf_process_bind_request_protocol_api);

    RUN_TEST(utest_scmi_perf_protocol_version_handler);
    RUN_TEST(utest_scmi_perf_protocol_attributes_handler);

    RUN_TEST(utest_scmi_perf_protocol_message_attributes_handler_valid_param);
    RUN_TEST(utest_scmi_perf_protocol_message_attributes_handler_invalid_param);

    RUN_TEST(utest_scmi_perf_domain_attributes_handler_valid_param);
#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
    RUN_TEST(utest_scmi_perf_domain_attributes_async_qos_supported);
    RUN_TEST(utest_scmi_perf_domain_attributes_async_qos_unsupported);
    RUN_TEST(utest_scmi_perf_domain_attributes_async_qos_missing_discovery_api);
#endif
    RUN_TEST(utest_scmi_perf_domain_attributes_handler_level_indexing_v4);
    RUN_TEST(utest_scmi_perf_domain_attributes_handler_level_indexing_v3);
    RUN_TEST(utest_scmi_perf_domain_attributes_handler_invalid_param);
#if (SCMI_PROTOCOL_VERSION_PERF_V4 > 0x20000)
    RUN_TEST(utest_scmi_perf_domain_name_get_handler_valid_param);
    RUN_TEST(utest_scmi_perf_domain_name_get_handler_invalid_param);
#endif
#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
    RUN_TEST(utest_scmi_perf_qos_capability_subtypes_invalid_domain);
    RUN_TEST(utest_scmi_perf_qos_capability_subtypes_unauthorized_agent);
    RUN_TEST(utest_scmi_perf_qos_capability_subtypes_unsupported_version);
    RUN_TEST(utest_scmi_perf_qos_capability_subtypes_invalid_type);
    RUN_TEST(utest_scmi_perf_qos_capability_subtypes_success);
    RUN_TEST(utest_scmi_perf_qos_attributes_success);
    RUN_TEST(utest_scmi_perf_qos_attributes_unauthorized_agent);
    RUN_TEST(utest_scmi_perf_qos_attributes_no_qos_domain);
    RUN_TEST(utest_scmi_perf_qos_attributes_zero_subtype);
    RUN_TEST(utest_scmi_perf_qos_attributes_invalid_domain);
    RUN_TEST(utest_scmi_perf_qos_attributes_unsupported_version);
    RUN_TEST(utest_scmi_perf_qos_attributes_invalid_reserved_bits);
    RUN_TEST(utest_scmi_perf_qos_attributes_invalid_type);
    RUN_TEST(utest_scmi_perf_qos_attributes_invalid_subtype);
    RUN_TEST(utest_scmi_perf_qos_attributes_not_found);
    RUN_TEST(utest_scmi_perf_qos_attributes_generic_error);
    RUN_TEST(utest_scmi_perf_qos_attributes_null_name);
    RUN_TEST(utest_scmi_perf_qos_attributes_long_name);
    RUN_TEST(utest_scmi_perf_qos_config_get_success);
    RUN_TEST(utest_scmi_perf_qos_config_get_unauthorized_agent);
    RUN_TEST(utest_scmi_perf_qos_config_get_invalid_domain);
    RUN_TEST(utest_scmi_perf_qos_config_get_agent_lookup_failure);
    RUN_TEST(utest_scmi_perf_qos_config_get_agent_id_out_of_range);
    RUN_TEST(utest_scmi_perf_qos_config_get_unsupported_version);
    RUN_TEST(utest_scmi_perf_qos_config_get_reserved_type_bits);
    RUN_TEST(utest_scmi_perf_qos_config_get_reserved_subtype_bits);
    RUN_TEST(utest_scmi_perf_qos_config_get_zero_type);
    RUN_TEST(utest_scmi_perf_qos_config_get_multiple_types);
    RUN_TEST(utest_scmi_perf_qos_config_get_multiple_subtypes);
    RUN_TEST(utest_scmi_perf_qos_config_get_zero_subtype_success);
    RUN_TEST(utest_scmi_perf_qos_config_get_missing_qos_domain);
    RUN_TEST(utest_scmi_perf_qos_config_get_not_found);
    RUN_TEST(utest_scmi_perf_qos_config_get_agent_range_error);
    RUN_TEST(utest_scmi_perf_qos_config_get_generic_error);
    RUN_TEST(utest_scmi_perf_qos_config_set_success);
    RUN_TEST(utest_scmi_perf_qos_config_set_unauthorized_agent);
    RUN_TEST(utest_scmi_perf_qos_config_set_sync_ignore_delayed_response);
    RUN_TEST(utest_scmi_perf_qos_config_set_min_max);
    RUN_TEST(utest_scmi_perf_qos_config_set_below_min);
    RUN_TEST(utest_scmi_perf_qos_config_set_above_max);
    RUN_TEST(utest_scmi_perf_qos_config_set_invalid_domain);
    RUN_TEST(utest_scmi_perf_qos_config_set_agent_lookup_failure);
    RUN_TEST(utest_scmi_perf_qos_config_set_invalid_agent);
    RUN_TEST(utest_scmi_perf_qos_config_set_unsupported_version);
    RUN_TEST(utest_scmi_perf_qos_config_set_unsupported_capability);
    RUN_TEST(utest_scmi_perf_qos_config_set_api_param_error);
    RUN_TEST(utest_scmi_perf_qos_config_set_missing_qos_domain);
    RUN_TEST(utest_scmi_perf_qos_config_set_api_failure);
    RUN_TEST(utest_scmi_perf_qos_config_set_invalid_flags);
    RUN_TEST(utest_scmi_perf_qos_config_set_domain_reset);
    RUN_TEST(utest_scmi_perf_qos_config_set_sibling_reset);
    RUN_TEST(utest_scmi_perf_qos_config_set_platform_reset);
    RUN_TEST(utest_scmi_perf_qos_config_set_reset_precedence);
    RUN_TEST(utest_scmi_perf_qos_config_set_reset_status_mapping);
    RUN_TEST(utest_scmi_perf_qos_config_set_async_accept);
    RUN_TEST(utest_scmi_perf_qos_config_set_async_completion);
    RUN_TEST(utest_scmi_perf_qos_config_set_async_completion_ignored);
    RUN_TEST(utest_scmi_perf_qos_config_set_async_completion_response_failure);
    RUN_TEST(utest_scmi_perf_qos_config_set_async_unsupported);
    RUN_TEST(utest_scmi_perf_qos_config_set_async_platform_reset_unsupported);
    RUN_TEST(utest_scmi_perf_qos_config_set_async_busy);
    RUN_TEST(utest_scmi_perf_qos_config_set_validation_precedes_busy);
    RUN_TEST(utest_scmi_perf_qos_config_set_async_missing_discovery_api);
    RUN_TEST(utest_scmi_perf_qos_config_set_sync_when_async_unsupported);
    RUN_TEST(utest_scmi_perf_qos_config_set_async_event_queue_failure);
    RUN_TEST(utest_scmi_perf_qos_config_set_async_resets);
    RUN_TEST(utest_scmi_perf_qos_config_set_async_reset_failure);
    RUN_TEST(
        utest_scmi_perf_qos_config_set_async_reset_ignore_delayed_response);
#endif

    RUN_TEST(utest_scmi_perf_limits_get_handler_level_indexing_v4);
    RUN_TEST(utest_scmi_perf_limits_get_handler_level_indexing_v3);
    RUN_TEST(utest_scmi_perf_level_get_sync_level_indexing_v4);
    RUN_TEST(utest_scmi_perf_level_get_sync_level_indexing_v3);
    RUN_TEST(utest_scmi_perf_level_get_pending_level_indexing_v4);

    RUN_TEST(utest_scmi_perf_describe_levels_handler_valid_param);
    RUN_TEST(utest_scmi_perf_describe_levels_handler_invalid_domain_id);
    RUN_TEST(utest_scmi_perf_describe_levels_handler_invalid_level_index);

#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
    RUN_TEST(utest_scmi_perf_describe_fast_channels_valid_params);
    RUN_TEST(utest_scmi_perf_describe_fast_channels_invalid_domain_id);
    RUN_TEST(utest_scmi_perf_describe_fast_channels_invalid_message_id);
#else
    RUN_TEST(utest_scmi_perf_message_handler_bad_message_id);
    RUN_TEST(utest_scmi_perf_message_handler_not_found);
#endif

    RUN_TEST(utest_find_opp_for_level_valid_level);
    RUN_TEST(utest_find_opp_for_level_invalid_level);
    RUN_TEST(utest_find_opp_for_level_use_nearest);

    RUN_TEST(utest_validate_new_limits_valid_limits);
    RUN_TEST(utest_validate_new_limits_invalid_limits);
    RUN_TEST(utest_validate_new_limits_approximate_level);

#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
#endif

    return UNITY_END();
}

#if !defined(TEST_ON_TARGET)
int main(void)
{
    return scmi_perf_protocol_ops_test_main();
}
#endif
