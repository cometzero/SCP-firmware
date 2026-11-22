/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <mod_pfdi_monitor.h>
#include <mod_power_domain.h>
#include <mod_timer.h>

#include <fwk_assert.h>
#include <fwk_core.h>
#include <fwk_id.h>
#include <fwk_interrupt.h>
#include <fwk_log.h>
#include <fwk_mm.h>
#include <fwk_module.h>
#include <fwk_notification.h>
#include <fwk_time.h>

#include <string.h>

#define MOD_NAME "[PFDI_MONITOR] "

enum pfdi_monitor_event_idx {
    PFDI_MONITOR_EVENT_IDX_OOR_STATUS,
    PFDI_MONITOR_EVENT_IDX_ONL_STATUS,
    PFDI_MONITOR_EVENT_IDX_TIMEOUT,
    PFDI_MONITOR_EVENT_IDX_COUNT
};

enum pfdi_monitor_core_state {
    PFDI_MONITOR_STATE_WAIT_FOR_OOR,
    PFDI_MONITOR_STATE_WAIT_FOR_BOOT,
    PFDI_MONITOR_STATE_WAIT_FOR_ONL,
};

struct pfdi_timeout_diag {
    uint32_t age_us;
    uint32_t period_us;
    uint32_t receipt_us;
    uint32_t flags;
};

static_assert(sizeof(struct pfdi_timeout_diag) <= FWK_EVENT_PARAMETERS_SIZE,
              "PFDI diagnostics must fit in one timeout event");

/*!
 * \brief Core context.
 */
struct pfdi_monitor_core_context {
    /*! Timer alarm API */
    const struct mod_timer_alarm_api *alarm_api;
    /*! Wait for boot flag */
    enum pfdi_monitor_core_state core_state;
    bool reset_pending;
    /* Timestamp and first valid queued status for the current one-shot. */
    fwk_timestamp_t alarm_started;
    fwk_duration_ns_t alarm_period;
    bool alarm_armed;
    bool receipt_valid;
    fwk_timestamp_t receipt_at;
    /*! PFDI core configuration data */
    const struct mod_pfdi_monitor_core_config *core_cfg;
};

/*!
 * \brief Module context.
 */
struct pfdi_monitor_ctx {
    /*! PFDI core context data */
    struct pfdi_monitor_core_context *core_ctx_table;
    /*! Number of cores running the PFDI */
    uint32_t core_count;
};

static struct pfdi_monitor_ctx ctx;

static const fwk_id_t pd_pre_warm_reset_notification_id =
    FWK_ID_NOTIFICATION_INIT(FWK_MODULE_IDX_POWER_DOMAIN,
                             MOD_PD_NOTIFICATION_IDX_PRE_WARM_RESET);

static fwk_id_t pd_transition_notification_id = FWK_ID_NOTIFICATION_INIT(
    FWK_MODULE_IDX_POWER_DOMAIN,
    MOD_PD_NOTIFICATION_IDX_POWER_STATE_TRANSITION);

static int pfdi_queue_status(
    struct pfdi_monitor_core_context *core, struct fwk_event *event, bool oor)
{
    unsigned int flags = fwk_interrupt_global_disable();
    fwk_timestamp_t received = fwk_time_current();
    int status = fwk_put_event(event);

    if (status == FWK_SUCCESS && core->alarm_armed && !core->receipt_valid &&
        event->params[0] == 0 &&
        oor == (core->core_state == PFDI_MONITOR_STATE_WAIT_FOR_OOR)) {
        core->receipt_at = received;
        core->receipt_valid = true;
    }
    fwk_interrupt_global_enable(flags);
    return status;
}

