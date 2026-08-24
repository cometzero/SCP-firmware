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
#include <Mockmod_scmi_perf_extra.h>
#include <config_scmi_perf.h>

#include <mod_dvfs.h>
#include <mod_scmi_perf.h>

#include <fwk_element.h>
#include <fwk_macros.h>

#ifdef BUILD_HAS_SCMI_PERF_PROTOCOL_OPS
#    include <scmi_perf_protocol_ops.c>
#endif

#include UNIT_TEST_SRC

#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
static unsigned int test_set_level_call_count;
static fwk_id_t test_set_level_domain_id;
static uintptr_t test_set_level_agent_id;
static uint32_t test_set_level_value;

static int test_set_level(
    fwk_id_t domain_id,
    uintptr_t agent_id,
    uint32_t level)
{
    test_set_level_call_count++;
    test_set_level_domain_id = domain_id;
    test_set_level_agent_id = agent_id;
    test_set_level_value = level;

    return FWK_SUCCESS;
}

static const struct mod_dvfs_domain_api test_dvfs_api = {
    .set_level = test_set_level,
};
#endif

void setUp(void)
{
    scmi_perf_ctx.config = config_scmi_perf.data;
    scmi_perf_ctx.domain_count = scmi_perf_ctx.config->perf_doms_count;
#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
    qos_transition = (struct perf_qos_transition_ctx){ 0 };
    test_set_level_call_count = 0U;
#endif
}

void tearDown(void)
{
}

