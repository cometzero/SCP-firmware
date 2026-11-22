/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "unity.h"
#include <string.h>

#include <Mockfwk_id.h>
#include <Mockfwk_module.h>
#include <Mockfwk_notification.h>

#include <mod_pfdi_monitor.h>
#include <mod_timer.h>

#include <fwk_module_idx.h>

#include UNIT_TEST_SRC
#include "config_pfdi_monitor.h"

#define PFDI_SUCCESS 0
#define PFDI_ERROR   1

enum alarm_state {
    ALARM_STOPPED,
    ALARM_STARTED,
};

enum alarm_state alarm_state[SI0_MOD_PFDI_MONITOR_EIDX_COUNT] = {
    ALARM_STOPPED,
    ALARM_STOPPED,
};

int alarm_start(
    fwk_id_t alarm_id,
    uint32_t microseconds,
    enum mod_timer_alarm_type type,
    void (*callback)(uintptr_t param),
    uintptr_t param)
{
    unsigned int element_idx = fwk_id_get_element_idx(alarm_id);

    switch (alarm_state[element_idx]) {
    case ALARM_STARTED:
    case ALARM_STOPPED:
        alarm_state[element_idx] = ALARM_STARTED;
        break;
    }
    return FWK_SUCCESS;
}

int alarm_stop(fwk_id_t alarm_id)
{
    int ret = FWK_SUCCESS;
    unsigned int element_idx = fwk_id_get_element_idx(alarm_id);

    switch (alarm_state[element_idx]) {
    case ALARM_STOPPED:
        ret = FWK_E_STATE;
        break;
    case ALARM_STARTED:
        alarm_state[element_idx] = ALARM_STOPPED;
        break;
    }
    return ret;
}

static struct mod_timer_alarm_api alarm_api = {
    .start = alarm_start,
    .stop = alarm_stop,
};

void setUp(void)
{
    /* Do Nothing */
}

void tearDown(void)
{
    /* Do Nothing */
}

void pfdi_monitor_state_machine(void)
{
    int status;

    /* Initialize module */
    status = pfdi_monitor_init(
        fwk_module_id_pfdi_monitor, SI0_MOD_PFDI_MONITOR_EIDX_COUNT, NULL);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    for (uint32_t idx = 0; idx < SI0_MOD_PFDI_MONITOR_EIDX_COUNT; idx++) {
        const struct mod_pfdi_monitor_core_config *core_cfg =
            (const struct mod_pfdi_monitor_core_config *)element_table[idx]
                .data;
        fwk_id_t element_id = FWK_ID_ELEMENT(FWK_MODULE_IDX_PFDI_MONITOR, idx);
        fwk_id_t pd_transition_source_id = core_cfg->pd_source_id;

        fwk_id_get_element_idx_ExpectAndReturn(element_id, idx);

        /* Initialize elements */
        status = pfdi_monitor_element_init(
            element_id, 1, (const void *)element_table[idx].data);
        TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

        fwk_id_is_type_ExpectAndReturn(element_id, FWK_ID_TYPE_MODULE, false);
        fwk_id_get_element_idx_ExpectAndReturn(element_id, idx);
        fwk_module_bind_IgnoreAndReturn(FWK_SUCCESS);

        /* Bind elements */
        status = pfdi_monitor_bind(element_id, 0U);
        TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

        fwk_id_t api_id = FWK_ID_API(
            FWK_MODULE_IDX_PFDI_MONITOR, MOD_PFDI_MONITOR_API_IDX_PFDI_MONITOR);
        const struct mod_pfdi_monitor_api *api = NULL;
        fwk_id_get_api_idx_ExpectAndReturn(
            api_id, MOD_PFDI_MONITOR_API_IDX_PFDI_MONITOR);

        /* Bind to PFDI monitor module */
        status = pfdi_monitor_process_bind_request(
            fwk_module_id_test_module, element_id, api_id, (const void **)&api);
        TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
        TEST_ASSERT_NOT_NULL(api);

        fwk_id_is_type_ExpectAndReturn(element_id, FWK_ID_TYPE_MODULE, false);
        fwk_id_get_element_idx_IgnoreAndReturn(idx);
        fwk_module_get_element_name_IgnoreAndReturn("Test");

        fwk_id_t pd_transition_notification_id = FWK_ID_NOTIFICATION_INIT(
            FWK_MODULE_IDX_POWER_DOMAIN,
            MOD_PD_NOTIFICATION_IDX_POWER_STATE_TRANSITION);
        fwk_notification_subscribe_ExpectAndReturn(
            pd_transition_notification_id,
            pd_transition_source_id,
            element_id,
            FWK_SUCCESS);

        ctx.core_ctx_table[idx].alarm_api = &alarm_api;

        /* Start PFDI monitor */
        status = pfdi_monitor_start(element_id);
        TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

        struct fwk_event event = {
            .target_id = element_id,
            .id = FWK_ID_EVENT(
                FWK_MODULE_IDX_PFDI_MONITOR, PFDI_MONITOR_EVENT_IDX_OOR_STATUS),
            .params = { PFDI_SUCCESS },
        };

        fwk_id_get_event_idx_IgnoreAndReturn(PFDI_MONITOR_EVENT_IDX_OOR_STATUS);

        /* Send a successfull PFDI OoR event */
        status = pfdi_monitor_process_event(&event, NULL);
        TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

        event.id = FWK_ID_EVENT(
            FWK_MODULE_IDX_PFDI_MONITOR, PFDI_MONITOR_EVENT_IDX_ONL_STATUS);
        fwk_id_get_event_idx_IgnoreAndReturn(PFDI_MONITOR_EVENT_IDX_ONL_STATUS);

        /* Send a successfull boot completion PFDI Online event */
        status = pfdi_monitor_process_event(&event, NULL);
        TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

        /* Send a successfull PFDI Online event */
        status = pfdi_monitor_process_event(&event, NULL);
        TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

        event.params[0] = PFDI_ERROR;

        /* Send a failed PFDI Online event */
        status = pfdi_monitor_process_event(&event, NULL);
        TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

        TEST_ASSERT_EQUAL(ALARM_STOPPED, alarm_state[idx]);

        event.params[0] = PFDI_SUCCESS;

        /* Send a successfull PFDI Online event */
        status = pfdi_monitor_process_event(&event, NULL);
        TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

        TEST_ASSERT_EQUAL(ALARM_STARTED, alarm_state[idx]);
    }
}