static int pfdi_monitor_oor_status(fwk_id_t id, uint32_t status)
{
    int ret;
    unsigned int element_idx = fwk_id_get_element_idx(id);
    struct fwk_event event = {
        .source_id = FWK_ID_MODULE(FWK_MODULE_IDX_PFDI_MONITOR),
        .target_id = FWK_ID_ELEMENT(FWK_MODULE_IDX_PFDI_MONITOR, element_idx),
        .id = FWK_ID_EVENT_INIT(
            FWK_MODULE_IDX_PFDI_MONITOR, PFDI_MONITOR_EVENT_IDX_OOR_STATUS),
        .params = { status != 0 },
    };

    if (element_idx >= ctx.core_count) {
        return FWK_E_PARAM;
    }

    ret = pfdi_queue_status(&ctx.core_ctx_table[element_idx], &event, true);
    if (ret != FWK_SUCCESS) {
        /**
         * @brief Discards invalid PFDI events instead of returning an error.
         *
         * This prevents a malicious PFDI caller from overwhelming the
         * PFDI monitor and causing a Denial of Service (DoS) attack.
         * The event is discarded with an error message rather than
         * returning an error code.
         */
        FWK_LOG_ERR(
            MOD_NAME "Error! Failed to add OoR event for %s",
            fwk_module_get_element_name(id));
    }

    return FWK_SUCCESS;
}

static int pfdi_monitor_onl_status(fwk_id_t id, uint32_t status)
{
    int ret;
    unsigned int element_idx = fwk_id_get_element_idx(id);
    struct fwk_event event = {
        .source_id = FWK_ID_MODULE(FWK_MODULE_IDX_PFDI_MONITOR),
        .target_id = FWK_ID_ELEMENT(FWK_MODULE_IDX_PFDI_MONITOR, element_idx),
        .id = FWK_ID_EVENT_INIT(
            FWK_MODULE_IDX_PFDI_MONITOR, PFDI_MONITOR_EVENT_IDX_ONL_STATUS),
        .params = { status != 0 },
    };

    if (element_idx >= ctx.core_count) {
        return FWK_E_PARAM;
    }

    ret = pfdi_queue_status(&ctx.core_ctx_table[element_idx], &event, false);
    if (ret != FWK_SUCCESS) {
        /**
         * @note Do not return an error.
         *
         * Simply discard the event with an error message to prevent a
         * malicious PFDI caller from overwhelming the PFDI monitor and
         * causing a Denial of Service (DoS) attack.
         */
        FWK_LOG_ERR(
            MOD_NAME "Error! Failed to add Onl event for %s",
            fwk_module_get_element_name(id));
    }

    return FWK_SUCCESS;
}

static struct mod_pfdi_monitor_api pfdi_monitor_api = {
    .oor_status = pfdi_monitor_oor_status,
    .onl_status = pfdi_monitor_onl_status,
};

static bool pfdi_has_timely_receipt(const struct pfdi_monitor_core_context *core)
{
    return core->receipt_valid &&
        core->receipt_at - core->alarm_started < core->alarm_period;
}

static void pfdi_monitor_timeout(uintptr_t id)
{
    int status;
    uint32_t element_idx = (uint32_t)id;
    struct fwk_event event = {
        .source_id = FWK_ID_MODULE(FWK_MODULE_IDX_PFDI_MONITOR),
        .target_id = FWK_ID_ELEMENT(FWK_MODULE_IDX_PFDI_MONITOR, element_idx),
        .id = FWK_ID_EVENT_INIT(
            FWK_MODULE_IDX_PFDI_MONITOR, PFDI_MONITOR_EVENT_IDX_TIMEOUT),
    };

    if (element_idx >= ctx.core_count) {
        fwk_trap();
    }

    struct pfdi_monitor_core_context *core = &ctx.core_ctx_table[element_idx];

    if (!core->alarm_armed) {
        return;
    }
    core->alarm_armed = false;
    if (pfdi_has_timely_receipt(core)) {
        FWK_LOG_INFO(
            MOD_NAME "Timely status queued at timeout for %s",
            fwk_module_get_element_name(event.target_id));
        return;
    }

    /* The next alarm may start before the framework dispatches this event. */
    struct pfdi_timeout_diag diag = {
        .age_us = (fwk_time_current() - core->alarm_started) / FWK_US(1),
        .period_us = core->alarm_period / FWK_US(1),
        .receipt_us = core->receipt_valid ?
            (core->receipt_at - core->alarm_started) / FWK_US(1) : 0,
        /* Bits 0 and 1 indicate a valid receipt from this alarm window. */
        .flags = core->receipt_valid ? 3U : 0U,
    };
    memcpy(event.params, &diag, sizeof(diag));
    status = fwk_put_event(&event);

    if (status != FWK_SUCCESS) {
        /**
         * @note Do not return an error.
         *
         * Simply discard the event with an error message to prevent a
         * malicious PFDI caller from overwhelming the PFDI monitor and
         * causing a Denial of Service (DoS) attack.
         */
        FWK_LOG_ERR(
            MOD_NAME "Error! Failed to add timeout event for %s",
            fwk_module_get_element_name(fwk_id_build_element_id(
                fwk_module_id_pfdi_monitor, element_idx)));
    }
}

