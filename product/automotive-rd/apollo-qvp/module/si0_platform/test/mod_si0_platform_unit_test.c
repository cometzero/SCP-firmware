/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "si0_cfgd_scmi.h"
#include "unity.h"

#include <Mockfwk_id.h>
#include <Mockfwk_module.h>
#include <Mockfwk_notification.h>

#include <mod_power_domain.h>
#include <mod_ppu_v1.h>
#include <mod_si0_platform.h>
#include <mod_transport.h>

#include <fwk_module_idx.h>

#include <string.h>

#include UNIT_TEST_SRC

#include "Mocksi0_platform.h"
#include "config_si0_platform.h"

static int mock_sds_struct_write_status = FWK_SUCCESS;
static uint32_t mock_sds_struct_write_structure_id;
static unsigned int mock_sds_struct_write_offset;
static uint32_t mock_sds_struct_write_data;
static size_t mock_sds_struct_write_size;
static unsigned int mock_flow_step;
static unsigned int mock_start_rse_wait_count;
static unsigned int mock_cancel_rse_timeout_count;
static unsigned int mock_pd_get_state_count;
static unsigned int mock_pd_set_state_count;
static unsigned int mock_start_rse_wait_step;
static unsigned int mock_cancel_rse_timeout_step;
static unsigned int mock_reset_mailboxes_step;
static unsigned int mock_sds_struct_write_step;
static unsigned int mock_boot_primary_core_step;
static int mock_start_rse_wait_status;
static int mock_cancel_rse_timeout_status;

static int mock_sds_struct_write(
    uint32_t structure_id,
    unsigned int offset,
    const void *data,
    size_t size)
{
    mock_sds_struct_write_step = ++mock_flow_step;
    mock_sds_struct_write_structure_id = structure_id;
    mock_sds_struct_write_offset = offset;
    mock_sds_struct_write_data = *(const uint32_t *)data;
    mock_sds_struct_write_size = size;

    return mock_sds_struct_write_status;
}

static int mock_pd_get_state(fwk_id_t pd_id, unsigned int *state)
{
    (void)pd_id;

    mock_pd_get_state_count++;
    *state = MOD_PD_STATE_OFF;

    return FWK_SUCCESS;
}

static int mock_pd_set_state(
    fwk_id_t pd_id,
    bool resp_requested,
    uint32_t state)
{
    (void)pd_id;
    (void)resp_requested;
    (void)state;

    mock_pd_set_state_count++;
    mock_boot_primary_core_step = ++mock_flow_step;

    return FWK_SUCCESS;
}

static int mock_get_scmi_element_count(
    fwk_id_t module_id,
    size_t *element_count,
    int call_count)
{
    (void)module_id;
    (void)call_count;

    mock_reset_mailboxes_step = ++mock_flow_step;
    *element_count = 0U;

    return FWK_SUCCESS;
}

static struct mod_pd_restricted_api mock_pd_restricted_api = {
    .set_state = mock_pd_set_state,
    .get_state = mock_pd_get_state,
};

void setUp(void)
{
    memset(&si0_platform_ctx, 0, sizeof(si0_platform_ctx));

    mock_sds_struct_write_status = FWK_SUCCESS;
    mock_sds_struct_write_structure_id = 0U;
    mock_sds_struct_write_offset = 0U;
    mock_sds_struct_write_data = 0U;
    mock_sds_struct_write_size = 0U;
    mock_flow_step = 0U;
    mock_start_rse_wait_count = 0U;
    mock_cancel_rse_timeout_count = 0U;
    mock_pd_get_state_count = 0U;
    mock_pd_set_state_count = 0U;
    mock_start_rse_wait_step = 0U;
    mock_cancel_rse_timeout_step = 0U;
    mock_reset_mailboxes_step = 0U;
    mock_sds_struct_write_step = 0U;
    mock_boot_primary_core_step = 0U;
    mock_start_rse_wait_status = FWK_SUCCESS;
    mock_cancel_rse_timeout_status = FWK_SUCCESS;
}

void tearDown(void)
{
    /* Do Nothing */
}

struct mod_si0_platform_config system_config = {
    .primary_cpu_mpid = 0,
    .rse_response_timeout_alarm_id =
        FWK_ID_SUB_ELEMENT_INIT(FWK_MODULE_IDX_TIMER, 0, 0),
};

const struct mod_transport_firmware_signal_api
    platform_rse_transport_signal_api = { 0 };

const void *get_rse_platform_transport_signal_api(void)
{
    return &platform_rse_transport_signal_api;
}

int platform_rse_bind(const struct mod_si0_platform_config *config)
{
    return FWK_SUCCESS;
}

