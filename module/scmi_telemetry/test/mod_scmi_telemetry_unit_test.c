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

#include <mod_scmi.h>
#include <mod_scmi_telemetry.h>
#include <mod_telemetry.h>

#include <fwk_id.h>
#include <fwk_macros.h>
#include <fwk_status.h>

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include UNIT_TEST_SRC

#define TEST_AGENT_ID            0U
#define TEST_DE_ID               UINT32_C(0x1234)
#define TEST_SHMTI_ID            0U
#define TEST_SHMTI_COUNT         6U
#define TEST_SHMTI_LENGTH        0x4000U
#define TEST_SI_LOCAL_SHMTI_ADDR UINT64_C(0xE022C000)
#define TEST_AP_PHYS_SHMTI_ADDR  UINT64_C(0x001FC000)
#define TEST_SPARSE_MESSAGE_ID   UINT32_C(0x0B)

static struct scmi_telemetry_list_shmti_p2a captured_header;
static struct scmi_telemetry_shmti_desc captured_shmti_desc[TEST_SHMTI_COUNT];
static struct scmi_telemetry_protocol_attributes_p2a captured_attributes;
static struct scmi_protocol_message_attributes_p2a captured_message_attributes;
static struct scmi_telemetry_de_configure_p2a captured_de_configure;
static int32_t captured_status;
static struct scmi_telemetry_config_get_p2a captured_config_get;
static size_t captured_respond_size;
static size_t captured_validation_table_size;
static const void *captured_respond_payload;
static int test_respond_status;
static int test_disable_status;
static int test_telemetry_disable_status;
static int test_set_sampling_rate_status;
static int test_reset_status;
static unsigned int disable_call_count;
static unsigned int disable_fail_call;
static unsigned int telemetry_disable_call_count;
static unsigned int reset_call_count;
static unsigned int operation_count;
static unsigned int telemetry_disable_order;
static unsigned int first_de_disable_order;
static unsigned int reset_order;
static telemetry_de_handle_st disabled_de_list[3];
static telemetry_de_handle_st test_enabled_de_list[3];
static struct mod_telemetry_de_status test_de_status;

static const struct mod_telemetry_shmti_info test_shmti_list[] = {
    [0] = {
        .shmti_id = TEST_SHMTI_ID,
        .start_addr = (uintptr_t)TEST_SI_LOCAL_SHMTI_ADDR,
        .length = TEST_SHMTI_LENGTH,
    },
    [1] = {
        .shmti_id = 1U,
        .start_addr = (uintptr_t)(TEST_SI_LOCAL_SHMTI_ADDR + TEST_SHMTI_LENGTH),
        .length = TEST_SHMTI_LENGTH,
    },
    [2] = {
        .shmti_id = 2U,
        .start_addr =
            (uintptr_t)(TEST_SI_LOCAL_SHMTI_ADDR + (2U * TEST_SHMTI_LENGTH)),
        .length = TEST_SHMTI_LENGTH,
    },
    [3] = {
        .shmti_id = 3U,
        .start_addr =
            (uintptr_t)(TEST_SI_LOCAL_SHMTI_ADDR + (3U * TEST_SHMTI_LENGTH)),
        .length = TEST_SHMTI_LENGTH,
    },
    [4] = {
        .shmti_id = 4U,
        .start_addr =
            (uintptr_t)(TEST_SI_LOCAL_SHMTI_ADDR + (4U * TEST_SHMTI_LENGTH)),
        .length = TEST_SHMTI_LENGTH,
    },
    [5] = {
        .shmti_id = 5U,
        .start_addr =
            (uintptr_t)(TEST_SI_LOCAL_SHMTI_ADDR + (5U * TEST_SHMTI_LENGTH)),
        .length = TEST_SHMTI_LENGTH,
    },
};

static const struct mod_scmi_telemetry_agent_shmti_config test_agent_shmtis[] = {
    [0] = {
        .shmti_id = TEST_SHMTI_ID,
        .start_addr = TEST_AP_PHYS_SHMTI_ADDR,
    },
    [1] = {
        .shmti_id = 1U,
        .start_addr = TEST_AP_PHYS_SHMTI_ADDR + TEST_SHMTI_LENGTH,
    },
    [2] = {
        .shmti_id = 2U,
        .start_addr = TEST_AP_PHYS_SHMTI_ADDR + (2U * TEST_SHMTI_LENGTH),
    },
    [3] = {
        .shmti_id = 3U,
        .start_addr = TEST_AP_PHYS_SHMTI_ADDR + (3U * TEST_SHMTI_LENGTH),
    },
    [4] = {
        .shmti_id = 4U,
        .start_addr = TEST_AP_PHYS_SHMTI_ADDR + (4U * TEST_SHMTI_LENGTH),
    },
    [5] = {
        .shmti_id = 5U,
        .start_addr = TEST_AP_PHYS_SHMTI_ADDR + (5U * TEST_SHMTI_LENGTH),
    },
};

static const struct mod_scmi_telemetry_agent test_agent_table[] = {
    [TEST_AGENT_ID] = {
        .shmti_count = FWK_ARRAY_SIZE(test_agent_shmtis),
        .shmtis = test_agent_shmtis,
    },
};

static const struct mod_scmi_telemetry_config test_scmi_telemetry_config = {
    .agent_table = test_agent_table,
    .agent_count = FWK_ARRAY_SIZE(test_agent_table),
    .shmti_count = FWK_ARRAY_SIZE(test_shmti_list),
    .shmti_list = test_shmti_list,
    .max_enabled_de_count = FWK_ARRAY_SIZE(test_enabled_de_list),
    .de_impl_rev = {
        UINT32_C(0xAA4DA748),
        UINT32_C(0x2F53AFB9),
        UINT32_C(0x6432B69D),
        UINT32_C(0x4E626AEF),
    },
    .telemetry_reset_support = true,
};

static const struct mod_scmi_telemetry_config
    test_scmi_telemetry_no_reset_config = {
        .agent_table = test_agent_table,
        .agent_count = FWK_ARRAY_SIZE(test_agent_table),
        .shmti_count = FWK_ARRAY_SIZE(test_shmti_list),
        .shmti_list = test_shmti_list,
        .max_enabled_de_count = FWK_ARRAY_SIZE(test_enabled_de_list),
        .telemetry_reset_support = false,
    };

static int test_get_agent_id(fwk_id_t service_id, unsigned int *agent_id)
{
    *agent_id = TEST_AGENT_ID;

    return FWK_SUCCESS;
}

static int test_get_max_payload_size(fwk_id_t service_id, size_t *size)
{
    *size = sizeof(struct scmi_telemetry_list_shmti_p2a) +
        (TEST_SHMTI_COUNT * sizeof(struct scmi_telemetry_shmti_desc));

    return FWK_SUCCESS;
}

static int test_write_payload(
    fwk_id_t service_id,
    size_t offset,
    const void *payload,
    size_t size)
{
    if (offset == 0U) {
        TEST_ASSERT_EQUAL(sizeof(captured_header), size);
        memcpy(&captured_header, payload, sizeof(captured_header));
    } else {
        size_t descriptor_index =
            (offset - sizeof(captured_header)) / sizeof(captured_shmti_desc[0]);

        TEST_ASSERT_LESS_THAN(TEST_SHMTI_COUNT, descriptor_index);
        TEST_ASSERT_EQUAL(sizeof(captured_shmti_desc[0]), size);
        memcpy(
            &captured_shmti_desc[descriptor_index],
            payload,
            sizeof(captured_shmti_desc[0]));
    }

    return FWK_SUCCESS;
}

