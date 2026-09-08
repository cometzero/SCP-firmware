
/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "unity.h"

#include <Mockfwk_id.h>
#include <Mockfwk_module.h>

#include <fwk_module_idx.h>
#include UNIT_TEST_SRC
#include "config_ras_defines.h"
#include "mod_ssu.h"
#include "si0_cfgd_ssu.h"

int fwk_interrupt_set_intr_priority(unsigned int interrupt, unsigned int val)
{
    (void)interrupt;
    (void)val;

    return 0;
}

static int bind_callback(
    fwk_id_t target_id,
    fwk_id_t api_id,
    const void *api,
    int cmock_num_calls)
{
    switch (cmock_num_calls) {
    case 0:
        TEST_ASSERT_EQUAL_UINT(FWK_ID_TYPE_ELEMENT, target_id.common.type);
        TEST_ASSERT_EQUAL_UINT(FWK_MODULE_IDX_SSU, target_id.common.module_idx);
        TEST_ASSERT_EQUAL_UINT(
            CONFIG_SSU_ELEMENT_IDX, target_id.element.element_idx);
        TEST_ASSERT_EQUAL_UINT(FWK_ID_TYPE_API, api_id.common.type);
        TEST_ASSERT_EQUAL_UINT(FWK_MODULE_IDX_SSU, api_id.common.module_idx);
        TEST_ASSERT_EQUAL_UINT(MOD_SSU_SYS_API_IDX, api_id.api.api_idx);
        TEST_ASSERT_EQUAL_PTR(&ras_ctx.ssu_sys_reg_api_ctx, api);
        break;

    case 1:
        TEST_ASSERT_EQUAL_UINT(FWK_ID_TYPE_MODULE, target_id.common.type);
        TEST_ASSERT_EQUAL_UINT(
            FWK_MODULE_IDX_CMN_CYPRUS, target_id.common.module_idx);
        TEST_ASSERT_EQUAL_UINT(FWK_ID_TYPE_API, api_id.common.type);
        TEST_ASSERT_EQUAL_UINT(
            FWK_MODULE_IDX_CMN_CYPRUS, api_id.common.module_idx);
        TEST_ASSERT_EQUAL_UINT(MOD_CMN_CYPRUS_API_IDX_RAS, api_id.api.api_idx);
        TEST_ASSERT_EQUAL_PTR(&ras_ctx.cmn_ras_api, api);
        break;

    case 2:
        TEST_ASSERT_EQUAL_UINT(FWK_ID_TYPE_MODULE, target_id.common.type);
        TEST_ASSERT_EQUAL_UINT(
            FWK_MODULE_IDX_SCMI_SYSTEM_POWER, target_id.common.module_idx);
        TEST_ASSERT_EQUAL_UINT(FWK_ID_TYPE_API, api_id.common.type);
        TEST_ASSERT_EQUAL_UINT(
            FWK_MODULE_IDX_SCMI_SYSTEM_POWER, api_id.common.module_idx);
        TEST_ASSERT_EQUAL_UINT(
            MOD_SCMI_SYSTEM_POWER_API_IDX_RESET, api_id.api.api_idx);
        TEST_ASSERT_EQUAL_PTR(&system_power_reset_api, api);
        break;

    default:
        TEST_FAIL_MESSAGE("Unexpected fwk_module_bind call");
        break;
    }

    return FWK_SUCCESS;
}

void setUp(void)
{
    /* Do Nothing */
}
void tearDown(void)
{
    /* Do Nothing */
}
void test_ras_handlers_init(void)
{
    int status;
    uint8_t dummy_data = 0;

    fwk_module_bind_ExpectAnyArgsAndReturn(FWK_SUCCESS);

    /* Tests the IP count sanity */
    status =
        mod_ras_handler_init(fwk_module_id_ras_handlers, IPCOUNT, &dummy_data);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}
void test_ras_handlers_failed_init(void)
{
    int status;
    /* Tests the IP count sanity */
    status = mod_ras_handler_init(fwk_module_id_ras_handlers, 0, NULL);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}
void test_ras_handlers_search_by_intr_id(void)
{
    int status;
    uint8_t dummy_data = 0;

    fwk_module_bind_ExpectAnyArgsAndReturn(FWK_SUCCESS);

    status =
        mod_ras_handler_init(fwk_module_id_ras_handlers, IPCOUNT, &dummy_data);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    /* Simulate Element Initialisation */
    for (unsigned int idx = RAS_CLUSTERX_IP_IDX; idx < IPCOUNT; idx++) {
        struct mod_ras_desc desc = {
            .type = MOD_RAS_DESC_TYPE_ISR,
            .isr_desc = valid_intr_desc[idx],
        };
        fwk_id_t element_id = FWK_ID_ELEMENT(FWK_MODULE_IDX_TEST_MODULE, idx);
        fwk_id_get_element_idx_ExpectAndReturn(element_id, idx);
        status = mod_ras_handler_elements_init(element_id, IPCOUNT, &desc);
        TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
        unsigned fidx =
            find_isr_descriptor_idx(TEST_RAS_CLUSTERX_INTR_IDX + idx);
        /* The result should be the same index since we are searching the same
         * list*/
        TEST_ASSERT_EQUAL(idx, fidx);
    }
}
void test_bind_all_binds_success(void)
{
    struct mod_ras_config cfg = {
        .ssu_sys_elem_id =
            FWK_ID_ELEMENT(FWK_MODULE_IDX_SSU, CONFIG_SSU_ELEMENT_IDX),
    };

    ras_ctx.ras_config = &cfg;
    // Stub the type-check to always pass
    fwk_id_is_type_ExpectAnyArgsAndReturn(true);
    fwk_module_bind_StubWithCallback(bind_callback);
    fwk_module_bind_ExpectAnyArgsAndReturn(FWK_SUCCESS);
    fwk_module_bind_ExpectAnyArgsAndReturn(FWK_SUCCESS);
    int result = ras_handler_bind(fwk_module_id_ras_handlers, 0);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, result);
}
int ras_handlers_test_main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_ras_handlers_init);
    RUN_TEST(test_ras_handlers_failed_init);
    RUN_TEST(test_ras_handlers_search_by_intr_id);
    RUN_TEST(test_bind_all_binds_success);
    /* TODO Request Bind and Bind functions need to be tested */
    return UNITY_END();
}
#if !defined(TEST_ON_TARGET)
int main(void)
{
    return ras_handlers_test_main();
}
#endif