void poll_rse_recovery(unsigned int generation)
{
}

int start_rse_recovery(void)
{
    return FWK_SUCCESS;
}

int complete_rse_recovery(const struct fwk_event *event)
{
    return FWK_SUCCESS;
}

int start_rse_warm_reset_response_wait(void)
{
    mock_start_rse_wait_count++;
    mock_start_rse_wait_step = ++mock_flow_step;

    return mock_start_rse_wait_status;
}

int cancel_rse_warm_reset_on_response_timeout(void)
{
    mock_cancel_rse_timeout_count++;
    mock_cancel_rse_timeout_step = ++mock_flow_step;

    return mock_cancel_rse_timeout_status;
}

void test_warm_reset_flow_executes_steps_in_expected_order(void)
{
    int status;
    struct fwk_event check_power_domains_event = {
        .id = mod_si0_platform_event_check_ppu_off,
    };
    struct fwk_event response_received_event = {
        .id = mod_si0_platform_event_rse_response_received,
    };
    const uint32_t reset_syndrome = SI0_WARM_RESET_SYNDROME_VALUE;
    const struct mod_sds_structure_desc sds_structure_desc = {
        .id = SDS_RESET_SYNDROME_STRUCT_ID,
        .size = sizeof(reset_syndrome),
    };
    static const struct mod_sds_api sds_api = {
        .struct_write = mock_sds_struct_write,
    };

    si0_platform_ctx.mod_pd_restricted_api = &mock_pd_restricted_api;
    si0_platform_ctx.sds_api = &sds_api;

    fwk_id_get_event_idx_ExpectAndReturn(
        check_power_domains_event.id, MOD_SI0_PLATFORM_CHECK_PD_OFF);

    status = si0_platform_process_event(&check_power_domains_event, NULL);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT(PC_CONFIGURED_CORES_COUNT, mock_pd_get_state_count);
    TEST_ASSERT_EQUAL_UINT(1U, mock_start_rse_wait_count);
    TEST_ASSERT_EQUAL_UINT(0U, mock_cancel_rse_timeout_count);
    TEST_ASSERT_EQUAL_UINT(0U, mock_pd_set_state_count);
    TEST_ASSERT_EQUAL_UINT(1U, mock_start_rse_wait_step);

    fwk_id_get_event_idx_ExpectAndReturn(
        response_received_event.id, MOD_SI0_PLATFORM_RSE_RESPONSE_RECEIVED);
    fwk_module_get_element_count_Stub(mock_get_scmi_element_count);
    fwk_module_get_data_ExpectAndReturn(
        sds_reset_syndrome_id, &sds_structure_desc);

    status = si0_platform_process_event(&response_received_event, NULL);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT(1U, mock_cancel_rse_timeout_count);
    TEST_ASSERT_EQUAL_UINT(1U, mock_pd_set_state_count);
    TEST_ASSERT_EQUAL_UINT(2U, mock_cancel_rse_timeout_step);
    TEST_ASSERT_EQUAL_UINT(3U, mock_reset_mailboxes_step);
    TEST_ASSERT_EQUAL_UINT(4U, mock_sds_struct_write_step);
    TEST_ASSERT_EQUAL_UINT(5U, mock_boot_primary_core_step);
}

void test_ras_warm_reset_response_restores_power_controls(void)
{
    int status;
    struct fwk_event response_received_event = {
        .id = mod_si0_platform_event_rse_response_received,
    };
    struct ppu_v1_ppu_reg ppu_reg = {
        .PWCR = 0U,
    };
    const struct mod_ppu_v1_pd_config ppu_config = {
        .pd_type = MOD_PD_TYPE_CORE,
        .ppu = {
            .reg_base = (uintptr_t)&ppu_reg,
        },
    };
    const uint32_t reset_syndrome = SI0_WARM_RESET_SYNDROME_VALUE;
    const uint32_t saved_pwcr = UINT32_C(0x12345678);
    const struct mod_sds_structure_desc sds_structure_desc = {
        .id = SDS_RESET_SYNDROME_STRUCT_ID,
        .size = sizeof(reset_syndrome),
    };
    static const struct mod_sds_api sds_api = {
        .struct_write = mock_sds_struct_write,
    };

    si0_platform_ctx.mod_pd_restricted_api = &mock_pd_restricted_api;
    si0_platform_ctx.sds_api = &sds_api;
    si0_platform_ctx.ras_recovery_in_progress = true;
    si0_platform_ctx.saved_ap_core_pwcr[0] = saved_pwcr;
    si0_platform_ctx.saved_ap_core_pwcr_mask = UINT32_C(1);

    fwk_id_get_event_idx_ExpectAndReturn(
        response_received_event.id, MOD_SI0_PLATFORM_RSE_RESPONSE_RECEIVED);
    fwk_module_get_element_count_Stub(mock_get_scmi_element_count);
    fwk_module_get_data_ExpectAndReturn(
        sds_reset_syndrome_id, &sds_structure_desc);
    fwk_module_get_data_ExpectAndReturn(
        FWK_ID_ELEMENT(FWK_MODULE_IDX_PPU_V1, 0), &ppu_config);

    status = si0_platform_process_event(&response_received_event, NULL);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_FALSE(si0_platform_ctx.ras_recovery_in_progress);
    TEST_ASSERT_EQUAL_UINT32(0U, si0_platform_ctx.saved_ap_core_pwcr_mask);
    TEST_ASSERT_EQUAL_UINT32(saved_pwcr, ppu_reg.PWCR);
    TEST_ASSERT_EQUAL_UINT(1U, mock_cancel_rse_timeout_count);
    TEST_ASSERT_EQUAL_UINT(1U, mock_pd_set_state_count);
}

