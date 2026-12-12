/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "unity.h"

#include <internal/Mockfwk_core_internal.h>

#include <mod_si0_platform.h>
#include <mod_timer.h>
#include <mod_transport.h>

#include <fwk_id.h>
#include <fwk_module_idx.h>
#include <fwk_status.h>

#include <string.h>

#include UNIT_TEST_SRC

static const struct mod_si0_platform_config test_config = {
    .rse_response_timeout_alarm_id =
        FWK_ID_SUB_ELEMENT_INIT(FWK_MODULE_IDX_TIMER, 0, 0),
    .rse_response_timeout_us = 800000U,
    .transport_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_TRANSPORT, 0),
};

static unsigned int alarm_start_count;
static unsigned int alarm_stop_count;
static unsigned int transport_release_count;
static unsigned int queued_event_count;
static int alarm_start_status;
static int alarm_stop_status;
static int queued_event_status;
static fwk_id_t started_alarm_id;
static uint32_t started_alarm_timeout_us;
static enum mod_timer_alarm_type started_alarm_type;
static void (*started_alarm_callback)(uintptr_t param);
static uintptr_t started_alarm_param;
static fwk_id_t stopped_alarm_id;
static fwk_id_t released_transport_id;
static struct fwk_event_light queued_event;

static int mock_alarm_start(
    fwk_id_t alarm_id,
    uint32_t microseconds,
    enum mod_timer_alarm_type type,
    void (*callback)(uintptr_t param),
    uintptr_t param)
{
    alarm_start_count++;
    started_alarm_id = alarm_id;
    started_alarm_timeout_us = microseconds;
    started_alarm_type = type;
    started_alarm_callback = callback;
    started_alarm_param = param;

    return alarm_start_status;
}

static int mock_alarm_stop(fwk_id_t alarm_id)
{
    alarm_stop_count++;
    stopped_alarm_id = alarm_id;

    return alarm_stop_status;
}

static int mock_release_transport_channel_lock(fwk_id_t transport_id)
{
    transport_release_count++;
    released_transport_id = transport_id;

    return FWK_SUCCESS;
}

static int mock_put_event_light(struct fwk_event_light *event, int call_count)
{
    (void)call_count;

    queued_event_count++;
    queued_event = *event;

    return queued_event_status;
}

static const struct mod_timer_alarm_api timer_alarm_api = {
    .start = mock_alarm_start,
    .stop = mock_alarm_stop,
};

static const struct mod_transport_firmware_api transport_api = {
    .release_transport_channel_lock = mock_release_transport_channel_lock,
};

void setUp(void)
{
    memset(&ctx, 0, sizeof(ctx));
    memset(&queued_event, 0, sizeof(queued_event));

    ctx.config = &test_config;
    ctx.timer_alarm_api = &timer_alarm_api;
    ctx.transport_api = &transport_api;

    alarm_start_count = 0U;
    alarm_stop_count = 0U;
    transport_release_count = 0U;
    queued_event_count = 0U;
    alarm_start_status = FWK_SUCCESS;
    alarm_stop_status = FWK_SUCCESS;
    queued_event_status = FWK_SUCCESS;
    started_alarm_callback = NULL;

    __fwk_put_event_light_Stub(mock_put_event_light);
}

void tearDown(void)
{
}

void test_start_wait_starts_one_shot_alarm(void)
{
    int status;

    status = start_rse_warm_reset_response_wait();

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_TRUE(ctx.rse_response_pending);
    TEST_ASSERT_FALSE(ctx.rse_response_timeout_expired);
    TEST_ASSERT_EQUAL_UINT(1U, alarm_start_count);
    TEST_ASSERT_TRUE(fwk_id_is_equal(
        test_config.rse_response_timeout_alarm_id, started_alarm_id));
    TEST_ASSERT_EQUAL_UINT32(
        test_config.rse_response_timeout_us, started_alarm_timeout_us);
    TEST_ASSERT_EQUAL(MOD_TIMER_ALARM_TYPE_ONCE, started_alarm_type);
    TEST_ASSERT_NOT_NULL(started_alarm_callback);
    TEST_ASSERT_EQUAL_UINT64(0U, started_alarm_param);
}

