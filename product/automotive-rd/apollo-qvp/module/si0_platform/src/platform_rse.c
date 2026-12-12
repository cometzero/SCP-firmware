/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Description:
 *     SCP Platform Support - implements support for communication with RSE.
 */

#include <internal/si0_platform.h>

#include <mod_si0_platform.h>
#include <mod_timer.h>
#include <mod_transport.h>

#include <fwk_core.h>
#include <fwk_event.h>
#include <fwk_id.h>
#include <fwk_log.h>
#include <fwk_module.h>
#include <fwk_status.h>

#include <stdbool.h>

/* Platform RSE context */
struct platform_rse_ctx {
    /* Pointer to the module config data */
    const struct mod_si0_platform_config *config;

    /* Transport API to send/respond to a message */
    const struct mod_transport_firmware_api *transport_api;

    /* Timer alarm API */
    const struct mod_timer_alarm_api *timer_alarm_api;

    /* True while a warm-reset response is pending */
    volatile bool rse_response_pending;

    /* True after the RSE warm-reset timeout callback has executed */
    volatile bool rse_response_timeout_expired;
};

static struct platform_rse_ctx ctx;

static int queue_rse_warm_reset_event(fwk_id_t event_id)
{
    struct fwk_event_light event = {
        .id = event_id,
        .source_id = ctx.config->transport_id,
        .target_id = FWK_ID_MODULE_INIT(FWK_MODULE_IDX_SI0_PLATFORM),
    };

    return fwk_put_event(&event);
}

static void rse_warm_reset_timeout_callback(uintptr_t unused)
{
    int status;

    (void)unused;

    ctx.rse_response_timeout_expired = true;

    if (!ctx.rse_response_pending) {
        return;
    }

    status =
        queue_rse_warm_reset_event(mod_si0_platform_event_rse_response_failed);
    if (status != FWK_SUCCESS) {
        FWK_LOG_CRIT(
            MOD_NAME "Failed to queue RSE warm-reset timeout event: %d",
            status);
        return;
    }

    ctx.rse_response_pending = false;
}

/*
 * Module 'transport' signal interface implementation.
 */
static int signal_error(fwk_id_t unused)
{
    int status;

    (void)unused;

    FWK_LOG_ERR(MOD_NAME "Error! Invalid response received from RSE");

    ctx.transport_api->release_transport_channel_lock(ctx.config->transport_id);

    if (!ctx.rse_response_pending) {
        return FWK_SUCCESS;
    }

    status =
        queue_rse_warm_reset_event(mod_si0_platform_event_rse_response_failed);
    if (status != FWK_SUCCESS) {
        FWK_LOG_ERR(
            MOD_NAME "Failed to queue RSE warm-reset failure event: %d",
            status);
        return status;
    }

    ctx.rse_response_pending = false;

    return FWK_SUCCESS;
}

static int signal_message(fwk_id_t unused)
{
    int status;
    fwk_id_t event_id;

    (void)unused;

    FWK_LOG_INFO(MOD_NAME "Received doorbell event from RSE");

    ctx.transport_api->release_transport_channel_lock(ctx.config->transport_id);

    if (!ctx.rse_response_pending) {
        return FWK_SUCCESS;
    }

    event_id = ctx.rse_response_timeout_expired ?
        mod_si0_platform_event_rse_response_failed :
        mod_si0_platform_event_rse_response_received;
    status = queue_rse_warm_reset_event(event_id);
    if (status != FWK_SUCCESS) {
        FWK_LOG_ERR(
            MOD_NAME "Failed to queue RSE warm-reset response event: %d",
            status);
        return status;
    }

    ctx.rse_response_pending = false;

    return status;
}

const struct mod_transport_firmware_signal_api
    platform_rse_transport_signal_api = {
        .signal_error = signal_error,
        .signal_message = signal_message,
    };

/*
 * Helper function to retrieve the 'transport' module signal API.
 */
const void *get_rse_platform_transport_signal_api(void)
{
    return &platform_rse_transport_signal_api;
}

/* Start the asynchronous wait for the RSE warm-reset response. */
int start_rse_warm_reset_response_wait(void)
{
    int status;

    if (ctx.rse_response_pending) {
        return FWK_E_STATE;
    }

    ctx.rse_response_timeout_expired = false;
    ctx.rse_response_pending = true;
    status = ctx.timer_alarm_api->start(
        ctx.config->rse_response_timeout_alarm_id,
        ctx.config->rse_response_timeout_us,
        MOD_TIMER_ALARM_TYPE_ONCE,
        rse_warm_reset_timeout_callback,
        0U);
    if (status != FWK_SUCCESS) {
        ctx.rse_response_pending = false;
        return status;
    }

    FWK_LOG_INFO("[SI0 PLATFORM] Notifying RSE and waiting for image load...");

    return FWK_SUCCESS;
}

int cancel_rse_warm_reset_on_response_timeout(void)
{
    int status;

    if (ctx.rse_response_timeout_expired) {
        return FWK_SUCCESS;
    }

    status =
        ctx.timer_alarm_api->stop(ctx.config->rse_response_timeout_alarm_id);
    /* The one-shot alarm may have already expired before cancellation. */
    if (status == FWK_E_STATE) {
        return FWK_SUCCESS;
    }

    return status;
}

/*
 * Bind to timer and transport module to communicate with RSE.
 */
int platform_rse_bind(const struct mod_si0_platform_config *config)
{
    int status;
    fwk_id_t timer_alarm_api_id;
    fwk_id_t transport_api_id;

    ctx.config = config;

    timer_alarm_api_id =
        FWK_ID_API(FWK_MODULE_IDX_TIMER, MOD_TIMER_API_IDX_ALARM);
    status = fwk_module_bind(
        config->rse_response_timeout_alarm_id,
        timer_alarm_api_id,
        &ctx.timer_alarm_api);
    if (status != FWK_SUCCESS) {
        return status;
    }

    transport_api_id =
        FWK_ID_API(FWK_MODULE_IDX_TRANSPORT, MOD_TRANSPORT_API_IDX_FIRMWARE);
    return fwk_module_bind(
        config->transport_id, transport_api_id, &ctx.transport_api);
}