void test_failed_rse_handshake_does_not_boot_primary_core(void)
{
    int status;
    struct fwk_event check_power_domains_event = {
        .id = mod_si0_platform_event_check_ppu_off,
    };
    struct fwk_event response_failed_event = {
        .id = mod_si0_platform_event_rse_response_failed,
    };

    si0_platform_ctx.mod_pd_restricted_api = &mock_pd_restricted_api;

    fwk_id_get_event_idx_ExpectAndReturn(
        check_power_domains_event.id, MOD_SI0_PLATFORM_CHECK_PD_OFF);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        si0_platform_process_event(&check_power_domains_event, NULL));

    fwk_id_get_event_idx_ExpectAndReturn(
        response_failed_event.id, MOD_SI0_PLATFORM_RSE_RESPONSE_FAILED);

    status = si0_platform_process_event(&response_failed_event, NULL);

    TEST_ASSERT_EQUAL(FWK_E_PANIC, status);
    TEST_ASSERT_EQUAL_UINT(1U, mock_start_rse_wait_count);
    TEST_ASSERT_EQUAL_UINT(1U, mock_cancel_rse_timeout_count);
    TEST_ASSERT_EQUAL_UINT(0U, mock_reset_mailboxes_step);
    TEST_ASSERT_EQUAL_UINT(0U, mock_sds_struct_write_step);
    TEST_ASSERT_EQUAL_UINT(0U, mock_pd_set_state_count);
}

void si0_platform_log_system_counter(void)
{
}
/*!
 * \brief SI0 Platform unit test: si0_platform_mod_init(),
 *
 *  \details Test successful initialization of si0_platform module
 */
void test_si0_platform_mod_init_success(void)
{
    int status;

    fwk_id_type_is_valid_ExpectAndReturn(
        system_config.rse_response_timeout_alarm_id, true);
    fwk_id_type_is_valid_ExpectAndReturn(system_config.transport_id, true);
    status =
        si0_platform_mod_init(fwk_module_id_si0_platform, 0, &system_config);

    TEST_ASSERT_EQUAL(status, FWK_SUCCESS);
}

/*!
 * \brief SI0 Platform unit test: si0_platform_bind(),
 *
 *  \details Test successful bind of si0_platform module
 */
void test_si0_platform_bind_success(void)
{
    int status;

    platform_power_mgmt_bind_ExpectAndReturn(FWK_SUCCESS);
    fwk_module_bind_IgnoreAndReturn(FWK_SUCCESS);

    status = si0_platform_bind(fwk_module_id_si0_platform, 0);

    TEST_ASSERT_EQUAL(status, FWK_SUCCESS);
}

/*!
 * \brief SI0 Platform unit test: si0_platform_bind(),
 *
 *  \details Test failure in bind of si0_platform module
 */
void test_si0_platform_bind_fail(void)
{
    int status;

    platform_power_mgmt_bind_ExpectAndReturn(FWK_E_DATA);
    fwk_module_bind_IgnoreAndReturn(FWK_E_DATA);

    status = si0_platform_bind(fwk_module_id_si0_platform, 0);

    TEST_ASSERT_EQUAL(status, FWK_E_DATA);
}

/*!
 * \brief SI0 Platform unit test: si0_platform_start(),
 *
 *  \details Test successful start of si0_platform module
 */