static int test_respond(fwk_id_t service_id, const void *payload, size_t size)
{
    captured_respond_payload = payload;
    captured_respond_size = size;

    if ((payload != NULL) && (size == sizeof(captured_attributes))) {
        memcpy(&captured_attributes, payload, size);
    }
    if ((payload != NULL) && (size == sizeof(captured_message_attributes))) {
        memcpy(&captured_message_attributes, payload, size);
    }
    if ((payload != NULL) && (size == sizeof(captured_de_configure))) {
        memcpy(&captured_de_configure, payload, size);
    } else if ((payload != NULL) && (size == sizeof(captured_config_get))) {
        memcpy(&captured_config_get, payload, size);
    } else if ((payload != NULL) && (size == sizeof(int32_t))) {
        memcpy(&captured_status, payload, size);
        memcpy(&captured_de_configure.status, payload, size);
    }

    return test_respond_status;
}

/* Validate test messages using the SCMI range and payload-size rules. */
static int test_scmi_message_validation(
    uint8_t protocol_id,
    fwk_id_t service_id,
    const uint32_t *payload,
    size_t payload_size,
    size_t message_id,
    const size_t *payload_size_table,
    size_t command_count,
    const handler_table_t *handler_table)
{
    (void)service_id;
    (void)payload;

    captured_validation_table_size = command_count;

    if ((protocol_id != MOD_SCMI_PROTOCOL_ID_TELEMETRY) ||
        (payload_size_table == NULL) || (handler_table == NULL)) {
        return (int)SCMI_INVALID_PARAMETERS;
    }

    if (message_id >= command_count) {
        return (int)SCMI_NOT_FOUND;
    }

    if (payload_size != payload_size_table[message_id]) {
        return (int)SCMI_PROTOCOL_ERROR;
    }

    if (handler_table[message_id] == NULL) {
        return (int)SCMI_NOT_SUPPORTED;
    }

    return (int)SCMI_SUCCESS;
}

static int test_get_num_de(uint32_t *num_de)
{
    *num_de = 1U;

    return FWK_SUCCESS;
}

static int test_get_de_desc(
    uint32_t de_index,
    struct mod_telemetry_de_desc *de_desc)
{
    if (de_index != 0U) {
        return FWK_E_RANGE;
    }

    *de_desc = (struct mod_telemetry_de_desc){
        .de_id = TEST_DE_ID,
    };

    return FWK_SUCCESS;
}

static bool test_is_de_id_valid(uint32_t de_id)
{
    return de_id == TEST_DE_ID;
}

static int test_disable_de(telemetry_de_handle_st de_handle)
{
    if (disable_call_count == 0U) {
        first_de_disable_order = ++operation_count;
    } else {
        operation_count++;
    }
    disabled_de_list[disable_call_count++] = de_handle;
    if ((disable_fail_call != 0U) &&
        (disable_call_count == disable_fail_call)) {
        return test_disable_status;
    }

    return FWK_SUCCESS;
}

static int test_telemetry_disable(void)
{
    telemetry_disable_call_count++;
    telemetry_disable_order = ++operation_count;

    return test_telemetry_disable_status;
}

static int test_telemetry_reset(void)
{
    reset_call_count++;
    reset_order = ++operation_count;

    return test_reset_status;
}

static int test_get_enabled_de_status(
    telemetry_de_handle_st de_handle,
    struct mod_telemetry_de_status *de_status)
{
    *de_status = test_de_status;

    return FWK_SUCCESS;
}

static int test_telemetry_enable(void)
{
    return FWK_E_DEVICE;
}

static int test_set_sampling_rate(uint32_t sampling_rate_msecs)
{
    return test_set_sampling_rate_status;
}

static int test_get_update_intervals_info(
    uint32_t *num_intervals,
    enum mod_telemetry_update_interval_formats *interval_format)
{
    *num_intervals = 1U;
    *interval_format = MOD_TELEMETRY_UPDATE_INTERVALS_DISCRETE;

    return FWK_SUCCESS;
}

static int test_enable_de_non_ts(
    uint32_t de_id,
    uint32_t shmti_id,
    telemetry_de_handle_st *de_handle,
    uint32_t *shmti_de_offset,
    uint32_t *blk_ts_offset)
{
    return FWK_E_NOMEM;
}

static const struct mod_scmi_from_protocol_api test_scmi_api = {
    .get_agent_id = test_get_agent_id,
    .get_max_payload_size = test_get_max_payload_size,
    .write_payload = test_write_payload,
    .respond = test_respond,
    .scmi_message_validation = test_scmi_message_validation,
};

static const struct mod_telemetry_protocol_support_api test_telemetry_api = {
    .get_num_de = test_get_num_de,
    .get_de_desc = test_get_de_desc,
    .is_de_id_valid = test_is_de_id_valid,
    .disable_de = test_disable_de,
    .get_enabled_de_status = test_get_enabled_de_status,
    .get_update_intervals_info = test_get_update_intervals_info,
    .enable_de_non_ts = test_enable_de_non_ts,
    .set_sampling_rate = test_set_sampling_rate,
    .telemetry_enable = test_telemetry_enable,
    .telemetry_disable = test_telemetry_disable,
    .telemetry_reset = test_telemetry_reset,
};

void setUp(void)
{
    memset(&captured_header, 0, sizeof(captured_header));
    memset(&captured_shmti_desc, 0, sizeof(captured_shmti_desc));
    memset(&captured_attributes, 0, sizeof(captured_attributes));
    memset(
        &captured_message_attributes, 0, sizeof(captured_message_attributes));
    memset(&captured_de_configure, 0, sizeof(captured_de_configure));
    memset(&captured_status, 0, sizeof(captured_status));
    memset(&disabled_de_list, 0, sizeof(disabled_de_list));
    memset(&captured_config_get, 0, sizeof(captured_config_get));
    memset(&test_enabled_de_list, 0, sizeof(test_enabled_de_list));
    memset(&test_de_status, 0, sizeof(test_de_status));
    captured_respond_size = 0U;
    captured_validation_table_size = 0U;
    captured_respond_payload = NULL;
    test_respond_status = FWK_SUCCESS;
    test_disable_status = FWK_E_DEVICE;
    test_telemetry_disable_status = FWK_SUCCESS;
    test_set_sampling_rate_status = FWK_SUCCESS;
    test_reset_status = FWK_SUCCESS;
    disable_call_count = 0U;
    disable_fail_call = 0U;
    telemetry_disable_call_count = 0U;
    reset_call_count = 0U;
    operation_count = 0U;
    telemetry_disable_order = 0U;
    first_de_disable_order = 0U;
    reset_order = 0U;

    memset(&scmi_telemetry_ctx, 0, sizeof(scmi_telemetry_ctx));
    scmi_telemetry_ctx.config = &test_scmi_telemetry_config;
    scmi_telemetry_ctx.scmi_api = &test_scmi_api;
    scmi_telemetry_ctx.telemetry_api = &test_telemetry_api;
    scmi_telemetry_ctx.de_enabled_list = test_enabled_de_list;
}