static int pfdi_arm(
    struct pfdi_monitor_core_context *core, uint32_t period_us, unsigned int idx)
{
    unsigned int flags = fwk_interrupt_global_disable();
    fwk_timestamp_t started = fwk_time_current();
    int status = core->alarm_api->start(
        core->core_cfg->alarm_id, period_us, MOD_TIMER_ALARM_TYPE_ONCE,
        pfdi_monitor_timeout, idx);

    if (status == FWK_SUCCESS) {
        core->alarm_started = started;
        core->alarm_period = FWK_US(period_us);
        core->receipt_valid = false;
        core->alarm_armed = true;
    }
    fwk_interrupt_global_enable(flags);
    return status;
}

static int pfdi_stop(
    struct pfdi_monitor_core_context *core, unsigned int idx, bool got_status)
{
    int status;
    unsigned int flags = fwk_interrupt_global_disable();

    /*
     * A late normal event can run before the timer ISR. Preserve the expired
     * window before cancelling its alarm. An already queued fault stays queued.
     */
    if (got_status && core->alarm_armed && !pfdi_has_timely_receipt(core) &&
        fwk_time_current() - core->alarm_started >= core->alarm_period) {
        pfdi_monitor_timeout(idx);
    }
    status = core->alarm_api->stop(core->core_cfg->alarm_id);
    if (status == FWK_SUCCESS || status == FWK_E_STATE) {
        core->alarm_armed = false;
    }
    fwk_interrupt_global_enable(flags);
    return status;
}

static int pfdi_monitor_init(
    fwk_id_t module_id,
    unsigned int element_count,
    const void *data)
{
    if (element_count == 0) {
        return FWK_E_PARAM;
    }

    ctx.core_ctx_table =
        fwk_mm_calloc(element_count, sizeof(struct pfdi_monitor_core_context));

    ctx.core_count = element_count;

    return FWK_SUCCESS;
}

static int pfdi_monitor_element_init(
    fwk_id_t id,
    unsigned int sub_element_count,
    const void *data)
{
    struct pfdi_monitor_core_context *core_ctx;
    const struct mod_pfdi_monitor_core_config *core_cfg;
    unsigned int element_idx = fwk_id_get_element_idx(id);

    if (element_idx >= ctx.core_count) {
        return FWK_E_PARAM;
    }

    core_cfg = (struct mod_pfdi_monitor_core_config *)data;

    if (core_cfg == NULL) {
        return FWK_E_DATA;
    }

    core_ctx = &ctx.core_ctx_table[element_idx];
    core_ctx->core_cfg = core_cfg;
    core_ctx->core_state = PFDI_MONITOR_STATE_WAIT_FOR_OOR;

    return FWK_SUCCESS;
}