void test_start_wait_rejects_second_pending_handshake(void)
{
    int status;

    TEST_ASSERT_EQUAL(FWK_SUCCESS, start_rse_warm_reset_response_wait());

    status = start_rse_warm_reset_response_wait();

    TEST_ASSERT_EQUAL(FWK_E_STATE, status);
    TEST_ASSERT_EQUAL_UINT(1U, alarm_start_count);
}

void test_start_wait_clears_pending_when_alarm_start_fails(void)
{
    int status;

    alarm_start_status = FWK_E_DEVICE;

    status = start_rse_warm_reset_response_wait();

    TEST_ASSERT_EQUAL(FWK_E_DEVICE, status);
    TEST_ASSERT_FALSE(ctx.rse_response_pending);
    TEST_ASSERT_EQUAL_UINT(1U, alarm_start_count);
}

void test_doorbell_queues_received_event_once(void)
{
    int status;

    TEST_ASSERT_EQUAL(FWK_SUCCESS, start_rse_warm_reset_response_wait());

    status = platform_rse_transport_signal_api.signal_message(FWK_ID_NONE);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_FALSE(ctx.rse_response_pending);
    TEST_ASSERT_EQUAL_UINT(1U, transport_release_count);
    TEST_ASSERT_TRUE(
        fwk_id_is_equal(test_config.transport_id, released_transport_id));
    TEST_ASSERT_EQUAL_UINT(1U, queued_event_count);
    TEST_ASSERT_TRUE(fwk_id_is_equal(
        mod_si0_platform_event_rse_response_received, queued_event.id));
    TEST_ASSERT_TRUE(
        fwk_id_is_equal(test_config.transport_id, queued_event.source_id));
    TEST_ASSERT_TRUE(fwk_id_is_equal(
        FWK_ID_MODULE(FWK_MODULE_IDX_SI0_PLATFORM), queued_event.target_id));

    status = platform_rse_transport_signal_api.signal_message(FWK_ID_NONE);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT(2U, transport_release_count);
    TEST_ASSERT_EQUAL_UINT(1U, queued_event_count);
}

void test_doorbell_enqueue_failure_keeps_handshake_pending(void)
{
    int status;

    TEST_ASSERT_EQUAL(FWK_SUCCESS, start_rse_warm_reset_response_wait());
    queued_event_status = FWK_E_NOMEM;

    status = platform_rse_transport_signal_api.signal_message(FWK_ID_NONE);

    TEST_ASSERT_EQUAL(FWK_E_NOMEM, status);
    TEST_ASSERT_TRUE(ctx.rse_response_pending);
    TEST_ASSERT_EQUAL_UINT(1U, queued_event_count);
    TEST_ASSERT_TRUE(fwk_id_is_equal(
        mod_si0_platform_event_rse_response_received, queued_event.id));

    queued_event_status = FWK_SUCCESS;
    started_alarm_callback(started_alarm_param);

    TEST_ASSERT_FALSE(ctx.rse_response_pending);
    TEST_ASSERT_TRUE(ctx.rse_response_timeout_expired);
    TEST_ASSERT_EQUAL_UINT(2U, queued_event_count);
    TEST_ASSERT_TRUE(fwk_id_is_equal(
        mod_si0_platform_event_rse_response_failed, queued_event.id));
}

void test_transport_error_queues_failed_event(void)
{
    int status;

    TEST_ASSERT_EQUAL(FWK_SUCCESS, start_rse_warm_reset_response_wait());

    status = platform_rse_transport_signal_api.signal_error(FWK_ID_NONE);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_FALSE(ctx.rse_response_pending);
    TEST_ASSERT_EQUAL_UINT(1U, transport_release_count);
    TEST_ASSERT_EQUAL_UINT(1U, queued_event_count);
    TEST_ASSERT_TRUE(fwk_id_is_equal(
        mod_si0_platform_event_rse_response_failed, queued_event.id));
}