void tearDown(void)
{
}

/* Verify version 1.0 negotiation succeeds through sparse message dispatch. */
void test_negotiate_protocol_version_accepts_version_1_0(void)
{
    int status;
    fwk_id_t protocol_id = FWK_ID_MODULE_INIT(FWK_MODULE_IDX_SCMI_TELEMETRY);
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_negotiate_protocol_version_a2p request = {
        .version = SCMI_PROTOCOL_VERSION_TELEMETRY,
    };

    status = scmi_telemetry_message_handler(
        protocol_id,
        service_id,
        (const uint32_t *)&request,
        sizeof(request),
        MOD_SCMI_NEGOTIATE_PROTOCOL_VERSION);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(SCMI_SUCCESS, captured_status);
    TEST_ASSERT_EQUAL(sizeof(captured_status), captured_respond_size);
    TEST_ASSERT_EQUAL(
        FWK_ARRAY_SIZE(msg_handler_table), captured_validation_table_size);
}

/* Verify a different Telemetry minor version is not supported. */
void test_negotiate_protocol_version_rejects_unsupported_minor(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_negotiate_protocol_version_a2p request = {
        .version = UINT32_C(0x10001),
    };

    status = negotiate_protocol_version_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(SCMI_NOT_SUPPORTED, captured_status);
    TEST_ASSERT_EQUAL(sizeof(captured_status), captured_respond_size);
}

/* Verify a different Telemetry major version is not supported. */
void test_negotiate_protocol_version_rejects_unsupported_major(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_negotiate_protocol_version_a2p request = {
        .version = UINT32_C(0x20000),
    };

    status = negotiate_protocol_version_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(SCMI_NOT_SUPPORTED, captured_status);
    TEST_ASSERT_EQUAL(sizeof(captured_status), captured_respond_size);
}

/* Verify malformed negotiation payload length is rejected before dispatch. */
void test_negotiate_protocol_version_rejects_malformed_payload(void)
{
    int status;
    fwk_id_t protocol_id = FWK_ID_MODULE_INIT(FWK_MODULE_IDX_SCMI_TELEMETRY);
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_negotiate_protocol_version_a2p request = {
        .version = SCMI_PROTOCOL_VERSION_TELEMETRY,
    };

    status = scmi_telemetry_message_handler(
        protocol_id,
        service_id,
        (const uint32_t *)&request,
        sizeof(request) - 1U,
        MOD_SCMI_NEGOTIATE_PROTOCOL_VERSION);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(SCMI_PROTOCOL_ERROR, captured_status);
    TEST_ASSERT_EQUAL(sizeof(captured_status), captured_respond_size);
}

/* Verify message attributes report version negotiation as supported. */
void test_message_attributes_reports_version_negotiation(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_protocol_message_attributes_a2p request = {
        .message_id = MOD_SCMI_NEGOTIATE_PROTOCOL_VERSION,
    };

    status = protocol_message_attributes_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(
        sizeof(captured_message_attributes), captured_respond_size);
    TEST_ASSERT_EQUAL(SCMI_SUCCESS, captured_message_attributes.status);
    TEST_ASSERT_EQUAL_UINT32(0U, captured_message_attributes.attributes);
}

/* Verify an unsupported message in the sparse gap is safely rejected. */
void test_message_handler_rejects_sparse_message_id(void)
{
    int status;
    uint32_t payload = 0U;
    fwk_id_t protocol_id = FWK_ID_MODULE_INIT(FWK_MODULE_IDX_SCMI_TELEMETRY);
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);

    status = scmi_telemetry_message_handler(
        protocol_id, service_id, &payload, 0U, TEST_SPARSE_MESSAGE_ID);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(SCMI_NOT_SUPPORTED, captured_status);
    TEST_ASSERT_EQUAL(sizeof(captured_status), captured_respond_size);
}

/* Verify successful version negotiation can be repeated. */
void test_negotiate_protocol_version_can_be_repeated(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_negotiate_protocol_version_a2p request = {
        .version = SCMI_PROTOCOL_VERSION_TELEMETRY,
    };

    status = negotiate_protocol_version_handler(
        service_id, (const uint32_t *)&request);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = negotiate_protocol_version_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(SCMI_SUCCESS, captured_status);
}

/* Verify negotiation reports a response transport failure. */
void test_negotiate_protocol_version_propagates_response_failure(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_negotiate_protocol_version_a2p request = {
        .version = SCMI_PROTOCOL_VERSION_TELEMETRY,
    };

    test_respond_status = FWK_E_DEVICE;

    status = negotiate_protocol_version_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_E_DEVICE, status);
}

void test_protocol_attributes_reports_default_block_timestamp_rate(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const uint8_t expected_de_impl_rev[] = {
        0x48, 0xA7, 0x4D, 0xAA, 0xB9, 0xAF, 0x53, 0x2F,
        0x9D, 0xB6, 0x32, 0x64, 0xEF, 0x6A, 0x62, 0x4E,
    };

    status = protocol_attributes_handler(service_id, NULL);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(sizeof(captured_attributes), captured_respond_size);
    TEST_ASSERT_EQUAL(SCMI_SUCCESS, captured_attributes.status);
    TEST_ASSERT_EQUAL(1U, captured_attributes.num_de);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(
        expected_de_impl_rev,
        captured_attributes.de_impl_rev_dword,
        sizeof(expected_de_impl_rev));
    TEST_ASSERT_EQUAL(0U, captured_attributes.default_blk_ts_rate);
}

void test_protocol_message_attributes_rejects_out_of_range_message_id(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    struct scmi_protocol_message_attributes_a2p request = {
        .message_id = MOD_SCMI_TELEMETRY_COMMAND_COUNT,
    };

    status = protocol_message_attributes_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(sizeof(captured_status), captured_respond_size);
    TEST_ASSERT_EQUAL(SCMI_NOT_FOUND, captured_status);

    request.message_id = UINT32_MAX;
    status = protocol_message_attributes_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(sizeof(captured_status), captured_respond_size);
    TEST_ASSERT_EQUAL(SCMI_NOT_FOUND, captured_status);
}

void test_list_shmti_caps_response_and_reports_agent_physical_address(void)
{
    int status;
    uint32_t index = 0U;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);

    status = scmi_telemetry_list_shmti_handler(service_id, &index);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(SCMI_SUCCESS, captured_header.status);
    TEST_ASSERT_EQUAL(
        SCMI_TELEMETRY_LIST_SHMTI_TOTAL_SHMTI(1U, 5U),
        captured_header.num_shmti);
    TEST_ASSERT_NULL(captured_respond_payload);
    TEST_ASSERT_EQUAL(
        sizeof(captured_header) +
            (SCMI_TELEMETRY_LIST_SHMTI_MAX_COUNT *
             sizeof(captured_shmti_desc[0])),
        captured_respond_size);

    TEST_ASSERT_EQUAL(TEST_SHMTI_ID, captured_shmti_desc[0].shmti_id);
    TEST_ASSERT_EQUAL(
        (uint32_t)TEST_AP_PHYS_SHMTI_ADDR, captured_shmti_desc[0].addr_lo);
    TEST_ASSERT_EQUAL(
        (uint32_t)(TEST_AP_PHYS_SHMTI_ADDR >> 32),
        captured_shmti_desc[0].addr_hi);
    TEST_ASSERT_EQUAL(TEST_SHMTI_LENGTH, captured_shmti_desc[0].length);
    TEST_ASSERT_EQUAL(0U, captured_shmti_desc[0].flags);

    TEST_ASSERT_NOT_EQUAL(
        (uint32_t)TEST_SI_LOCAL_SHMTI_ADDR, captured_shmti_desc[0].addr_lo);
}

