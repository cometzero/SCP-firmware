/* SPDX-License-Identifier: BSD-3-Clause */
#include <assert.h>
#include <fwk_id.h>
#include <fwk_module_idx.h>
#include "../src/platform_rse.c"

static uint64_t counter;
static unsigned int released;
static unsigned int queued;
static unsigned int stopped;
static void (*alarm_callback)(uintptr_t);
static uintptr_t alarm_param;
static struct fwk_event queued_event;

int __fwk_put_event(struct fwk_event *event)
{
    assert(fwk_id_type_is_valid(event->source_id));
    queued_event = *(const struct fwk_event *)event;
    queued++;
    return FWK_SUCCESS;
}

static int alarm_start(fwk_id_t id, unsigned int delay,
                       enum mod_timer_alarm_type type,
                       void (*callback)(uintptr_t), uintptr_t param)
{
    assert(delay == 1000);
    assert(type == MOD_TIMER_ALARM_TYPE_ONCE);
    alarm_callback = callback;
    alarm_param = param;
    return FWK_SUCCESS;
}

static int alarm_stop(fwk_id_t id)
{
    stopped++;
    return FWK_SUCCESS;
}

int fwk_module_bind(fwk_id_t target, fwk_id_t api, const void *out)
{
    return FWK_E_SUPPORT;
}

static int get_counter(fwk_id_t id, uint64_t *value)
{
    *value = counter;
    return FWK_SUCCESS;
}

static int time_to_timestamp(fwk_id_t id, uint32_t us, uint64_t *ticks)
{
    *ticks = (uint64_t)us * 10;
    return FWK_SUCCESS;
}

static int release(fwk_id_t id)
{
    released++;
    return FWK_SUCCESS;
}

int main(void)
{
    const struct mod_si0_platform_config config = { .rse_sync_wait_us = 60000 };
    const struct mod_timer_api timer = {
        .get_counter = get_counter, .time_to_timestamp = time_to_timestamp,
        /* The blocking wait callback deliberately does not exist. */
    };
    const struct mod_transport_firmware_api transport = {
        .release_transport_channel_lock = release,
    };
    const struct mod_timer_alarm_api alarm = {
        .start = alarm_start, .stop = alarm_stop,
    };
    ctx.alarm_api = &alarm;
    ctx.config = &config;
    ctx.timer_api = &timer;
    ctx.transport_api = &transport;

    prepare_rse_response();
    assert(stopped == 1);
    assert(schedule_warm_reset_check() == FWK_SUCCESS);
    /* Pending work must not refill the normal event queue until the alarm. */
    assert(queued == 0);
    alarm_callback(alarm_param);
    assert(queued == 1);
    assert(warm_reset_check_is_current(&queued_event));
    uintptr_t old_param = alarm_param;
    prepare_rse_response();
    assert(!warm_reset_check_is_current(&queued_event));
    alarm_callback(old_param);
    assert(queued == 1);
    counter = 100;
    assert(notify_rse_and_wait_for_response() == FWK_PENDING);
    for (unsigned int i = 0; i < 100; i++)
        assert(notify_rse_and_wait_for_response() == FWK_PENDING);
    counter += 599999;
    assert(notify_rse_and_wait_for_response() == FWK_PENDING);
    counter++;
    assert(notify_rse_and_wait_for_response() == FWK_E_TIMEOUT);
    /* Starting another reset discards the previous deadline/response. */
    prepare_rse_response();
    assert(notify_rse_and_wait_for_response() == FWK_PENDING);
    assert(signal_message(config.transport_id) == FWK_SUCCESS);
    assert(notify_rse_and_wait_for_response() == FWK_SUCCESS);
    assert(released == 1);
    /* An IRQ before the first check must be retained, not cleared there. */
    prepare_rse_response();
    assert(signal_message(config.transport_id) == FWK_SUCCESS);
    assert(notify_rse_and_wait_for_response() == FWK_SUCCESS);
    /* A stale response cannot complete a subsequent reset. */
    prepare_rse_response();
    assert(notify_rse_and_wait_for_response() == FWK_PENDING);
    /* Unsigned elapsed-time comparison handles counter wraparound. */
    prepare_rse_response();
    counter = UINT64_MAX - 100;
    assert(notify_rse_and_wait_for_response() == FWK_PENDING);
    counter += 600000;
    assert(notify_rse_and_wait_for_response() == FWK_E_TIMEOUT);
    return 0;
}
