/*
 * Arm SCP/MCP Software
 * Copyright (c) 2022-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "scp_unity.h"
#include "unity.h"

#ifdef TEST_ON_TARGET
#    include <fwk_id.h>
#    include <fwk_module.h>
#else

#    include <Mockfwk_id.h>
#    include <Mockfwk_module.h>
#endif

#include <Mockmod_scmi_extra.h>

#include <internal/mod_scmi.h>

#include <mod_scmi.h>

#include <fwk_element.h>
#include <fwk_macros.h>

#include UNIT_TEST_SRC
#include <mod_scmi_base.c>

#define BUILD_HAS_BASE_PROTOCOL

#define FAKE_MODULE_ID FWK_MODULE_IDX_SCMI

enum fake_services {
    FAKE_SERVICE_IDX_PSCI,
    FAKE_SERVICE_IDX_OSPM,
    FAKE_SERVICE_IDX_OSPM_P2A,
    FAKE_SERVICE_IDX_COUNT,
};

#define FAKE_API_IDX_SCMI_TRANSPORT 0x3
#define FAKE_SCMI_AGENT_IDX_PSCI    0x6
#define FAKE_SCMI_AGENT_IDX_OSPM    0x7

static const struct fwk_element element_table[] = {
    [FAKE_SERVICE_IDX_PSCI] = {
        .name = "PSCI",
        .data = &(struct mod_scmi_service_config) {
            .transport_id = FWK_ID_ELEMENT_INIT(
                FAKE_MODULE_ID,
                FAKE_SERVICE_IDX_PSCI),
            .transport_api_id = FWK_ID_API_INIT(
                FAKE_MODULE_ID,
                FAKE_API_IDX_SCMI_TRANSPORT),
            .scmi_agent_id = (unsigned int) FAKE_SCMI_AGENT_IDX_PSCI,
            .scmi_p2a_id = FWK_ID_NONE_INIT,
        },
    },

    [FAKE_SERVICE_IDX_OSPM] = {
        .name = "OSPM-A2P-0",
        .data = &(struct mod_scmi_service_config) {
            .transport_id = FWK_ID_ELEMENT_INIT(
                FAKE_MODULE_ID,
                FAKE_SERVICE_IDX_OSPM),
            .transport_api_id = FWK_ID_API_INIT(
                FAKE_MODULE_ID,
                FAKE_API_IDX_SCMI_TRANSPORT),
            .scmi_agent_id = (unsigned int) FAKE_SCMI_AGENT_IDX_OSPM,
            .scmi_p2a_id = FWK_ID_ELEMENT_INIT(
                FAKE_MODULE_ID,
                FAKE_SERVICE_IDX_OSPM_P2A),
        },
    },

    [FAKE_SERVICE_IDX_OSPM_P2A] = {
        .name = "OSPM-P2A-0",
        .data = &(struct mod_scmi_service_config) {
            .transport_id = FWK_ID_ELEMENT_INIT(
                FAKE_MODULE_ID,
                FAKE_SERVICE_IDX_OSPM_P2A),
            .transport_api_id = FWK_ID_API_INIT(
                FAKE_MODULE_ID,
                FAKE_API_IDX_SCMI_TRANSPORT),
            .scmi_agent_id = (unsigned int) FAKE_SCMI_AGENT_IDX_OSPM,
            .scmi_p2a_id = FWK_ID_NONE_INIT,
        },
    },

    [FAKE_SERVICE_IDX_COUNT] = { 0 },

};

static const struct mod_scmi_agent agent_table[] = {
    [FAKE_SCMI_AGENT_IDX_OSPM] = {
        .type = SCMI_AGENT_TYPE_OSPM,
        .name = "OSPM",
    },
    [FAKE_SCMI_AGENT_IDX_PSCI] = {
        .type = SCMI_AGENT_TYPE_PSCI,
        .name = "PSCI",
    },
};

static const struct fwk_element *get_element_table(fwk_id_t module_id)
{
    return element_table;
}

struct fwk_module_config config_scmi = {
    .data =
        &(struct mod_scmi_config){
            .protocol_count_max = 6,
            .agent_count = FWK_ARRAY_SIZE(agent_table) - 1,
            .agent_table = agent_table,
            .vendor_identifier = "arm",
            .sub_vendor_identifier = "arm",
        },

    .elements = FWK_MODULE_DYNAMIC_ELEMENTS(get_element_table),
};

struct mod_scmi_to_protocol_api to_protocol_api = {
    .get_scmi_protocol_id = test_get_scmi_protocol_id,
    .message_handler = &test_mod_scmi_message_handler,
#ifdef BUILD_HAS_SCMI_NOTIFICATIONS
    .notification_handler = &test_mod_scmi_message_handler,
#endif
};

static struct mod_scmi_to_transport_api to_transport_api = {
    .get_secure = mod_scmi_to_transport_api_get_secure,
    .get_max_payload_size = mod_scmi_to_transport_api_get_max_payload_size,
    .get_message_header = mod_scmi_to_transport_api_get_message_header,
    .get_payload = mod_scmi_to_transport_api_get_payload,
    .write_payload = mod_scmi_to_transport_api_write_payload,
    .respond = mod_scmi_to_transport_api_respond,
    .transmit = mod_scmi_to_transport_api_transmit,
    .release_transport_channel_lock =
        mod_scmi_to_transport_api_release_transport_channel_lock,
};

static const struct mod_scmi_from_protocol_api from_protocol_api = {
    .get_agent_count = mod_scmi_from_protocol_get_agent_count,
    .get_agent_id = mod_scmi_from_protocol_get_agent_id,
    .get_agent_type = mod_scmi_from_protocol_get_agent_type,
    .get_max_payload_size = mod_scmi_from_protocol_get_max_payload_size,
    .write_payload = mod_scmi_from_protocol_write_payload,
    .respond = mod_scmi_from_protocol_respond,
    .delayed_response = delayed_response,
    .scmi_message_validation = mod_scmi_from_protocol_scmi_message_validation,
    .notify = mod_scmi_from_protocol_notify,
};

static fwk_id_t expected_delayed_channel_id;
static uint32_t expected_delayed_message_header;
static const void *expected_delayed_payload;
static size_t expected_delayed_payload_size;
static int delayed_transmit_status;

static int delayed_transmit_callback(
    fwk_id_t channel_id,
    uint32_t message_header,
    const void *payload,
    size_t size,
    bool request_ack_by_interrupt)
{
    TEST_ASSERT_EQUAL_MEMORY(
        &expected_delayed_channel_id, &channel_id, sizeof(fwk_id_t));
    TEST_ASSERT_EQUAL_HEX32(expected_delayed_message_header, message_header);
    TEST_ASSERT_EQUAL_PTR(expected_delayed_payload, payload);
    TEST_ASSERT_EQUAL(expected_delayed_payload_size, size);
    TEST_ASSERT_FALSE(request_ack_by_interrupt);

    return delayed_transmit_status;
}

static bool test_fwk_id_is_type(
    fwk_id_t id,
    enum fwk_id_type type,
    int cmock_num_calls)
{
    (void)cmock_num_calls;
    return id.common.type == (uint32_t)type;
}

static bool test_fwk_id_is_equal(
    fwk_id_t left,
    fwk_id_t right,
    int cmock_num_calls)
{
    (void)cmock_num_calls;
    return left.value == right.value;
}

static unsigned int test_fwk_id_get_module_idx(fwk_id_t id, int cmock_num_calls)
{
    (void)cmock_num_calls;
    return id.common.module_idx;
}

static unsigned int test_fwk_id_get_element_idx(
    fwk_id_t id,
    int cmock_num_calls)
{
    (void)cmock_num_calls;
    return id.element.element_idx;
}

static void stub_id_functions(void)
{
#if !defined(TEST_ON_TARGET)
    fwk_id_is_type_Stub(test_fwk_id_is_type);
    fwk_id_is_equal_Stub(test_fwk_id_is_equal);
    fwk_id_get_module_idx_Stub(test_fwk_id_get_module_idx);
    fwk_id_get_element_idx_Stub(test_fwk_id_get_element_idx);
#endif
}

void setUp(void)
{
    struct scmi_service_ctx *ctx;
    const struct mod_scmi_to_transport_api *transport_api = &to_transport_api;
    scmi_ctx.config = (struct mod_scmi_config *)config_scmi.data;
    scmi_ctx.protocol_table = fwk_mm_calloc(
        scmi_ctx.config->protocol_count_max +
            PROTOCOL_TABLE_RESERVED_ENTRIES_COUNT,
        sizeof(scmi_ctx.protocol_table[0]));
    scmi_ctx.protocol_table[PROTOCOL_TABLE_BASE_PROTOCOL_IDX].message_handler =
        scmi_base_message_handler;
#ifdef BUILD_HAS_SCMI_NOTIFICATIONS
    scmi_ctx.protocol_table[PROTOCOL_TABLE_BASE_PROTOCOL_IDX]
        .notification_handler = test_mod_scmi_message_handler;
#endif
    scmi_ctx.service_ctx_table = fwk_mm_calloc(
        FAKE_SERVICE_IDX_COUNT, sizeof(scmi_ctx.service_ctx_table[0]));
    scmi_ctx.scmi_protocol_id_to_idx[MOD_SCMI_PROTOCOL_ID_BASE] =
        PROTOCOL_TABLE_BASE_PROTOCOL_IDX;

    scmi_base_set_shared_ctx(&scmi_ctx);
    scmi_base_set_api(&from_protocol_api);

    ctx = &scmi_ctx.service_ctx_table[FAKE_SERVICE_IDX_PSCI];
    ctx->config =
        (struct mod_scmi_service_config *)element_table[FAKE_SERVICE_IDX_PSCI]
            .data;
    ctx->transport_api = transport_api;
    ctx->transport_id = ctx->config->transport_id;
    ctx->respond = transport_api->respond;
    ctx->transmit = transport_api->transmit;

    ctx = &scmi_ctx.service_ctx_table[FAKE_SERVICE_IDX_OSPM];
    ctx->config =
        (struct mod_scmi_service_config *)element_table[FAKE_SERVICE_IDX_OSPM]
            .data;
    ctx->transport_api = transport_api;
    ctx->transport_id = ctx->config->transport_id;
    ctx->respond = transport_api->respond;
    ctx->transmit = transport_api->transmit;

    ctx = &scmi_ctx.service_ctx_table[FAKE_SERVICE_IDX_OSPM_P2A];
    ctx->config = (struct mod_scmi_service_config *)
                      element_table[FAKE_SERVICE_IDX_OSPM_P2A]
                          .data;
    ctx->transport_api = transport_api;
    ctx->transport_id = ctx->config->transport_id;
    ctx->respond = transport_api->respond;
    ctx->transmit = transport_api->transmit;

    expected_delayed_channel_id = FWK_ID_NONE;
    expected_delayed_message_header = 0U;
    expected_delayed_payload = NULL;
    expected_delayed_payload_size = 0U;
    delayed_transmit_status = FWK_SUCCESS;
}

void tearDown(void)
{
}

void test_function_get_max_payload_size_invalid_param(void)
{
    int status;

    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(FAKE_MODULE_ID, FAKE_SERVICE_IDX_OSPM);

    status = get_max_payload_size(service_id, NULL);
    TEST_ASSERT_EQUAL(status, FWK_E_PARAM);
}

void test_function_get_max_payload_size_valid_param(void)
{
    int status;
    size_t size;

    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(FAKE_MODULE_ID, FAKE_SERVICE_IDX_OSPM);
#if !defined(TEST_ON_TARGET)
    fwk_id_get_element_idx_ExpectAndReturn(service_id, FAKE_SERVICE_IDX_OSPM);
#endif

    mod_scmi_to_transport_api_get_max_payload_size_ExpectAnyArgsAndReturn(
        FWK_SUCCESS);

    status = get_max_payload_size(service_id, &size);

    TEST_ASSERT_EQUAL(status, FWK_SUCCESS);
}

void test_function_scmi_base_discover_sub_vendor_handler(void)
{
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(FAKE_MODULE_ID, FAKE_SERVICE_IDX_OSPM);

#if !defined(TEST_ON_TARGET)
    fwk_id_get_element_idx_ExpectAndReturn(service_id, FAKE_SERVICE_IDX_OSPM);
    fwk_module_get_element_name_ExpectAndReturn(service_id, "OSPM");
#endif

    mod_scmi_from_protocol_respond_ExpectAnyArgsAndReturn(FWK_SUCCESS);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, scmi_base_discover_sub_vendor_handler(service_id, NULL));
}

void test_send_to_message_handler(void)
{
    int status;
    struct scmi_protocol *protocol;
    struct scmi_service_ctx ctx;

    uint32_t payload = FWK_SUCCESS;

    struct fwk_event event = {
        .source_id = FWK_ID_NONE,
        .target_id = FWK_ID_ELEMENT_INIT(FAKE_MODULE_ID, FAKE_SERVICE_IDX_OSPM),
        .id = FWK_ID_NONE,
    };

    ctx.scmi_message_id = 0x00;
    ctx.scmi_message_type = MOD_SCMI_MESSAGE_TYPE_COMMAND;
    ctx.scmi_protocol_id = 0x12;
    protocol = &scmi_ctx.protocol_table[PROTOCOL_TABLE_BASE_PROTOCOL_IDX];

    mod_scmi_from_protocol_scmi_message_validation_ExpectAndReturn(
        MOD_SCMI_PROTOCOL_ID_BASE,
        event.target_id,
        &payload,
        sizeof(payload),
        ctx.scmi_message_id,
        base_payload_size_table,
        (unsigned int)MOD_SCMI_BASE_COMMAND_COUNT,
        base_handler_table,
        FWK_SUCCESS);
    mod_scmi_from_protocol_respond_ExpectAnyArgsAndReturn(FWK_SUCCESS);

    test_mod_scmi_notification_message_handler_ExpectAnyArgsAndReturn(
        FWK_SUCCESS);
    status = send_to_message_handler(
        &ctx, protocol, (const uint32_t *)&payload, sizeof(payload), &event);
    TEST_ASSERT_EQUAL(status, FWK_SUCCESS);
}

void test_send_to_notification_handler(void)
{
    int status;
    struct scmi_protocol *protocol;
    struct scmi_service_ctx ctx;

    uint32_t payload = FWK_SUCCESS;

    struct fwk_event event = {
        .source_id = FWK_ID_NONE,
        .target_id = FWK_ID_ELEMENT_INIT(FAKE_MODULE_ID, FAKE_SERVICE_IDX_OSPM),
        .id = FWK_ID_NONE,
    };

    ctx.scmi_message_id = 0x00;
    ctx.scmi_message_type = MOD_SCMI_MESSAGE_TYPE_NOTIFICATION;
    ctx.scmi_protocol_id = 0x12;
    protocol = &scmi_ctx.protocol_table[PROTOCOL_TABLE_BASE_PROTOCOL_IDX];

    mod_scmi_from_protocol_scmi_message_validation_ExpectAndReturn(
        MOD_SCMI_PROTOCOL_ID_BASE,
        event.target_id,
        &payload,
        sizeof(payload),
        ctx.scmi_message_id,
        base_payload_size_table,
        (unsigned int)MOD_SCMI_BASE_COMMAND_COUNT,
        base_handler_table,
        FWK_SUCCESS);
    mod_scmi_from_protocol_respond_ExpectAnyArgsAndReturn(FWK_SUCCESS);

    test_mod_scmi_notification_message_handler_ExpectAnyArgsAndReturn(
        FWK_SUCCESS);
    status = send_to_message_handler(
        &ctx, protocol, (const uint32_t *)&payload, sizeof(payload), &event);
    TEST_ASSERT_EQUAL(status, FWK_SUCCESS);
}

void test_message_validation_invalid_params(void)
{
    int status;
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(FAKE_MODULE_ID, FAKE_SERVICE_IDX_OSPM);
    struct scmi_base_discover_list_protocols_a2p payload = { 0 };
    size_t payload_size = sizeof(struct scmi_base_discover_list_protocols_a2p);
    size_t message_id = MOD_SCMI_BASE_DISCOVER_LIST_PROTOCOLS;

    status = scmi_message_validation(
        MOD_SCMI_MESSAGE_ID_ATTRIBUTE,
        service_id,
        (const uint32_t *)&payload,
        payload_size,
        message_id,
        base_payload_size_table,
        MOD_SCMI_BASE_COMMAND_COUNT,
        base_handler_table);
    TEST_ASSERT_EQUAL(status, SCMI_INVALID_PARAMETERS);
}

void test_message_validation_not_found(void)
{
    int status;
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(FAKE_MODULE_ID, FAKE_SERVICE_IDX_OSPM);
    struct scmi_base_discover_list_protocols_a2p payload = { 0 };
    size_t payload_size = sizeof(struct scmi_base_discover_list_protocols_a2p);
    size_t message_id = MOD_SCMI_BASE_RESET_AGENT_CONFIG + 1;

    status = scmi_message_validation(
        MOD_SCMI_PROTOCOL_ID_BASE,
        service_id,
        (const uint32_t *)&payload,
        payload_size,
        message_id,
        base_payload_size_table,
        MOD_SCMI_BASE_COMMAND_COUNT,
        base_handler_table);
    TEST_ASSERT_EQUAL(status, SCMI_NOT_FOUND);
}

void test_message_validation_protocol_error(void)
{
    int status;
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(FAKE_MODULE_ID, FAKE_SERVICE_IDX_OSPM);
    struct scmi_base_discover_list_protocols_a2p payload = { 0 };
    size_t payload_size = 0;
    size_t message_id = MOD_SCMI_BASE_DISCOVER_LIST_PROTOCOLS;

    status = scmi_message_validation(
        MOD_SCMI_PROTOCOL_ID_BASE,
        service_id,
        (const uint32_t *)&payload,
        payload_size,
        message_id,
        base_payload_size_table,
        MOD_SCMI_BASE_COMMAND_COUNT,
        base_handler_table);
    TEST_ASSERT_EQUAL(status, SCMI_PROTOCOL_ERROR);
}

void test_message_validation_success(void)
{
    int status;
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(FAKE_MODULE_ID, FAKE_SERVICE_IDX_OSPM);
    struct scmi_base_discover_list_protocols_a2p payload = { 0 };
    size_t payload_size = sizeof(struct scmi_base_discover_list_protocols_a2p);
    size_t message_id = MOD_SCMI_BASE_DISCOVER_LIST_PROTOCOLS;

    status = scmi_message_validation(
        MOD_SCMI_PROTOCOL_ID_BASE,
        service_id,
        (const uint32_t *)&payload,
        payload_size,
        message_id,
        base_payload_size_table,
        MOD_SCMI_BASE_COMMAND_COUNT,
        base_handler_table);

    TEST_ASSERT_EQUAL(status, SCMI_SUCCESS);
}

void test_delayed_response_success(void)
{
    const uint32_t payload[] = { 0U, 1U, 2U };
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, FAKE_SERVICE_IDX_OSPM);
    struct scmi_service_ctx *ctx =
        &scmi_ctx.service_ctx_table[FAKE_SERVICE_IDX_OSPM];
    struct scmi_service_ctx *p2a_ctx =
        &scmi_ctx.service_ctx_table[FAKE_SERVICE_IDX_OSPM_P2A];

    ctx->scmi_token = UINT16_C(0x3FF);
    ctx->scmi_protocol_id = MOD_SCMI_PROTOCOL_ID_PERF;
    ctx->scmi_message_id = 0x20U;
    p2a_ctx->transmit = delayed_transmit_callback;

    expected_delayed_channel_id = p2a_ctx->transport_id;
    expected_delayed_message_header = UINT32_C(0x0FFC4E20);
    expected_delayed_payload = payload;
    expected_delayed_payload_size = sizeof(payload);

    stub_id_functions();

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, delayed_response(service_id, payload, sizeof(payload)));
}

void test_delayed_response_transport_failure(void)
{
    const uint32_t payload = 0U;
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, FAKE_SERVICE_IDX_OSPM);
    struct scmi_service_ctx *ctx =
        &scmi_ctx.service_ctx_table[FAKE_SERVICE_IDX_OSPM];
    struct scmi_service_ctx *p2a_ctx =
        &scmi_ctx.service_ctx_table[FAKE_SERVICE_IDX_OSPM_P2A];

    p2a_ctx->transmit = delayed_transmit_callback;
    delayed_transmit_status = FWK_E_DEVICE;
    expected_delayed_channel_id = p2a_ctx->transport_id;
    expected_delayed_message_header = scmi_message_header(
        (uint8_t)ctx->scmi_message_id,
        (uint8_t)MOD_SCMI_MESSAGE_TYPE_DELAYED_RESPONSE,
        (uint8_t)ctx->scmi_protocol_id,
        ctx->scmi_token);
    expected_delayed_payload = &payload;
    expected_delayed_payload_size = sizeof(payload);

    stub_id_functions();

    TEST_ASSERT_EQUAL(
        FWK_E_DEVICE, delayed_response(service_id, &payload, sizeof(payload)));
}

void test_delayed_response_invalid_service(void)
{
    stub_id_functions();
    TEST_ASSERT_EQUAL(FWK_E_PARAM, delayed_response(FWK_ID_NONE, NULL, 0U));
}

void test_delayed_response_uninitialized_service(void)
{
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, FAKE_SERVICE_IDX_OSPM);

    scmi_ctx.service_ctx_table[FAKE_SERVICE_IDX_OSPM].config = NULL;
    stub_id_functions();

    TEST_ASSERT_EQUAL(FWK_E_INIT, delayed_response(service_id, NULL, 0U));
}

void test_delayed_response_without_p2a_service(void)
{
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, FAKE_SERVICE_IDX_PSCI);
    stub_id_functions();

    TEST_ASSERT_EQUAL(FWK_E_SUPPORT, delayed_response(service_id, NULL, 0U));
}

void test_delayed_response_without_transmit_api(void)
{
    fwk_id_t service_id =
        FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, FAKE_SERVICE_IDX_OSPM);
    scmi_ctx.service_ctx_table[FAKE_SERVICE_IDX_OSPM_P2A].transmit = NULL;
    stub_id_functions();

    TEST_ASSERT_EQUAL(FWK_E_SUPPORT, delayed_response(service_id, NULL, 0U));
}

int scmi_test_main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_function_scmi_base_discover_sub_vendor_handler);
    RUN_TEST(test_function_get_max_payload_size_invalid_param);
    RUN_TEST(test_function_get_max_payload_size_valid_param);

    RUN_TEST(test_send_to_message_handler);
    RUN_TEST(test_send_to_notification_handler);

    RUN_TEST(test_message_validation_invalid_params);
    RUN_TEST(test_message_validation_not_found);
    RUN_TEST(test_message_validation_protocol_error);
    RUN_TEST(test_message_validation_success);
    RUN_TEST(test_delayed_response_success);
    RUN_TEST(test_delayed_response_transport_failure);
    RUN_TEST(test_delayed_response_invalid_service);
    RUN_TEST(test_delayed_response_uninitialized_service);
    RUN_TEST(test_delayed_response_without_p2a_service);
    RUN_TEST(test_delayed_response_without_transmit_api);
    return UNITY_END();
}

#if !defined(TEST_ON_TARGET)
int main(void)
{
    return scmi_test_main();
}
#endif