void test_de_configure_disable_all_reports_zero_block_timestamp_offset(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_de_configure_a2p request = {
        .flags = SCMI_TELEMETRY_DE_CONFIGURE_ALL_DE_DISABLE_MASK,
    };

    scmi_telemetry_ctx.total_de_enabled_count = 1U;

    status = scmi_telemetry_de_configure_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(sizeof(captured_de_configure), captured_respond_size);
    TEST_ASSERT_EQUAL(SCMI_SUCCESS, captured_de_configure.status);
    TEST_ASSERT_EQUAL(
        SCMI_TELEMETRY_DE_BLK_TS_OFFSET_NOT_SUPPORTED,
        captured_de_configure.blk_ts_offset);
}

void test_de_configure_disable_all_empty_returns_success(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_de_configure_a2p request = {
        .flags = SCMI_TELEMETRY_DE_CONFIGURE_ALL_DE_DISABLE_MASK,
    };

    status = scmi_telemetry_de_configure_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(sizeof(captured_de_configure), captured_respond_size);
    TEST_ASSERT_EQUAL(SCMI_SUCCESS, captured_de_configure.status);
    TEST_ASSERT_EQUAL(0U, scmi_telemetry_ctx.total_de_enabled_count);
}

void test_de_configure_already_enabled_returns_success(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_de_configure_a2p request = {
        .id = TEST_DE_ID,
        .flags = SCMI_TELEMETRY_DE_ENABLE_TS,
    };

    scmi_telemetry_ctx.total_de_enabled_count = 1U;
    test_de_status = (struct mod_telemetry_de_status){
        .de_id = TEST_DE_ID,
        .ts_enabled = true,
        .shmti_id = TEST_SHMTI_ID,
        .shmti_de_offset = 0x20U,
        .blk_ts_offset = 0U,
    };

    status = scmi_telemetry_de_configure_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(sizeof(captured_de_configure), captured_respond_size);
    TEST_ASSERT_EQUAL(SCMI_SUCCESS, captured_de_configure.status);
    TEST_ASSERT_EQUAL(TEST_SHMTI_ID, captured_de_configure.shmti_id);
    TEST_ASSERT_EQUAL(0x20U, captured_de_configure.shmti_de_offset);
    TEST_ASSERT_EQUAL(0U, captured_de_configure.blk_ts_offset);
}

void test_de_configure_already_enabled_rejects_timestamp_mode_change(void)
{
    int status;
    size_t idx;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    struct scmi_telemetry_de_configure_a2p request = {
        .id = TEST_DE_ID,
    };
    const struct {
        bool current_ts_enabled;
        uint32_t requested_mode;
    } cases[] = {
        { true, SCMI_TELEMETRY_DE_ENABLE_NON_TS },
        { false, SCMI_TELEMETRY_DE_ENABLE_TS },
    };

    scmi_telemetry_ctx.total_de_enabled_count = 1U;
    for (idx = 0U; idx < FWK_ARRAY_SIZE(cases); idx++) {
        test_de_status = (struct mod_telemetry_de_status){
            .de_id = TEST_DE_ID,
            .ts_enabled = cases[idx].current_ts_enabled,
            .shmti_id = TEST_SHMTI_ID,
            .shmti_de_offset = 0x20U,
        };
        request.flags = cases[idx].requested_mode;

        status = scmi_telemetry_de_configure_handler(
            service_id, (const uint32_t *)&request);

        TEST_ASSERT_EQUAL(FWK_E_BUSY, status);
        TEST_ASSERT_EQUAL(sizeof(captured_status), captured_respond_size);
        TEST_ASSERT_EQUAL(SCMI_BUSY, captured_status);
        TEST_ASSERT_EQUAL(1U, scmi_telemetry_ctx.total_de_enabled_count);
    }
}

void test_de_configure_disables_enabled_de(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_de_configure_a2p request = {
        .id = TEST_DE_ID,
        .flags = SCMI_TELEMETRY_DE_DISABLE,
    };

    scmi_telemetry_ctx.total_de_enabled_count = 1U;
    test_de_status = (struct mod_telemetry_de_status){
        .de_id = TEST_DE_ID,
    };

    status = scmi_telemetry_de_configure_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(sizeof(captured_de_configure), captured_respond_size);
    TEST_ASSERT_EQUAL(SCMI_SUCCESS, captured_de_configure.status);
    TEST_ASSERT_EQUAL(0U, scmi_telemetry_ctx.total_de_enabled_count);
}

void test_list_update_intervals_out_of_range_index(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_list_update_intervals_a2p request = {
        .index = 1U,
        .flags = SCMI_TELEMETRY_UPDATE_INTERVALS_GROUP_ID_SELECTOR_ALL,
    };

    status = scmi_telemetry_list_update_intervals_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(sizeof(int32_t), captured_respond_size);
    TEST_ASSERT_EQUAL(SCMI_OUT_OF_RANGE, captured_status);
}

void test_de_enabled_list_out_of_range_index(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_de_enabled_list_a2p request = {
        .index = 1U,
        .flags = SCMI_TELEMETRY_DE_ENABLED_LIST_ID_SELECTOR_DE,
    };

    scmi_telemetry_ctx.total_de_enabled_count = 1U;

    status = scmi_telemetry_de_enabled_list_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(sizeof(int32_t), captured_respond_size);
    TEST_ASSERT_EQUAL(SCMI_OUT_OF_RANGE, captured_status);
}

void test_de_enabled_list_event_group_selector_not_supported(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_de_enabled_list_a2p request = {
        .flags = SCMI_TELEMETRY_DE_ENABLED_LIST_ID_SELECTOR_EVENT_GROUP,
    };

    status = scmi_telemetry_de_enabled_list_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_EQUAL(sizeof(int32_t), captured_respond_size);
    TEST_ASSERT_EQUAL(SCMI_NOT_SUPPORTED, captured_status);
}