static int pfdi_monitor_start(fwk_id_t id)
{
    int status;
    struct pfdi_monitor_core_context *core_ctx;
    const struct mod_pfdi_monitor_core_config *core_cfg;
    unsigned int element_idx;

    if (fwk_id_is_type(id, FWK_ID_TYPE_MODULE)) {
        return FWK_SUCCESS;
    }

    element_idx = fwk_id_get_element_idx(id);

    if (element_idx >= ctx.core_count) {
        return FWK_E_PARAM;
    }

    core_ctx = &ctx.core_ctx_table[element_idx];
    core_cfg = core_ctx->core_cfg;

    status = fwk_notification_subscribe(
        pd_transition_notification_id, core_cfg->pd_source_id, id);
    if (status != FWK_SUCCESS) {
        FWK_LOG_ERR(
            MOD_NAME "Failed to subscribe to Power Domain notification for %s",
            fwk_module_get_element_name(id));
    } else {
        FWK_LOG_DEBUG(
            MOD_NAME "Subscribed to Power Domain notifications for %s",
            fwk_module_get_element_name(id));
    }

    if (core_cfg->reset_on_warm_reset) {
        status = fwk_notification_subscribe(
            pd_pre_warm_reset_notification_id,
            FWK_ID_MODULE(FWK_MODULE_IDX_POWER_DOMAIN), id);
        if (status != FWK_SUCCESS)
            return status;
    }

    status = pfdi_arm(core_ctx, core_cfg->oor_pfdi_period_us, element_idx);

    if (status != FWK_SUCCESS) {
        FWK_LOG_ERR(
            MOD_NAME "Error! Failed to start PFDI monitoring for %s",
            fwk_module_get_element_name(id));
    } else {
        FWK_LOG_INFO(
            MOD_NAME "Started PFDI monitoring for %s",
            fwk_module_get_element_name(id));
        FWK_LOG_DEBUG(
            MOD_NAME "%s waiting for OoR PFDI status ...",
            fwk_module_get_element_name(id));
    }

    return status;
}

static int pfdi_monitor_bind(fwk_id_t id, unsigned int round)
{
    unsigned int element_idx;
    struct pfdi_monitor_core_context *core_ctx;
    const struct mod_pfdi_monitor_core_config *core_cfg;

    if (round != 0) {
        return FWK_SUCCESS;
    }

    if (fwk_id_is_type(id, FWK_ID_TYPE_MODULE)) {
        return FWK_SUCCESS;
    }

    element_idx = fwk_id_get_element_idx(id);

    if (element_idx >= ctx.core_count) {
        return FWK_E_PARAM;
    }

    core_ctx = &ctx.core_ctx_table[element_idx];
    core_cfg = core_ctx->core_cfg;

    return fwk_module_bind(
        core_cfg->alarm_id, MOD_TIMER_API_ID_ALARM, &core_ctx->alarm_api);
}

static int pfdi_monitor_process_bind_request(
    fwk_id_t source_id,
    fwk_id_t target_id,
    fwk_id_t api_id,
    const void **api)
{
    int status;
    enum mod_pfdi_monitor_api_idx api_idx;

    if (!api) {
        return FWK_E_PARAM;
    }

    api_idx = (enum mod_pfdi_monitor_api_idx)fwk_id_get_api_idx(api_id);

    switch (api_idx) {
    case MOD_PFDI_MONITOR_API_IDX_PFDI_MONITOR:
        *api = &pfdi_monitor_api;
        status = FWK_SUCCESS;
        break;

    default:
        status = FWK_E_PARAM;
        break;
    }

    return status;
}

static int pfdi_monitor_process_event(
    const struct fwk_event *event,
    struct fwk_event *resp_event)
{
    struct pfdi_monitor_core_context *core_ctx;
    const struct mod_pfdi_monitor_core_config *core_cfg;
    unsigned int element_idx;
    int status;

    if (!event) {
        return FWK_E_PARAM;
    }

    element_idx = fwk_id_get_element_idx(event->target_id);
    if (element_idx >= ctx.core_count) {
        return FWK_E_PARAM;
    }

    core_ctx = &ctx.core_ctx_table[element_idx];
    core_cfg = core_ctx->core_cfg;

