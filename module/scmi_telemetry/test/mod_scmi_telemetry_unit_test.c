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
#define TEST_SHMTI_LENGTH        0x4000U
#define TEST_SI_LOCAL_SHMTI_ADDR UINT64_C(0xE022C000)
#define TEST_AP_PHYS_SHMTI_ADDR  UINT64_C(0x001FC000)

static struct scmi_telemetry_list_shmti_p2a captured_header;
static struct scmi_telemetry_shmti_desc captured_shmti_desc;
static size_t captured_respond_size;
static const void *captured_respond_payload;

static const struct mod_telemetry_shmti_info test_shmti_list[] = {
    [0] = {
        .shmti_id = TEST_SHMTI_ID,
        .start_addr = (uintptr_t)TEST_SI_LOCAL_SHMTI_ADDR,
        .length = TEST_SHMTI_LENGTH,
    },
};

static const struct mod_scmi_telemetry_agent_shmti_config test_agent_shmtis[] = {
    [0] = {
        .shmti_id = TEST_SHMTI_ID,
        .start_addr = TEST_AP_PHYS_SHMTI_ADDR,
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
};

static int test_get_agent_id(fwk_id_t service_id, unsigned int *agent_id)
{
    *agent_id = TEST_AGENT_ID;

    return FWK_SUCCESS;
}

static int test_get_max_payload_size(fwk_id_t service_id, size_t *size)
{
    *size = sizeof(struct scmi_telemetry_list_shmti_p2a) +
        sizeof(struct scmi_telemetry_shmti_desc);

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
        TEST_ASSERT_EQUAL(sizeof(captured_header), offset);
        TEST_ASSERT_EQUAL(sizeof(captured_shmti_desc), size);
        memcpy(&captured_shmti_desc, payload, sizeof(captured_shmti_desc));
    }

    return FWK_SUCCESS;
}

static int test_respond(fwk_id_t service_id, const void *payload, size_t size)
{
    captured_respond_payload = payload;
    captured_respond_size = size;

    return FWK_SUCCESS;
}

static const struct mod_scmi_from_protocol_api test_scmi_api = {
    .get_agent_id = test_get_agent_id,
    .get_max_payload_size = test_get_max_payload_size,
    .write_payload = test_write_payload,
    .respond = test_respond,
};

void setUp(void)
{
    memset(&captured_header, 0, sizeof(captured_header));
    memset(&captured_shmti_desc, 0, sizeof(captured_shmti_desc));
    captured_respond_size = 0U;
    captured_respond_payload = NULL;

    memset(&scmi_telemetry_ctx, 0, sizeof(scmi_telemetry_ctx));
    scmi_telemetry_ctx.config = &test_scmi_telemetry_config;
    scmi_telemetry_ctx.scmi_api = &test_scmi_api;
}

void tearDown(void)
{
}

void test_list_shmti_reports_agent_physical_address(void)
{
    int status;
    uint32_t index = 0U;
    fwk_id_t service_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_SCMI, 0);

    status = scmi_telemetry_list_shmti_handler(service_id, &index);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(SCMI_SUCCESS, captured_header.status);
    TEST_ASSERT_EQUAL(
        SCMI_TELEMETRY_LIST_SHMTI_TOTAL_SHMTI(0U, 1U),
        captured_header.num_shmti);
    TEST_ASSERT_NULL(captured_respond_payload);
    TEST_ASSERT_EQUAL(
        sizeof(captured_header) + sizeof(captured_shmti_desc),
        captured_respond_size);

    TEST_ASSERT_EQUAL(TEST_SHMTI_ID, captured_shmti_desc.shmti_id);
    TEST_ASSERT_EQUAL(
        (uint32_t)TEST_AP_PHYS_SHMTI_ADDR, captured_shmti_desc.addr_lo);
    TEST_ASSERT_EQUAL(
        (uint32_t)(TEST_AP_PHYS_SHMTI_ADDR >> 32), captured_shmti_desc.addr_hi);
    TEST_ASSERT_EQUAL(TEST_SHMTI_LENGTH, captured_shmti_desc.length);

    TEST_ASSERT_NOT_EQUAL(
        (uint32_t)TEST_SI_LOCAL_SHMTI_ADDR, captured_shmti_desc.addr_lo);
}

int scmi_telemetry_test_main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_list_shmti_reports_agent_physical_address);
    return UNITY_END();
}

#if !defined(TEST_ON_TARGET)
int main(void)
{
    return scmi_telemetry_test_main();
}
#endif