void test_config_set_preserves_telemetry_enable_failure(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_config_set_a2p request = {
        .control = SCMI_TELEMETRY_CONFIG_CONTROL_EN_MASK |
            (SCMI_TELEMETRY_CONFIG_CONTROL_ID_SELECTOR_ALL
             << SCMI_TELEMETRY_CONFIG_CONTROL_ID_SELECTOR_POS),
        .sampling_rate = UINT32_C(1)
            << SCMI_TELEMETRY_SAMPLING_RATE_SECONDS_POS,
    };

    scmi_telemetry_ctx.total_de_enabled_count = 1U;

    status = scmi_telemetry_config_set_handler(
        service_id, (const uint32_t *)&request);

    /* The HAL failure must be reported instead of being overwritten. */
    TEST_ASSERT_EQUAL(FWK_E_DEVICE, status);
    TEST_ASSERT_EQUAL(sizeof(captured_status), captured_respond_size);
    TEST_ASSERT_EQUAL(SCMI_PROTOCOL_ERROR, captured_status);
    TEST_ASSERT_FALSE(scmi_telemetry_ctx.telemetry_enable);
}
void test_config_set_enable_without_enabled_de_returns_invalid_parameters(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_config_set_a2p request = {
        .control = SCMI_TELEMETRY_CONFIG_CONTROL_EN_MASK |
            (SCMI_TELEMETRY_CONFIG_CONTROL_ID_SELECTOR_ALL
             << SCMI_TELEMETRY_CONFIG_CONTROL_ID_SELECTOR_POS),
    };

    status = scmi_telemetry_config_set_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_EQUAL(sizeof(captured_status), captured_respond_size);
    TEST_ASSERT_EQUAL(SCMI_INVALID_PARAMETERS, captured_status);
    TEST_ASSERT_FALSE(scmi_telemetry_ctx.telemetry_enable);
}

void test_config_set_maps_invalid_sampling_rate(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_config_set_a2p request = {
        .control = SCMI_TELEMETRY_CONFIG_CONTROL_EN_MASK |
            (SCMI_TELEMETRY_CONFIG_CONTROL_ID_SELECTOR_ALL
             << SCMI_TELEMETRY_CONFIG_CONTROL_ID_SELECTOR_POS),
        .sampling_rate = UINT32_C(1)
            << SCMI_TELEMETRY_SAMPLING_RATE_SECONDS_POS,
    };

    scmi_telemetry_ctx.total_de_enabled_count = 1U;
    test_set_sampling_rate_status = FWK_E_PARAM;

    status = scmi_telemetry_config_set_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_EQUAL(sizeof(captured_status), captured_respond_size);
    TEST_ASSERT_EQUAL(SCMI_INVALID_PARAMETERS, captured_status);
    TEST_ASSERT_FALSE(scmi_telemetry_ctx.telemetry_enable);
}
void test_config_set_rejects_sampling_rate_converted_to_zero(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_config_set_a2p request = {
        .control = SCMI_TELEMETRY_CONFIG_CONTROL_EN_MASK |
            (SCMI_TELEMETRY_CONFIG_CONTROL_ID_SELECTOR_ALL
             << SCMI_TELEMETRY_CONFIG_CONTROL_ID_SELECTOR_POS),
        .sampling_rate = 0U,
    };

    scmi_telemetry_ctx.total_de_enabled_count = 1U;
    scmi_telemetry_ctx.current_sampling_rate = 1000U;

    status = scmi_telemetry_config_set_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_EQUAL(sizeof(captured_status), captured_respond_size);
    TEST_ASSERT_EQUAL(SCMI_INVALID_PARAMETERS, captured_status);
    TEST_ASSERT_FALSE(scmi_telemetry_ctx.telemetry_enable);
    TEST_ASSERT_EQUAL_UINT32(1000U, scmi_telemetry_ctx.current_sampling_rate);
}

void test_de_configure_event_group_selector_not_supported(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_de_configure_a2p request = {
        .id = TEST_DE_ID,
        .flags = SCMI_TELEMETRY_DE_CONFIGURE_ID_SELECTOR_MASK,
    };

    status = scmi_telemetry_de_configure_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_EQUAL(SCMI_NOT_SUPPORTED, captured_status);
}

void test_list_update_intervals_rejects_reserved_bits(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_list_update_intervals_a2p request = {
        .flags = SCMI_TELEMETRY_UPDATE_INTERVALS_GROUP_ID_SELECTOR_ALL |
            (UINT32_C(1) << 4),
    };

    status = scmi_telemetry_list_update_intervals_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_EQUAL(SCMI_INVALID_PARAMETERS, captured_status);
}

void test_de_configure_rejects_reserved_bits(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_de_configure_a2p request = {
        .id = TEST_DE_ID,
        .flags = UINT32_C(1) << 4,
    };

    status = scmi_telemetry_de_configure_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_EQUAL(SCMI_INVALID_PARAMETERS, captured_status);
}

void test_de_enabled_list_rejects_reserved_bits(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_de_enabled_list_a2p request = {
        .flags = UINT32_C(1) << 1,
    };

    status = scmi_telemetry_de_enabled_list_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_EQUAL(SCMI_INVALID_PARAMETERS, captured_status);
}

void test_config_set_rejects_reserved_bits(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    struct scmi_telemetry_config_set_a2p request = {
        .control = SCMI_TELEMETRY_CONFIG_CONTROL_ID_SELECTOR_ALL
            << SCMI_TELEMETRY_CONFIG_CONTROL_ID_SELECTOR_POS,
    };

    request.control |= UINT32_C(1) << 9;
    status = scmi_telemetry_config_set_handler(
        service_id, (const uint32_t *)&request);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_EQUAL(SCMI_INVALID_PARAMETERS, captured_status);

    request.control &= ~(UINT32_C(1) << 9);
    request.control |= SCMI_TELEMETRY_CONFIG_CONTROL_EN_MASK;
    request.sampling_rate = UINT32_C(1) << 21;
    status = scmi_telemetry_config_set_handler(
        service_id, (const uint32_t *)&request);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_EQUAL(SCMI_INVALID_PARAMETERS, captured_status);
}

void test_config_set_disable_ignores_sampling_rate(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_config_set_a2p request = {
        .control = SCMI_TELEMETRY_CONFIG_CONTROL_ID_SELECTOR_ALL
            << SCMI_TELEMETRY_CONFIG_CONTROL_ID_SELECTOR_POS,
        .sampling_rate = UINT32_MAX,
    };

    status = scmi_telemetry_config_set_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(SCMI_SUCCESS, captured_status);
    TEST_ASSERT_EQUAL_UINT32(1U, telemetry_disable_call_count);
}

void test_config_set_async_mode_ignores_sampling_rate(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_config_set_a2p request = {
        .control = SCMI_TELEMETRY_CONFIG_CONTROL_EN_MASK |
            (SCMI_TELEMETRY_CONFIG_CONTROL_MODE_ASYNC_READ
             << SCMI_TELEMETRY_CONFIG_CONTROL_MODE_POS) |
            (SCMI_TELEMETRY_CONFIG_CONTROL_ID_SELECTOR_ALL
             << SCMI_TELEMETRY_CONFIG_CONTROL_ID_SELECTOR_POS),
        .sampling_rate = UINT32_MAX,
    };

    status = scmi_telemetry_config_set_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_EQUAL(SCMI_NOT_SUPPORTED, captured_status);
}

void test_config_get_rejects_reserved_bits(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_config_get_a2p request = {
        .flags = SCMI_TELEMETRY_CONFIG_GET_FLAGS_ID_SELECTOR_ALL |
            (UINT32_C(1) << 4),
    };

    status = scmi_telemetry_config_get_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_EQUAL(SCMI_INVALID_PARAMETERS, captured_status);
}