void utest_scmi_perf_init_null_config(void)
{
    int status;

    status = scmi_perf_init(FWK_ID_MODULE(FWK_MODULE_IDX_SCMI_PERF), 0, NULL);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void utest_scmi_perf_init_empty_domains(void)
{
    int status;
    fwk_id_t module_id;
    struct mod_scmi_perf_config config;

    config.domains = NULL;

    module_id = FWK_ID_MODULE(FWK_MODULE_IDX_SCMI_PERF);
    status = scmi_perf_init(module_id, 0, &config);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void utest_scmi_perf_init_no_dvfs_domains(void)
{
    int status;
    fwk_id_t module_id;
    size_t dummy_count = 0;

    fwk_module_get_element_count_ExpectAnyArgsAndReturn(0);
    fwk_module_get_element_count_ReturnThruPtr_mod_elem_count(&dummy_count);

    module_id = FWK_ID_MODULE(FWK_MODULE_IDX_SCMI_PERF);
    status = scmi_perf_init(module_id, 0, &perf_config);

    TEST_ASSERT_EQUAL(FWK_E_SUPPORT, status);
}

void utest_scmi_perf_bind_round_one(void)
{
    int status;
    fwk_id_t id;

    id = FWK_ID_MODULE(FWK_MODULE_IDX_SCMI_PERF);
    status = scmi_perf_bind(id, 1);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

void utest_scmi_perf_bind_scmi_bind(void)
{
    int status;
    fwk_id_t id;

    id = FWK_ID_MODULE(FWK_MODULE_IDX_SCMI_PERF);

    fwk_module_bind_ExpectAnyArgsAndReturn(FWK_E_ACCESS);
    status = scmi_perf_bind(id, 0);

    TEST_ASSERT_EQUAL(FWK_E_ACCESS, status);
}

void utest_scmi_perf_process_bind_request_update_api_invalid_source(void)
{
    int status;
    fwk_id_t source_id, target_id, api_id;
    struct mod_scmi_to_protocol_api *api;

    source_id = fwk_module_id_scmi; /* Only DVFS can use this API */
    target_id = fwk_module_id_scmi_perf;
    api_id =
        FWK_ID_API(FWK_MODULE_IDX_SCMI_PERF, MOD_SCMI_PERF_DVFS_UPDATE_API);

    fwk_id_get_api_idx_ExpectAndReturn(api_id, MOD_SCMI_PERF_DVFS_UPDATE_API);
    fwk_id_is_equal_ExpectAndReturn(source_id, fwk_module_id_dvfs, false);

    status = scmi_perf_process_bind_request(
        source_id, target_id, api_id, (const void **)&api);

    TEST_ASSERT_EQUAL(FWK_E_ACCESS, status);
}

void utest_scmi_perf_process_bind_request_update_api(void)
{
    int status;
    fwk_id_t source_id, target_id, api_id;
    struct mod_scmi_to_protocol_api *api;

    source_id = fwk_module_id_dvfs; /* Only DVFS can use this API */
    target_id = fwk_module_id_scmi_perf;
    api_id =
        FWK_ID_API(FWK_MODULE_IDX_SCMI_PERF, MOD_SCMI_PERF_DVFS_UPDATE_API);

    fwk_id_get_api_idx_ExpectAndReturn(api_id, MOD_SCMI_PERF_DVFS_UPDATE_API);
    fwk_id_is_equal_ExpectAndReturn(source_id, fwk_module_id_dvfs, true);

    status = scmi_perf_process_bind_request(
        source_id, target_id, api_id, (const void **)&api);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(&perf_update_api, api);
}

void utest_scmi_perf_process_bind_request_invalid_api(void)
{
    int status;
    fwk_id_t source_id, target_id, api_id;
    struct mod_scmi_to_protocol_api *api;

    source_id = fwk_module_id_scmi;
    target_id = fwk_module_id_scmi_perf;
    api_id = FWK_ID_API(FWK_MODULE_IDX_SCMI_PERF, MOD_SCMI_PERF_API_COUNT);

    fwk_id_get_api_idx_ExpectAndReturn(api_id, MOD_SCMI_PERF_API_COUNT);

    status = scmi_perf_process_bind_request(
        source_id, target_id, api_id, (const void **)&api);

    TEST_ASSERT_EQUAL(FWK_E_ACCESS, status);
}

#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
void utest_scmi_perf_restore_qos_victim(void)
{
    int status;

    scmi_perf_ctx.dvfs_api = &test_dvfs_api;
    qos_transition = (struct perf_qos_transition_ctx){
        .phase = PERF_QOS_TRANSITION_BOOST,
        .agent_id = 2U,
        .victim_idx = 1U,
        .victim_original_level = 200U,
        .restore_victim = true,
    };

    status = perf_restore_qos_victim(FWK_E_ACCESS);

    TEST_ASSERT_EQUAL(FWK_E_ACCESS, status);
    TEST_ASSERT_EQUAL_UINT32(1U, test_set_level_call_count);
    TEST_ASSERT_EQUAL_UINT32(
        FWK_ID_ELEMENT(FWK_MODULE_IDX_DVFS, 1U).value,
        test_set_level_domain_id.value);
    TEST_ASSERT_EQUAL_UINT32(2U, test_set_level_agent_id);
    TEST_ASSERT_EQUAL_UINT32(200U, test_set_level_value);
    TEST_ASSERT_EQUAL(PERF_QOS_TRANSITION_WAIT_RESTORE, qos_transition.phase);
}

void utest_scmi_perf_qos_transition_skips_completed_throttle(void)
{
    int status;
    struct fwk_event event = {
        .id = FWK_ID_EVENT_INIT(
            FWK_MODULE_IDX_SCMI_PERF, SCMI_PERF_EVENT_IDX_QOS_POWER_TRANSITION),
        .source_id = FWK_ID_MODULE_INIT(FWK_MODULE_IDX_SCMI),
        .target_id = FWK_ID_MODULE_INIT(FWK_MODULE_IDX_SCMI_PERF),
    };
    struct perf_opp_table empty_opp_table = { 0 };
    struct scmi_perf_domain_ctx domain_ctx_table[2] = {
        [0] = {
            .opp_table = &empty_opp_table,
        },
        [1] = {
            .curr_level = 100U,
        },
    };

    scmi_perf_ctx.domain_ctx_table = domain_ctx_table;
    qos_transition = (struct perf_qos_transition_ctx){
        .phase = PERF_QOS_TRANSITION_THROTTLE,
        .requester_idx = 0U,
        .requested_level = 200U,
        .victim_idx = 1U,
        .victim_level = 100U,
    };

    fwk_id_get_event_idx_ExpectAnyArgsAndReturn(
        SCMI_PERF_EVENT_IDX_QOS_POWER_TRANSITION);
    fwk_id_get_event_idx_ExpectAnyArgsAndReturn(
        SCMI_PERF_EVENT_IDX_QOS_POWER_TRANSITION);
    status = scmi_perf_process_event(&event, NULL);

    TEST_ASSERT_EQUAL(FWK_E_DATA, status);
    TEST_ASSERT_EQUAL_UINT32(0U, test_set_level_call_count);
    TEST_ASSERT_EQUAL(PERF_QOS_TRANSITION_IDLE, qos_transition.phase);
}

void utest_scmi_perf_qos_transition_completes_requester(void)
{
    struct scmi_perf_domain_ctx domain_ctx_table[1] = { 0 };
    fwk_id_t domain_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_DVFS, 0U);

    scmi_perf_ctx.domain_ctx_table = domain_ctx_table;
    qos_transition = (struct perf_qos_transition_ctx){
        .phase = PERF_QOS_TRANSITION_WAIT_BOOST,
        .requester_idx = 0U,
        .requested_level = 200U,
    };
    fwk_id_get_element_idx_ExpectAndReturn(domain_id, 0U);
    fwk_id_get_element_idx_ExpectAndReturn(domain_id, 0U);

    scmi_perf_notify_level_updated(domain_id, 0U, 200U, FWK_SUCCESS);

    TEST_ASSERT_EQUAL_UINT32(200U, domain_ctx_table[0].curr_level);
    TEST_ASSERT_EQUAL(PERF_QOS_TRANSITION_IDLE, qos_transition.phase);
}
#endif

int scmi_perf_test_main(void)
{
    UNITY_BEGIN();

    RUN_TEST(utest_scmi_perf_init_null_config);
    RUN_TEST(utest_scmi_perf_init_empty_domains);
    RUN_TEST(utest_scmi_perf_init_no_dvfs_domains);

    RUN_TEST(utest_scmi_perf_bind_round_one);
    RUN_TEST(utest_scmi_perf_bind_scmi_bind);

    RUN_TEST(utest_scmi_perf_process_bind_request_update_api_invalid_source);
    RUN_TEST(utest_scmi_perf_process_bind_request_update_api);

    RUN_TEST(utest_scmi_perf_process_bind_request_invalid_api);

#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
    RUN_TEST(utest_scmi_perf_restore_qos_victim);
    RUN_TEST(utest_scmi_perf_qos_transition_skips_completed_throttle);
    RUN_TEST(utest_scmi_perf_qos_transition_completes_requester);
#endif

    return UNITY_END();
}

#if !defined(TEST_ON_TARGET)
int main(void)
{
    return scmi_perf_test_main();
}
#endif