void test_si0_platform_mod_start_success(void)
{
    int status;
    struct fwk_event event = { 0 };
    event.id = mod_si0_platform_notification_subsys_init;
    event.source_id = fwk_module_id_si0_platform;
    unsigned int count = 0U;

    fwk_notification_notify_ExpectAndReturn(&event, &count, FWK_SUCCESS);

    fwk_id_get_element_idx_IgnoreAndReturn(0);
    fwk_module_get_element_name_IgnoreAndReturn("Test");

    fwk_id_t pd_transition_source_id =
        FWK_ID_ELEMENT(FWK_MODULE_IDX_POWER_DOMAIN, 0);
    fwk_id_build_element_id_ExpectAndReturn(
        fwk_module_id_power_domain, 0, pd_transition_source_id);

    fwk_id_t pd_transition_notification_id = FWK_ID_NOTIFICATION_INIT(
        FWK_MODULE_IDX_POWER_DOMAIN,
        MOD_PD_NOTIFICATION_IDX_POWER_STATE_TRANSITION);

    fwk_notification_subscribe_ExpectAndReturn(
        pd_transition_notification_id,
        pd_transition_source_id,
        fwk_module_id_si0_platform,
        FWK_SUCCESS);

    fwk_id_t mod_pd_notification_id_pre_warmreset = FWK_ID_NOTIFICATION_INIT(
        FWK_MODULE_IDX_POWER_DOMAIN, MOD_PD_NOTIFICATION_IDX_PRE_WARM_RESET);

    fwk_notification_subscribe_ExpectAndReturn(
        mod_pd_notification_id_pre_warmreset,
        FWK_ID_MODULE(FWK_MODULE_IDX_POWER_DOMAIN),
        fwk_module_id_si0_platform,
        FWK_SUCCESS);

    status = si0_platform_start(fwk_module_id_si0_platform);
    TEST_ASSERT_EQUAL(status, FWK_SUCCESS);
}

/*!
 * \brief SI0 Platform unit test: si0_platform_start(),
 *
 *  \details Test failure starting the si0_platform module
 */
void test_si0_platform_mod_start_pre_warmreset_fail_notification(void)
{
    int status;
    struct fwk_event event = { 0 };
    event.id = mod_si0_platform_notification_subsys_init;
    event.source_id = fwk_module_id_si0_platform;
    unsigned int count = 0U;

    fwk_notification_notify_ExpectAndReturn(&event, &count, FWK_E_DATA);

    fwk_id_get_element_idx_IgnoreAndReturn(0);
    fwk_module_get_element_name_IgnoreAndReturn("Test");

    fwk_id_t pd_transition_source_id =
        FWK_ID_ELEMENT(FWK_MODULE_IDX_POWER_DOMAIN, 0);
    fwk_id_build_element_id_ExpectAndReturn(
        fwk_module_id_power_domain, 0, pd_transition_source_id);

    fwk_id_t pd_transition_notification_id = FWK_ID_NOTIFICATION_INIT(
        FWK_MODULE_IDX_POWER_DOMAIN,
        MOD_PD_NOTIFICATION_IDX_POWER_STATE_TRANSITION);
    fwk_notification_subscribe_ExpectAndReturn(
        pd_transition_notification_id,
        pd_transition_source_id,
        fwk_module_id_si0_platform,
        FWK_E_DATA);

    status = si0_platform_start(fwk_module_id_si0_platform);
    TEST_ASSERT_EQUAL(status, FWK_E_PANIC);
}

/*!
 * \brief SI0 Platform unit test: si0_platform_start(),
 *
 *  \details Test failure starting the si0_platform module
 */
void test_si0_platform_mod_start_pd_trans_fail_notification(void)
{
    int status;
    struct fwk_event event = { 0 };
    event.id = mod_si0_platform_notification_subsys_init;
    event.source_id = fwk_module_id_si0_platform;
    unsigned int count = 0U;

    fwk_notification_notify_ExpectAndReturn(&event, &count, FWK_E_DATA);

    fwk_id_get_element_idx_IgnoreAndReturn(0);
    fwk_module_get_element_name_IgnoreAndReturn("Test");

    fwk_id_t pd_transition_source_id =
        FWK_ID_ELEMENT(FWK_MODULE_IDX_POWER_DOMAIN, 0);
    fwk_id_build_element_id_ExpectAndReturn(
        fwk_module_id_power_domain, 0, pd_transition_source_id);

    fwk_id_t pd_transition_notification_id = FWK_ID_NOTIFICATION_INIT(
        FWK_MODULE_IDX_POWER_DOMAIN,
        MOD_PD_NOTIFICATION_IDX_POWER_STATE_TRANSITION);
    fwk_notification_subscribe_ExpectAndReturn(
        pd_transition_notification_id,
        pd_transition_source_id,
        fwk_module_id_si0_platform,
        FWK_SUCCESS);

    fwk_id_t mod_pd_notification_id_pre_warmreset = FWK_ID_NOTIFICATION_INIT(
        FWK_MODULE_IDX_POWER_DOMAIN, MOD_PD_NOTIFICATION_IDX_PRE_WARM_RESET);

    fwk_notification_subscribe_ExpectAndReturn(
        mod_pd_notification_id_pre_warmreset,
        FWK_ID_MODULE(FWK_MODULE_IDX_POWER_DOMAIN),
        fwk_module_id_si0_platform,
        FWK_E_DATA);

    status = si0_platform_start(fwk_module_id_si0_platform);
    TEST_ASSERT_EQUAL(status, FWK_E_PANIC);
}