void test_reset_rejects_reserved_bits(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    struct mod_scmi_telemetry_config config = test_scmi_telemetry_config;
    const struct scmi_telemetry_reset_a2p request = {
        .flags = UINT32_C(1),
    };

    config.telemetry_reset_support = true;
    scmi_telemetry_ctx.config = &config;
    status =
        scmi_telemetry_reset_handler(service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_EQUAL(SCMI_INVALID_PARAMETERS, captured_status);
}

void test_list_update_intervals_validates_selectors(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    struct scmi_telemetry_list_update_intervals_a2p request = {
        .index = 1U,
    };

    request.flags = SCMI_TELEMETRY_UPDATE_INTERVALS_GROUP_ID_SELECTOR_DE;
    status = scmi_telemetry_list_update_intervals_handler(
        service_id, (const uint32_t *)&request);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_EQUAL(SCMI_INVALID_PARAMETERS, captured_de_configure.status);

    request.flags =
        SCMI_TELEMETRY_UPDATE_INTERVALS_GROUP_ID_SELECTOR_EVENT_GROUP;
    status = scmi_telemetry_list_update_intervals_handler(
        service_id, (const uint32_t *)&request);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_EQUAL(SCMI_INVALID_PARAMETERS, captured_de_configure.status);

    request.flags = 3U;
    status = scmi_telemetry_list_update_intervals_handler(
        service_id, (const uint32_t *)&request);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_EQUAL(SCMI_INVALID_PARAMETERS, captured_de_configure.status);

    request.flags = SCMI_TELEMETRY_UPDATE_INTERVALS_GROUP_ID_SELECTOR_ALL;
    status = scmi_telemetry_list_update_intervals_handler(
        service_id, (const uint32_t *)&request);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(SCMI_OUT_OF_RANGE, captured_de_configure.status);
}

void test_config_set_validates_selectors(void)
{
    int status;
    uint32_t selector;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    struct scmi_telemetry_config_set_a2p request = { 0 };

    for (selector = 0U; selector <= 3U; selector++) {
        request.control = selector
            << SCMI_TELEMETRY_CONFIG_CONTROL_ID_SELECTOR_POS;
        status = scmi_telemetry_config_set_handler(
            service_id, (const uint32_t *)&request);

        if (selector == SCMI_TELEMETRY_CONFIG_CONTROL_ID_SELECTOR_ALL) {
            TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
            TEST_ASSERT_EQUAL(SCMI_SUCCESS, captured_de_configure.status);
        } else {
            TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
            TEST_ASSERT_EQUAL(
                SCMI_INVALID_PARAMETERS, captured_de_configure.status);
        }
    }
}

void test_config_get_validates_selectors(void)
{
    int status;
    uint32_t selector;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    struct scmi_telemetry_config_get_a2p request = { 0 };

    for (selector = 0U; selector <= 3U; selector++) {
        request.flags = selector;
        status = scmi_telemetry_config_get_handler(
            service_id, (const uint32_t *)&request);

        if (selector == SCMI_TELEMETRY_CONFIG_GET_FLAGS_ID_SELECTOR_ALL) {
            TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
            TEST_ASSERT_EQUAL(
                sizeof(struct scmi_telemetry_config_get_p2a),
                captured_respond_size);
        } else {
            TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
            TEST_ASSERT_EQUAL(
                SCMI_INVALID_PARAMETERS, captured_de_configure.status);
        }
    }
}

void test_config_get_reports_shmti_mode(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_config_get_a2p request = {
        .flags = SCMI_TELEMETRY_CONFIG_GET_FLAGS_ID_SELECTOR_ALL,
    };

    scmi_telemetry_ctx.telemetry_enable = true;
    scmi_telemetry_ctx.current_sampling_rate = UINT32_C(0x1234);

    status = scmi_telemetry_config_get_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(SCMI_SUCCESS, captured_config_get.status);
    TEST_ASSERT_EQUAL(
        SCMI_TELEMETRY_CONFIG_CONTROL_MODE_SHMTI,
        SCMI_TELEMETRY_CONFIG_SET_CONTROL_MODE(captured_config_get.control));
    TEST_ASSERT_NOT_EQUAL(
        0U,
        captured_config_get.control & SCMI_TELEMETRY_CONFIG_CONTROL_EN_MASK);
    TEST_ASSERT_EQUAL(
        scmi_telemetry_ctx.current_sampling_rate,
        captured_config_get.sampling_rate);
}

void test_config_get_reports_disabled_shmti_mode(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_config_get_a2p request = {
        .flags = SCMI_TELEMETRY_CONFIG_GET_FLAGS_ID_SELECTOR_ALL,
    };

    scmi_telemetry_ctx.telemetry_enable = false;
    scmi_telemetry_ctx.current_sampling_rate = UINT32_C(0x1234);

    status = scmi_telemetry_config_get_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(SCMI_SUCCESS, captured_config_get.status);
    TEST_ASSERT_EQUAL(
        SCMI_TELEMETRY_CONFIG_CONTROL_MODE_SHMTI,
        SCMI_TELEMETRY_CONFIG_SET_CONTROL_MODE(captured_config_get.control));
    TEST_ASSERT_EQUAL_UINT32(
        0U,
        captured_config_get.control & SCMI_TELEMETRY_CONFIG_CONTROL_EN_MASK);
    TEST_ASSERT_EQUAL_UINT32(0U, captured_config_get.sampling_rate);
}

void test_de_configure_maximum_enabled_de_count_returns_out_of_range(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_de_configure_a2p request = {
        .id = TEST_DE_ID,
        .flags = SCMI_TELEMETRY_DE_ENABLE_NON_TS,
    };

    scmi_telemetry_ctx.total_de_enabled_count =
        test_scmi_telemetry_config.max_enabled_de_count;
    test_de_status.de_id = TEST_DE_ID + 1U;

    status = scmi_telemetry_de_configure_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
    TEST_ASSERT_EQUAL(sizeof(captured_status), captured_respond_size);
    TEST_ASSERT_EQUAL(SCMI_OUT_OF_RANGE, captured_status);
}

void test_de_configure_no_shmti_capacity_returns_out_of_range(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_de_configure_a2p request = {
        .id = TEST_DE_ID,
        .flags = SCMI_TELEMETRY_DE_ENABLE_NON_TS,
    };

    status = scmi_telemetry_de_configure_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_E_NOMEM, status);
    TEST_ASSERT_EQUAL(sizeof(captured_status), captured_respond_size);
    TEST_ASSERT_EQUAL(SCMI_OUT_OF_RANGE, captured_status);
}

void test_de_configure_already_disabled_returns_success(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_de_configure_a2p request = {
        .id = TEST_DE_ID,
        .flags = SCMI_TELEMETRY_DE_DISABLE,
    };

    status = scmi_telemetry_de_configure_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(sizeof(captured_de_configure), captured_respond_size);
    TEST_ASSERT_EQUAL(SCMI_SUCCESS, captured_de_configure.status);
    TEST_ASSERT_EQUAL(0U, scmi_telemetry_ctx.total_de_enabled_count);
}