void test_transport_error_enqueue_failure_keeps_handshake_pending(void)
{
    int status;

    TEST_ASSERT_EQUAL(FWK_SUCCESS, start_rse_warm_reset_response_wait());
    queued_event_status = FWK_E_NOMEM;

    status = platform_rse_transport_signal_api.signal_error(FWK_ID_NONE);

    TEST_ASSERT_EQUAL(FWK_E_NOMEM, status);
    TEST_ASSERT_TRUE(ctx.rse_response_pending);
    TEST_ASSERT_EQUAL_UINT(1U, queued_event_count);
    TEST_ASSERT_TRUE(fwk_id_is_equal(
        mod_si0_platform_event_rse_response_failed, queued_event.id));
}

void test_timeout_queues_failed_event_once(void)
{
    TEST_ASSERT_EQUAL(FWK_SUCCESS, start_rse_warm_reset_response_wait());

    started_alarm_callback(started_alarm_param);

    TEST_ASSERT_FALSE(ctx.rse_response_pending);
    TEST_ASSERT_TRUE(ctx.rse_response_timeout_expired);
    TEST_ASSERT_EQUAL_UINT(1U, queued_event_count);
    TEST_ASSERT_TRUE(fwk_id_is_equal(
        mod_si0_platform_event_rse_response_failed, queued_event.id));

    started_alarm_callback(started_alarm_param);

    TEST_ASSERT_EQUAL_UINT(1U, queued_event_count);
}

void test_timeout_enqueue_failure_remains_fail_closed(void)
{
    int status;

    TEST_ASSERT_EQUAL(FWK_SUCCESS, start_rse_warm_reset_response_wait());
    queued_event_status = FWK_E_NOMEM;

    started_alarm_callback(started_alarm_param);

    TEST_ASSERT_TRUE(ctx.rse_response_pending);
    TEST_ASSERT_TRUE(ctx.rse_response_timeout_expired);
    TEST_ASSERT_EQUAL_UINT(1U, queued_event_count);

    queued_event_status = FWK_SUCCESS;
    status = platform_rse_transport_signal_api.signal_message(FWK_ID_NONE);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_FALSE(ctx.rse_response_pending);
    TEST_ASSERT_EQUAL_UINT(2U, queued_event_count);
    TEST_ASSERT_TRUE(fwk_id_is_equal(
        mod_si0_platform_event_rse_response_failed, queued_event.id));
}

void test_cancel_stops_alarm_before_it_expires(void)
{
    int status;

    TEST_ASSERT_EQUAL(FWK_SUCCESS, start_rse_warm_reset_response_wait());
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        platform_rse_transport_signal_api.signal_message(FWK_ID_NONE));

    status = cancel_rse_warm_reset_on_response_timeout();

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT(1U, alarm_stop_count);
    TEST_ASSERT_TRUE(fwk_id_is_equal(
        test_config.rse_response_timeout_alarm_id, stopped_alarm_id));
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_start_wait_starts_one_shot_alarm);
    RUN_TEST(test_start_wait_rejects_second_pending_handshake);
    RUN_TEST(test_start_wait_clears_pending_when_alarm_start_fails);
    RUN_TEST(test_doorbell_queues_received_event_once);
    RUN_TEST(test_doorbell_enqueue_failure_keeps_handshake_pending);
    RUN_TEST(test_transport_error_queues_failed_event);
    RUN_TEST(test_transport_error_enqueue_failure_keeps_handshake_pending);
    RUN_TEST(test_timeout_queues_failed_event_once);
    RUN_TEST(test_timeout_enqueue_failure_remains_fail_closed);
    RUN_TEST(test_cancel_stops_alarm_before_it_expires);

    return UNITY_END();
}