/*!
 * \brief SI0 Platform unit test: update_sds_reset_syndrome(),
 *
 *  \details Test successful reset syndrome write to SDS
 */
void test_update_sds_reset_syndrome_success(void)
{
    int status;
    const uint32_t reset_syndrome = 0x8U;
    const struct mod_sds_structure_desc sds_structure_desc = {
        .id = SDS_RESET_SYNDROME_STRUCT_ID,
        .size = sizeof(reset_syndrome),
    };
    static const struct mod_sds_api sds_api = {
        .struct_write = mock_sds_struct_write,
    };

    si0_platform_ctx.sds_api = &sds_api;
    fwk_module_get_data_ExpectAndReturn(
        sds_reset_syndrome_id, &sds_structure_desc);

    status = update_sds_reset_syndrome(reset_syndrome);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(
        sds_structure_desc.id, mock_sds_struct_write_structure_id);
    TEST_ASSERT_EQUAL(0U, mock_sds_struct_write_offset);
    TEST_ASSERT_EQUAL(reset_syndrome, mock_sds_struct_write_data);
    TEST_ASSERT_EQUAL(sizeof(reset_syndrome), mock_sds_struct_write_size);
}

/*!
 * \brief SI0 Platform unit test: update_sds_reset_syndrome(),
 *
 *  \details Test failure when SDS structure descriptor is unavailable
 */
void test_update_sds_reset_syndrome_fail_null_sds_desc(void)
{
    int status;
    static const struct mod_sds_api sds_api = {
        .struct_write = mock_sds_struct_write,
    };

    si0_platform_ctx.sds_api = &sds_api;
    fwk_module_get_data_ExpectAndReturn(sds_reset_syndrome_id, NULL);

    status = update_sds_reset_syndrome(0x8U);

    TEST_ASSERT_EQUAL(FWK_E_DATA, status);
}

/*!
 * \brief SI0 Platform unit test: update_sds_reset_syndrome(),
 *
 *  \details Test failure when SDS write operation fails
 */
void test_update_sds_reset_syndrome_fail_struct_write(void)
{
    int status;
    const uint32_t reset_syndrome = 0x8U;
    const struct mod_sds_structure_desc sds_structure_desc = {
        .id = SDS_RESET_SYNDROME_STRUCT_ID,
        .size = sizeof(reset_syndrome),
    };
    static const struct mod_sds_api sds_api = {
        .struct_write = mock_sds_struct_write,
    };

    mock_sds_struct_write_status = FWK_E_DEVICE;
    si0_platform_ctx.sds_api = &sds_api;
    fwk_module_get_data_ExpectAndReturn(
        sds_reset_syndrome_id, &sds_structure_desc);

    status = update_sds_reset_syndrome(reset_syndrome);

    TEST_ASSERT_EQUAL(FWK_E_DEVICE, status);
}

int si0_platform_test_main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_warm_reset_flow_executes_steps_in_expected_order);
    RUN_TEST(test_ras_warm_reset_response_restores_power_controls);
    RUN_TEST(test_failed_rse_handshake_does_not_boot_primary_core);
    RUN_TEST(test_si0_platform_mod_init_success);
    RUN_TEST(test_si0_platform_bind_success);
    RUN_TEST(test_si0_platform_bind_fail);
    RUN_TEST(test_si0_platform_mod_start_success);
    RUN_TEST(test_si0_platform_mod_start_pre_warmreset_fail_notification);
    RUN_TEST(test_si0_platform_mod_start_pd_trans_fail_notification);
    RUN_TEST(test_update_sds_reset_syndrome_success);
    RUN_TEST(test_update_sds_reset_syndrome_fail_null_sds_desc);
    RUN_TEST(test_update_sds_reset_syndrome_fail_struct_write);

    return UNITY_END();
}

int pd_transition_ap_platform_hook(unsigned int pd_state)
{
    return FWK_SUCCESS;
}

int main(void)
{
    return si0_platform_test_main();
}