void test_de_configure_disable_invalid_de_returns_error(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_de_configure_a2p request = {
        .id = TEST_DE_ID + 1U,
        .flags = SCMI_TELEMETRY_DE_DISABLE,
    };

    status = scmi_telemetry_de_configure_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_EQUAL(sizeof(captured_status), captured_respond_size);
    TEST_ASSERT_EQUAL(SCMI_INVALID_PARAMETERS, captured_status);
}
/* Verify disable-all removes one enabled DE through the normal path. */
void test_de_configure_disable_all_with_single_de_succeeds(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_de_configure_a2p request = {
        .flags = SCMI_TELEMETRY_DE_CONFIGURE_ALL_DE_DISABLE_MASK,
    };

    test_enabled_de_list[0].valid = 1U;
    test_enabled_de_list[0].de_offset_index = 1U;
    scmi_telemetry_ctx.total_de_enabled_count = 1U;

    status = scmi_telemetry_de_configure_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(SCMI_SUCCESS, captured_de_configure.status);
    TEST_ASSERT_EQUAL_UINT32(1U, disable_call_count);
    TEST_ASSERT_EQUAL_UINT32(1U, disabled_de_list[0].de_offset_index);
    TEST_ASSERT_EQUAL_UINT32(0U, scmi_telemetry_ctx.total_de_enabled_count);
}

/* Verify disable-all removes multiple DEs in reverse list order. */
void test_de_configure_disable_all_with_multiple_de_succeeds(void)
{
    int status;
    unsigned int idx;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_de_configure_a2p request = {
        .flags = SCMI_TELEMETRY_DE_CONFIGURE_ALL_DE_DISABLE_MASK,
    };

    for (idx = 0U; idx < FWK_ARRAY_SIZE(test_enabled_de_list); ++idx) {
        test_enabled_de_list[idx].valid = 1U;
        test_enabled_de_list[idx].de_offset_index = idx;
    }
    scmi_telemetry_ctx.total_de_enabled_count =
        FWK_ARRAY_SIZE(test_enabled_de_list);

    status = scmi_telemetry_de_configure_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(SCMI_SUCCESS, captured_de_configure.status);
    TEST_ASSERT_EQUAL_UINT32(3U, disable_call_count);
    TEST_ASSERT_EQUAL_UINT32(2U, disabled_de_list[0].de_offset_index);
    TEST_ASSERT_EQUAL_UINT32(1U, disabled_de_list[1].de_offset_index);
    TEST_ASSERT_EQUAL_UINT32(0U, disabled_de_list[2].de_offset_index);
    TEST_ASSERT_EQUAL_UINT32(0U, scmi_telemetry_ctx.total_de_enabled_count);
}

/* Verify disable-all preserves remaining state after a partial failure. */
void test_de_configure_disable_all_preserves_partial_failure_state(void)
{
    int status;
    unsigned int idx;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_de_configure_a2p request = {
        .flags = SCMI_TELEMETRY_DE_CONFIGURE_ALL_DE_DISABLE_MASK,
    };

    for (idx = 0U; idx < FWK_ARRAY_SIZE(test_enabled_de_list); ++idx) {
        test_enabled_de_list[idx].valid = 1U;
        test_enabled_de_list[idx].de_offset_index = idx;
    }
    scmi_telemetry_ctx.total_de_enabled_count =
        FWK_ARRAY_SIZE(test_enabled_de_list);
    disable_fail_call = 2U;

    status = scmi_telemetry_de_configure_handler(
        service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_E_DEVICE, status);
    TEST_ASSERT_EQUAL(SCMI_GENERIC_ERROR, captured_status);
    TEST_ASSERT_EQUAL(sizeof(captured_status), captured_respond_size);
    TEST_ASSERT_EQUAL_UINT32(2U, disable_call_count);
    TEST_ASSERT_EQUAL_UINT32(2U, scmi_telemetry_ctx.total_de_enabled_count);
    TEST_ASSERT_EQUAL_UINT32(0U, test_enabled_de_list[0].de_offset_index);
    TEST_ASSERT_EQUAL_UINT32(1U, test_enabled_de_list[1].de_offset_index);
}