    switch (fwk_id_get_event_idx(event->id)) {
    case (unsigned int)PFDI_MONITOR_EVENT_IDX_OOR_STATUS:

        /*! Check if the core is in a wrong state */
        if (core_ctx->core_state != PFDI_MONITOR_STATE_WAIT_FOR_OOR) {
            FWK_LOG_ERR(
                MOD_NAME
                "Received OoR PFDI status for %s after Onl PFDI status",
                fwk_module_get_element_name(event->target_id));

            return FWK_E_ACCESS;
        }

        /*! Stop the alarm */
        status = pfdi_stop(core_ctx, element_idx, true);
        if ((status != FWK_SUCCESS) && (status != FWK_E_STATE)) {
            FWK_LOG_ERR(
                MOD_NAME "Error! Failed to stop PFDI monitoring alarm for %s",
                fwk_module_get_element_name(event->target_id));

            return status;
        }

        /*! Check if the OoR PFDI succeeded */
        if (event->params[0] != 0) {
            FWK_LOG_ERR(
                MOD_NAME "OoR PFDI for %s failed, stopping PFDI monitoring",
                fwk_module_get_element_name(event->target_id));

            return FWK_SUCCESS;
        }

        /*! Restart the alarm to wait for boot */
        status = pfdi_arm(core_ctx, core_cfg->boot_timeout_us, element_idx);

        if (status != FWK_SUCCESS) {
            FWK_LOG_ERR(
                MOD_NAME "Error! Failed to start PFDI monitoring alarm for %s",
                fwk_module_get_element_name(event->target_id));

            return status;
        }

        /*! Change the state to wait for boot */
        core_ctx->core_state = PFDI_MONITOR_STATE_WAIT_FOR_BOOT;

        FWK_LOG_DEBUG(
            MOD_NAME "OoR PFDI for %s succeeded, waiting for boot ...",
            fwk_module_get_element_name(event->target_id));

        return FWK_SUCCESS;

    case (unsigned int)PFDI_MONITOR_EVENT_IDX_ONL_STATUS:

        /*! Check if the core is in a wrong state */
        if (core_ctx->core_state == PFDI_MONITOR_STATE_WAIT_FOR_OOR) {
            FWK_LOG_ERR(
                MOD_NAME
                "Received Onl PFDI status for %s before OoR PFDI status",
                fwk_module_get_element_name(event->target_id));

            return FWK_E_ACCESS;
        }

        /*! Stop the alarm */
        status = pfdi_stop(core_ctx, element_idx, true);
        if ((status != FWK_SUCCESS) && (status != FWK_E_STATE)) {
            FWK_LOG_ERR(
                MOD_NAME "Error! Failed to stop PFDI monitoring alarm for %s",
                fwk_module_get_element_name(event->target_id));

            return status;
        }

        /*! Check if the Onl PFDI succeeded */
        if (event->params[0] != 0) {
            FWK_LOG_ERR(
                MOD_NAME "Onl PFDI for %s failed, stopping PFDI monitoring",
                fwk_module_get_element_name(event->target_id));

            return FWK_SUCCESS;
        }

        /*! Restart the alarm to wait for Onl PFDI again */
        status = pfdi_arm(core_ctx, core_cfg->onl_pfdi_period_us, element_idx);
        if (status != FWK_SUCCESS) {
            FWK_LOG_ERR(
                MOD_NAME "Error! Failed to start PFDI monitoring alarm for %s",
                fwk_module_get_element_name(event->target_id));

            return status;
        }

        /*! Change the state to wait for Onl PFDI */
        core_ctx->core_state = PFDI_MONITOR_STATE_WAIT_FOR_ONL;

        FWK_LOG_DEBUG(
            MOD_NAME "Onl PFDI for %s succeeded",
            fwk_module_get_element_name(event->target_id));

        return FWK_SUCCESS;

    case (unsigned int)PFDI_MONITOR_EVENT_IDX_TIMEOUT: {
        struct pfdi_timeout_diag diag;
        memcpy(&diag, event->params, sizeof(diag));
        FWK_LOG_ERR(
            MOD_NAME "Error! PFDI monitor timeout for %s "
            "(age_us=%u period_us=%u receipt_us=%u flags=%u)",
            fwk_module_get_element_name(event->target_id), diag.age_us,
            diag.period_us, diag.receipt_us, diag.flags);
        return FWK_SUCCESS;
    }

    default:
        FWK_LOG_ERR(
            MOD_NAME "Invalid PFDI monitor event: %s", FWK_ID_STR(event->id));

        return FWK_E_PARAM;
    }
}

