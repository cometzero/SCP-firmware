/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025, Arm Limited and Contributors. All rights reserved.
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

#include <fwk_id.h>
#include <fwk_core.h>
#include <string.h>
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

    /* Timer API */
    const struct mod_timer_api *timer_api;
    const struct mod_timer_alarm_api *alarm_api;
    uint32_t reset_generation;

    /* Flag to indicate that the RSE doorbell has been received */
    volatile bool rse_doorbell_received;
    bool waiting;
    uint64_t wait_start;
    uint64_t wait_ticks;
};

static struct platform_rse_ctx ctx;

void prepare_rse_response(void)
{
    /* Cancel an outstanding check and reject any already queued old event. */
    ctx.alarm_api->stop(ctx.config->warm_reset_alarm_id);
    ctx.reset_generation++;
    ctx.rse_doorbell_received = false;
    ctx.waiting = false;
}

static void warm_reset_alarm(uintptr_t generation)
{
    struct fwk_event event = {
        .id = mod_si0_platform_event_check_ppu_off,
        .source_id = FWK_ID_MODULE_INIT(FWK_MODULE_IDX_SI0_PLATFORM),
        .target_id = FWK_ID_MODULE_INIT(FWK_MODULE_IDX_SI0_PLATFORM),
    };
    uint32_t token = (uint32_t)generation;
    int status;

    if (token != ctx.reset_generation)
        return;
    memcpy(event.params, &token, sizeof(token));
    status = fwk_put_event(&event);
    if (status != FWK_SUCCESS)
        FWK_LOG_ERR(MOD_NAME "Failed to queue warm reset check: %d", status);
}

bool warm_reset_check_is_current(const struct fwk_event *event)
{
    uint32_t token;
    memcpy(&token, event->params, sizeof(token));
    return token == ctx.reset_generation;
}

int schedule_warm_reset_check(void)
{
    /*
     * The framework drains normal events before promoting ISR events. An
     * immediate self-requeue starves MHU and timer events indefinitely.
     * A one-shot alarm lets the normal queue empty between progress checks.
     */
    return ctx.alarm_api->start(ctx.config->warm_reset_alarm_id, 1000,
                               MOD_TIMER_ALARM_TYPE_ONCE, warm_reset_alarm,
                               (uintptr_t)ctx.reset_generation);
}

/*
 * Module 'transport' signal interface implementation.
 */
static int signal_error(fwk_id_t unused)
{
    (void)unused;

    FWK_LOG_ERR(MOD_NAME "Error! Invalid response received from RSE");

    ctx.transport_api->release_transport_channel_lock(ctx.config->transport_id);

    return FWK_SUCCESS;
}

static int signal_message(fwk_id_t unused)
{
    (void)unused;

    FWK_LOG_INFO(MOD_NAME "Received doorbell event from RSE");

    ctx.transport_api->release_transport_channel_lock(ctx.config->transport_id);

    /* Set the flag to indicate that the RSE initialization is complete */
    ctx.rse_doorbell_received = true;

    return FWK_SUCCESS;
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

/*
 * RSE has to be notified that SYSTOP is powered up and so it can enable GPC
 * bypass in the system control block.
 */
int notify_rse_and_wait_for_response(void)
{
    uint64_t now;
    int status;

    if (!ctx.waiting) {
        FWK_LOG_INFO("[SI0 PLATFORM] Notifying RSE and waiting for image load...");
        status = ctx.timer_api->get_counter(ctx.config->timer_id, &ctx.wait_start);
        if (status != FWK_SUCCESS)
            return status;
        status = ctx.timer_api->time_to_timestamp(
            ctx.config->timer_id, ctx.config->rse_sync_wait_us, &ctx.wait_ticks);
        if (status != FWK_SUCCESS)
            return status;
        ctx.waiting = true;
    }
    if (ctx.rse_doorbell_received) {
        FWK_LOG_INFO(
            "[SI0 PLATFORM] RSE doorbell received, proceeding with warm reset");
        ctx.waiting = false;
        return FWK_SUCCESS;
    }
    status = ctx.timer_api->get_counter(ctx.config->timer_id, &now);
    if (status != FWK_SUCCESS)
        return status;
    if (now - ctx.wait_start >= ctx.wait_ticks) {
        FWK_LOG_ERR(
            "[SI0 PLATFORM] Error! No response from RSE within %u us",
            ctx.config->rse_sync_wait_us);
        return FWK_E_TIMEOUT;
    }
    /* Yield to the framework so SI heartbeats and power notifications run. */
    return FWK_PENDING;
}

/*
 * Bind to timer and transport module to communicate with RSE.
 */
int platform_rse_bind(const struct mod_si0_platform_config *config)
{
    int status;
    fwk_id_t timer_api_id;
    fwk_id_t transport_api_id;

    ctx.config = config;

    timer_api_id = FWK_ID_API(FWK_MODULE_IDX_TIMER, MOD_TIMER_API_IDX_TIMER);
    status = fwk_module_bind(config->timer_id, timer_api_id, &ctx.timer_api);
    if (status != FWK_SUCCESS) {
        return status;
    }

    status = fwk_module_bind(
        config->warm_reset_alarm_id,
        FWK_ID_API(FWK_MODULE_IDX_TIMER, MOD_TIMER_API_IDX_ALARM), &ctx.alarm_api);
    if (status != FWK_SUCCESS)
        return status;

    transport_api_id =
        FWK_ID_API(FWK_MODULE_IDX_TRANSPORT, MOD_TRANSPORT_API_IDX_FIRMWARE);
    return fwk_module_bind(
        config->transport_id, transport_api_id, &ctx.transport_api);
}