static bool id_equal(fwk_id_t left, fwk_id_t right, int calls)
{
    return memcmp(&left, &right, sizeof(left)) == 0;
}

static void notify_power(struct fwk_event *event, unsigned int state)
{
    struct mod_pd_power_state_transition_notification_params *params =
        (void *)event->params;
    event->id = pd_transition_notification_id;
    params->state = state;
    TEST_ASSERT_EQUAL(FWK_SUCCESS,
        pfdi_monitor_process_notificiation(event, NULL));
}

void pfdi_warm_reset_lifecycle(void)
{
    struct mod_pfdi_monitor_core_config config =
        *(const struct mod_pfdi_monitor_core_config *)element_table[0].data;
    struct pfdi_monitor_core_context core = {
        .alarm_api = &alarm_api, .core_cfg = &config,
        .core_state = PFDI_MONITOR_STATE_WAIT_FOR_ONL,
    };
    struct fwk_event event = {
        .target_id = FWK_ID_ELEMENT(FWK_MODULE_IDX_PFDI_MONITOR, 0),
    };
    ctx.core_ctx_table = &core;
    ctx.core_count = 1;
    config.reset_on_warm_reset = true;
    fwk_id_is_type_IgnoreAndReturn(false);
    fwk_id_get_element_idx_IgnoreAndReturn(0);
    fwk_id_is_equal_Stub(id_equal);
    fwk_module_get_element_name_IgnoreAndReturn("Test");

    /* Normal CPU_OFF/CPU_ON does not rerun the BL31 cold-entry OoR test. */
    notify_power(&event, MOD_PD_STATE_OFF);
    notify_power(&event, MOD_PD_STATE_ON);
    TEST_ASSERT_EQUAL(PFDI_MONITOR_STATE_WAIT_FOR_ONL, core.core_state);

    for (unsigned int cycle = 0; cycle < 2; cycle++) {
        /* An unsolicited OoR remains an error. */
        memset(event.params, 0, sizeof(event.params));
        fwk_id_get_event_idx_IgnoreAndReturn(PFDI_MONITOR_EVENT_IDX_OOR_STATUS);
        TEST_ASSERT_EQUAL(FWK_E_ACCESS, pfdi_monitor_process_event(&event, NULL));
        event.id = pd_pre_warm_reset_notification_id;
        TEST_ASSERT_EQUAL(FWK_SUCCESS,
            pfdi_monitor_process_notificiation(&event, NULL));
        TEST_ASSERT_EQUAL(PFDI_MONITOR_STATE_WAIT_FOR_ONL, core.core_state);
        TEST_ASSERT_TRUE(core.reset_pending);
        /* Heartbeats remain valid until the actual power transition. */
        fwk_id_get_event_idx_IgnoreAndReturn(PFDI_MONITOR_EVENT_IDX_ONL_STATUS);
        TEST_ASSERT_EQUAL(FWK_SUCCESS, pfdi_monitor_process_event(&event, NULL));
        notify_power(&event, MOD_PD_STATE_OFF);
        TEST_ASSERT_EQUAL(ALARM_STOPPED, alarm_state[0]);
        notify_power(&event, MOD_PD_STATE_ON);
        TEST_ASSERT_FALSE(core.reset_pending);
        TEST_ASSERT_EQUAL(PFDI_MONITOR_STATE_WAIT_FOR_OOR, core.core_state);
        memset(event.params, 0, sizeof(event.params));
        /* The new epoch still rejects online status before OoR. */
        TEST_ASSERT_EQUAL(FWK_E_ACCESS, pfdi_monitor_process_event(&event, NULL));
        fwk_id_get_event_idx_IgnoreAndReturn(PFDI_MONITOR_EVENT_IDX_OOR_STATUS);
        TEST_ASSERT_EQUAL(FWK_SUCCESS, pfdi_monitor_process_event(&event, NULL));
        fwk_id_get_event_idx_IgnoreAndReturn(PFDI_MONITOR_EVENT_IDX_ONL_STATUS);
        TEST_ASSERT_EQUAL(FWK_SUCCESS, pfdi_monitor_process_event(&event, NULL));
        TEST_ASSERT_EQUAL(PFDI_MONITOR_STATE_WAIT_FOR_ONL, core.core_state);
    }
    /* SI cores are not reset by an AP-only warm reset. */
    config.reset_on_warm_reset = false;
    event.id = pd_pre_warm_reset_notification_id;
    TEST_ASSERT_EQUAL(FWK_E_ACCESS,
        pfdi_monitor_process_notificiation(&event, NULL));
    TEST_ASSERT_EQUAL(PFDI_MONITOR_STATE_WAIT_FOR_ONL, core.core_state);
}

int pfdi_monitor_test_main(void)
{
    UNITY_BEGIN();

    RUN_TEST(pfdi_monitor_state_machine);
    RUN_TEST(pfdi_warm_reset_lifecycle);

    return UNITY_END();
}

#if !defined(TEST_ON_TARGET)
int main(void)
{
    return pfdi_monitor_test_main();
}
#endif