static int pfdi_monitor_process_notificiation(
    const struct fwk_event *event,
    struct fwk_event *resp_event)
{
    struct mod_pd_power_state_transition_notification_params *params;
    struct pfdi_monitor_core_context *core_ctx;
    const struct mod_pfdi_monitor_core_config *core_cfg;
    unsigned int element_idx;
    int status;

    if (fwk_id_is_type(event->target_id, FWK_ID_TYPE_MODULE)) {
        return FWK_E_PARAM;
    }

    if (fwk_id_is_equal(event->id, pd_pre_warm_reset_notification_id)) {
        element_idx = fwk_id_get_element_idx(event->target_id);
        if (element_idx >= ctx.core_count)
            return FWK_E_PARAM;
        core_ctx = &ctx.core_ctx_table[element_idx];
        if (!core_ctx->core_cfg->reset_on_warm_reset)
            return FWK_E_ACCESS;
        core_ctx->reset_pending = true;
        return FWK_SUCCESS;
    }

    if (fwk_id_is_equal(event->id, pd_transition_notification_id)) {
        element_idx = fwk_id_get_element_idx(event->target_id);

        if (element_idx >= ctx.core_count) {
            return FWK_E_PARAM;
        }

        core_ctx = &ctx.core_ctx_table[element_idx];
        core_cfg = core_ctx->core_cfg;

        params = (struct mod_pd_power_state_transition_notification_params *)
                     event->params;

        switch (params->state) {
        case (unsigned int)MOD_PD_STATE_OFF:
        case (unsigned int)MOD_PD_STATE_OFF_0:
        case (unsigned int)MOD_PD_STATE_OFF_1:
        case (unsigned int)MOD_PD_STATE_OFF_2:
        case (unsigned int)MOD_PD_STATE_SLEEP:
            FWK_LOG_INFO(
                MOD_NAME
                "%s has been turned off, switching off PFDI monitoring",
                fwk_module_get_element_name(event->target_id));
            /* Stop the alarm */
            status = pfdi_stop(core_ctx, element_idx, false);
            if ((status != FWK_SUCCESS) && (status != FWK_E_STATE)) {
                FWK_LOG_ERR(
                    MOD_NAME
                    "Error! Failed to stop PFDI monitoring alarm for %s",
                    fwk_module_get_element_name(event->target_id));

                return status;
            }
            break;
        case (unsigned int)MOD_PD_STATE_ON:
            if (core_ctx->reset_pending) {
                core_ctx->core_state = PFDI_MONITOR_STATE_WAIT_FOR_OOR;
                core_ctx->reset_pending = false;
            }
            FWK_LOG_INFO(
                MOD_NAME "%s has been turned on, switching on PFDI monitoring",
                fwk_module_get_element_name(event->target_id));
            status = pfdi_arm(core_ctx, core_cfg->boot_timeout_us, element_idx);
            if (status != FWK_SUCCESS) {
                FWK_LOG_ERR(
                    MOD_NAME
                    "Error! Failed to start PFDI monitoring alarm for %s",
                    fwk_module_get_element_name(event->target_id));

                return status;
            }
            break;
        default:
            /*! Unsupported Power Domain notification, do nothing */
            break;
        }
    } else {
        return FWK_E_PARAM;
    }

    return FWK_SUCCESS;
}

const struct fwk_module module_pfdi_monitor = {
    .type = FWK_MODULE_TYPE_SERVICE,
    .api_count = MOD_PFDI_MONITOR_API_IDX_COUNT,
    .init = pfdi_monitor_init,
    .element_init = pfdi_monitor_element_init,
    .start = pfdi_monitor_start,
    .bind = pfdi_monitor_bind,
    .process_bind_request = pfdi_monitor_process_bind_request,
    .process_event = pfdi_monitor_process_event,
    .process_notification = pfdi_monitor_process_notificiation,
    .event_count = PFDI_MONITOR_EVENT_IDX_COUNT,
};
