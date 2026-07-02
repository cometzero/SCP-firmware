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
#define TEST_SHMTI_ID            0U
#define TEST_SHMTI_COUNT         6U
#define TEST_SHMTI_LENGTH        0x4000U
#define TEST_SI_LOCAL_SHMTI_ADDR UINT64_C(0xE022C000)
#define TEST_AP_PHYS_SHMTI_ADDR  UINT64_C(0x001FC000)

static struct scmi_telemetry_list_shmti_p2a captured_header;
static struct scmi_telemetry_shmti_desc captured_shmti_desc[TEST_SHMTI_COUNT];
static struct scmi_telemetry_protocol_attributes_p2a captured_attributes;
static struct scmi_telemetry_de_configure_p2a captured_de_configure;
static size_t captured_respond_size;
static const void *captured_respond_payload;
static telemetry_de_handle_st test_enabled_de_list[1];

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
    if ((payload != NULL) && (size == sizeof(captured_de_configure))) {
        memcpy(&captured_de_configure, payload, size);
    }

    return FWK_SUCCESS;
}

static int test_get_num_de(uint32_t *num_de)
{
    *num_de = 1U;

    return FWK_SUCCESS;
}

static int test_disable_de(telemetry_de_handle_st de_handle)
{
    return FWK_SUCCESS;
}

static const struct mod_scmi_from_protocol_api test_scmi_api = {
    .get_agent_id = test_get_agent_id,
    .get_max_payload_size = test_get_max_payload_size,
    .write_payload = test_write_payload,
    .respond = test_respond,
};

static const struct mod_telemetry_protocol_support_api test_telemetry_api = {
    .get_num_de = test_get_num_de,
    .disable_de = test_disable_de,
};

void setUp(void)
{
    memset(&captured_header, 0, sizeof(captured_header));
    memset(&captured_shmti_desc, 0, sizeof(captured_shmti_desc));
    memset(&captured_attributes, 0, sizeof(captured_attributes));
    memset(&captured_de_configure, 0, sizeof(captured_de_configure));
    memset(&test_enabled_de_list, 0, sizeof(test_enabled_de_list));
    captured_respond_size = 0U;
    captured_respond_payload = NULL;

    memset(&scmi_telemetry_ctx, 0, sizeof(scmi_telemetry_ctx));
    scmi_telemetry_ctx.config = &test_scmi_telemetry_config;
    scmi_telemetry_ctx.scmi_api = &test_scmi_api;
    scmi_telemetry_ctx.telemetry_api = &test_telemetry_api;
    scmi_telemetry_ctx.de_enabled_list = test_enabled_de_list;
}

void tearDown(void)
{
}

void test_protocol_attributes_reports_default_block_timestamp_rate(void)
{
    int status;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);

    status = protocol_attributes_handler(service_id, NULL);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(sizeof(captured_attributes), captured_respond_size);
    TEST_ASSERT_EQUAL(SCMI_SUCCESS, captured_attributes.status);
    TEST_ASSERT_EQUAL(1U, captured_attributes.num_de);
    TEST_ASSERT_EQUAL(0U, captured_attributes.default_blk_ts_rate);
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

int scmi_telemetry_test_main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_protocol_attributes_reports_default_block_timestamp_rate);
    RUN_TEST(test_list_shmti_caps_response_and_reports_agent_physical_address);
    RUN_TEST(test_de_configure_disable_all_reports_zero_block_timestamp_offset);
    return UNITY_END();
}

#if !defined(TEST_ON_TARGET)
int main(void)
{
    return scmi_telemetry_test_main();
}
#endif