/* Verify reset succeeds and clears protocol state when no DE is enabled. */
void test_reset_with_no_enabled_de_clears_runtime_state(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_reset_a2p request = { .flags = 0U };

    memset(test_enabled_de_list, 0xA5, sizeof(test_enabled_de_list));
    scmi_telemetry_ctx.current_sampling_rate = 1000U;
    scmi_telemetry_ctx.telemetry_enable = true;

    status =
        scmi_telemetry_reset_handler(service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(SCMI_SUCCESS, captured_status);
    TEST_ASSERT_EQUAL(
        sizeof(struct scmi_telemetry_reset_p2a), captured_respond_size);
    TEST_ASSERT_EQUAL_UINT32(0U, telemetry_disable_call_count);
    TEST_ASSERT_EQUAL_UINT32(0U, disable_call_count);
    TEST_ASSERT_EQUAL_UINT32(1U, reset_call_count);
    TEST_ASSERT_EQUAL_UINT32(0U, scmi_telemetry_ctx.total_de_enabled_count);
    TEST_ASSERT_EQUAL_UINT32(0U, scmi_telemetry_ctx.current_sampling_rate);
    TEST_ASSERT_FALSE(scmi_telemetry_ctx.telemetry_enable);
    TEST_ASSERT_EACH_EQUAL_UINT8(
        0U, test_enabled_de_list, sizeof(test_enabled_de_list));
}

/* Verify reset delegates infrastructure cleanup to generic telemetry. */
void test_reset_delegates_to_generic_reset_and_clears_protocol_state(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_reset_a2p request = { .flags = 0U };
    unsigned int idx;

    for (idx = 0U; idx < FWK_ARRAY_SIZE(test_enabled_de_list); ++idx) {
        test_enabled_de_list[idx].valid = 1U;
        test_enabled_de_list[idx].de_offset_index = idx;
    }
    scmi_telemetry_ctx.total_de_enabled_count =
        FWK_ARRAY_SIZE(test_enabled_de_list);

    status =
        scmi_telemetry_reset_handler(service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(SCMI_SUCCESS, captured_status);
    TEST_ASSERT_EQUAL_UINT32(0U, telemetry_disable_call_count);
    TEST_ASSERT_EQUAL_UINT32(0U, disable_call_count);
    TEST_ASSERT_EQUAL_UINT32(1U, reset_call_count);
    TEST_ASSERT_EQUAL_UINT32(0U, scmi_telemetry_ctx.total_de_enabled_count);
    TEST_ASSERT_EQUAL_UINT32(0U, scmi_telemetry_ctx.current_sampling_rate);
    TEST_ASSERT_FALSE(scmi_telemetry_ctx.telemetry_enable);
    TEST_ASSERT_EACH_EQUAL_UINT8(
        0U, test_enabled_de_list, sizeof(test_enabled_de_list));
}

/* Verify a lower telemetry reset failure is reported to the agent. */
void test_reset_propagates_lower_reset_failure(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_reset_a2p request = { .flags = 0U };

    test_enabled_de_list[0].valid = 1U;
    scmi_telemetry_ctx.total_de_enabled_count = 1U;
    scmi_telemetry_ctx.current_sampling_rate = 1000U;
    scmi_telemetry_ctx.telemetry_enable = true;
    test_reset_status = FWK_E_DEVICE;

    status =
        scmi_telemetry_reset_handler(service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_E_DEVICE, status);
    TEST_ASSERT_EQUAL(SCMI_PROTOCOL_ERROR, captured_status);
    TEST_ASSERT_EQUAL_UINT32(0U, telemetry_disable_call_count);
    TEST_ASSERT_EQUAL_UINT32(0U, disable_call_count);
    TEST_ASSERT_EQUAL_UINT32(1U, reset_call_count);
    TEST_ASSERT_EQUAL_UINT32(1U, scmi_telemetry_ctx.total_de_enabled_count);
    TEST_ASSERT_EQUAL_UINT32(1000U, scmi_telemetry_ctx.current_sampling_rate);
    TEST_ASSERT_TRUE(scmi_telemetry_ctx.telemetry_enable);
}

/* Verify reset rejects nonzero reserved request flags. */
void test_reset_rejects_nonzero_reserved_flags(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_reset_a2p request = { .flags = 1U };

    status =
        scmi_telemetry_reset_handler(service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_EQUAL(SCMI_INVALID_PARAMETERS, captured_status);
    TEST_ASSERT_EQUAL_UINT32(0U, telemetry_disable_call_count);
    TEST_ASSERT_EQUAL_UINT32(0U, disable_call_count);
    TEST_ASSERT_EQUAL_UINT32(0U, reset_call_count);
}

/* Verify reset reports unsupported when the platform feature is disabled. */
void test_reset_rejects_unsupported_platform_configuration(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_reset_a2p request = { .flags = 0U };

    scmi_telemetry_ctx.config = &test_scmi_telemetry_no_reset_config;

    status =
        scmi_telemetry_reset_handler(service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_E_SUPPORT, status);
    TEST_ASSERT_EQUAL(SCMI_NOT_SUPPORTED, captured_status);
    TEST_ASSERT_EQUAL_UINT32(0U, telemetry_disable_call_count);
    TEST_ASSERT_EQUAL_UINT32(0U, disable_call_count);
    TEST_ASSERT_EQUAL_UINT32(0U, reset_call_count);
}

/* Verify reset rejects a missing payload before sending a response. */
void test_reset_rejects_null_payload(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);

    status = scmi_telemetry_reset_handler(service_id, NULL);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_EQUAL_UINT32(0U, captured_respond_size);
    TEST_ASSERT_EQUAL_UINT32(0U, reset_call_count);
}

/* Verify reset remains successful when repeated with no enabled DEs. */
void test_reset_repeated_with_no_enabled_de_succeeds(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_reset_a2p request = { .flags = 0U };

    status =
        scmi_telemetry_reset_handler(service_id, (const uint32_t *)&request);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status =
        scmi_telemetry_reset_handler(service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(2U, reset_call_count);
    TEST_ASSERT_EQUAL_UINT32(0U, telemetry_disable_call_count);
    TEST_ASSERT_EQUAL_UINT32(0U, disable_call_count);
}

/* Verify response transport errors are returned by the reset handler. */
void test_reset_propagates_response_failure(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);
    const struct scmi_telemetry_reset_a2p request = { .flags = 0U };

    test_respond_status = FWK_E_DEVICE;

    status =
        scmi_telemetry_reset_handler(service_id, (const uint32_t *)&request);

    TEST_ASSERT_EQUAL(FWK_E_DEVICE, status);
    TEST_ASSERT_EQUAL_UINT32(1U, reset_call_count);
}

int scmi_telemetry_test_main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_negotiate_protocol_version_accepts_version_1_0);
    RUN_TEST(test_negotiate_protocol_version_rejects_unsupported_minor);
    RUN_TEST(test_negotiate_protocol_version_rejects_unsupported_major);
    RUN_TEST(test_negotiate_protocol_version_rejects_malformed_payload);
    RUN_TEST(test_message_attributes_reports_version_negotiation);
    RUN_TEST(test_message_handler_rejects_sparse_message_id);
    RUN_TEST(test_negotiate_protocol_version_can_be_repeated);
    RUN_TEST(test_negotiate_protocol_version_propagates_response_failure);
    RUN_TEST(test_protocol_attributes_reports_default_block_timestamp_rate);
    RUN_TEST(test_protocol_message_attributes_rejects_out_of_range_message_id);
    RUN_TEST(test_list_shmti_caps_response_and_reports_agent_physical_address);
    RUN_TEST(test_de_configure_disable_all_reports_zero_block_timestamp_offset);
    RUN_TEST(test_de_configure_disable_all_empty_returns_success);
    RUN_TEST(test_de_configure_already_enabled_returns_success);
    RUN_TEST(test_de_configure_already_enabled_rejects_timestamp_mode_change);
    RUN_TEST(test_de_configure_disables_enabled_de);
    RUN_TEST(test_de_configure_already_disabled_returns_success);
    RUN_TEST(test_de_configure_disable_invalid_de_returns_error);
    RUN_TEST(test_list_update_intervals_out_of_range_index);
    RUN_TEST(test_de_enabled_list_out_of_range_index);
    RUN_TEST(test_de_enabled_list_event_group_selector_not_supported);
    RUN_TEST(test_config_set_preserves_telemetry_enable_failure);
    RUN_TEST(
        test_config_set_enable_without_enabled_de_returns_invalid_parameters);
    RUN_TEST(test_config_set_maps_invalid_sampling_rate);
    RUN_TEST(test_config_set_rejects_sampling_rate_converted_to_zero);
    RUN_TEST(test_de_configure_event_group_selector_not_supported);
    RUN_TEST(test_list_update_intervals_rejects_reserved_bits);
    RUN_TEST(test_de_configure_rejects_reserved_bits);
    RUN_TEST(test_de_enabled_list_rejects_reserved_bits);
    RUN_TEST(test_config_set_rejects_reserved_bits);
    RUN_TEST(test_config_set_disable_ignores_sampling_rate);
    RUN_TEST(test_config_set_async_mode_ignores_sampling_rate);
    RUN_TEST(test_config_get_rejects_reserved_bits);
    RUN_TEST(test_reset_rejects_reserved_bits);
    RUN_TEST(test_list_update_intervals_validates_selectors);
    RUN_TEST(test_config_set_validates_selectors);
    RUN_TEST(test_config_get_validates_selectors);
    RUN_TEST(test_config_get_reports_shmti_mode);
    RUN_TEST(test_config_get_reports_disabled_shmti_mode);
    RUN_TEST(test_de_configure_maximum_enabled_de_count_returns_out_of_range);
    RUN_TEST(test_de_configure_no_shmti_capacity_returns_out_of_range);
    RUN_TEST(test_de_configure_disable_all_with_single_de_succeeds);
    RUN_TEST(test_de_configure_disable_all_with_multiple_de_succeeds);
    RUN_TEST(test_de_configure_disable_all_preserves_partial_failure_state);
    RUN_TEST(test_reset_with_no_enabled_de_clears_runtime_state);
    RUN_TEST(test_reset_delegates_to_generic_reset_and_clears_protocol_state);
    RUN_TEST(test_reset_propagates_lower_reset_failure);
    RUN_TEST(test_reset_rejects_nonzero_reserved_flags);
    RUN_TEST(test_reset_rejects_unsupported_platform_configuration);
    RUN_TEST(test_reset_rejects_null_payload);
    RUN_TEST(test_reset_repeated_with_no_enabled_de_succeeds);
    RUN_TEST(test_reset_propagates_response_failure);
    return UNITY_END();
}

#if !defined(TEST_ON_TARGET)
int main(void)
{
    return scmi_telemetry_test_main();
}
#endif
