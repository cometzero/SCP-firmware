/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Exercise the monitor's real event handlers with independently scheduled
 * status receipts, timer interrupts and framework dispatch.
 */
#include <fwk_time.h>

#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "../src/mod_pfdi_monitor.c"

static fwk_timestamp_t now;
static char last_log[256];
static void (*expire)(uintptr_t);
static uintptr_t alarm_id;
static struct fwk_event events[8];
static unsigned int count;
static int enqueue_status;
static uint32_t armed_period;
static struct pfdi_monitor_core_context core;

int __fwk_put_event(struct fwk_event *event)
{
    if (enqueue_status != FWK_SUCCESS)
        return enqueue_status;
    assert(count < sizeof(events) / sizeof(events[0]));
    events[count++] = *event;
    return FWK_SUCCESS;
}

fwk_timestamp_t fwk_time_current(void)
{
    return now;
}

void fwk_log_printf(const char *level, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(last_log, sizeof(last_log), format, args);
    va_end(args);
}

const char *fwk_module_get_element_name(fwk_id_t id)
{
    return "CPU0";
}

static int start(fwk_id_t id, uint32_t us, enum mod_timer_alarm_type type,
                 void (*callback)(uintptr_t), uintptr_t param)
{
    assert(type == MOD_TIMER_ALARM_TYPE_ONCE);
    expire = callback;
    alarm_id = param;
    armed_period = us;
    return FWK_SUCCESS;
}

static int stop(fwk_id_t id)
{
    return FWK_SUCCESS;
}

static const struct mod_timer_alarm_api timer = { .start = start, .stop = stop };
static struct mod_pfdi_monitor_core_config config = {
    .oor_pfdi_period_us = 60000, .boot_timeout_us = 90000,
    .onl_pfdi_period_us = 60000,
};

static fwk_id_t setup(fwk_timestamp_t base)
{
    fwk_id_t id = FWK_ID_ELEMENT(FWK_MODULE_IDX_PFDI_MONITOR, 0);
    struct fwk_event status = {
        .id = FWK_ID_EVENT(FWK_MODULE_IDX_PFDI_MONITOR,
                           PFDI_MONITOR_EVENT_IDX_ONL_STATUS),
        .target_id = id,
    };
    core = (struct pfdi_monitor_core_context){
        .core_cfg = &config, .alarm_api = &timer,
        .core_state = PFDI_MONITOR_STATE_WAIT_FOR_BOOT,
    };
    ctx.core_ctx_table = &core;
    ctx.core_count = 1;
    now = base;
    count = 0;
    enqueue_status = FWK_SUCCESS;
    assert(pfdi_monitor_process_event(&status, NULL) == FWK_SUCCESS);
    assert(armed_period == config.onl_pfdi_period_us);
    return id;
}

static unsigned int timeouts(void)
{
    unsigned int i, result = 0;
    for (i = 0; i < count; ++i)
        if (fwk_id_get_event_idx(events[i].id) == PFDI_MONITOR_EVENT_IDX_TIMEOUT)
            ++result;
    return result;
}

int main(void)
{
    fwk_id_t id;
    unsigned int i;

    /* A valid receipt arrived before expiry but its normal event is pending. */
    id = setup(0);
    now = FWK_US(59999);
    pfdi_monitor_onl_status(id, 0);
    now = FWK_US(61000);
    expire(alarm_id);
    assert(timeouts() == 0);
    assert(strstr(last_log, "Timely status queued at timeout for CPU0"));
    assert(pfdi_monitor_process_event(&events[0], NULL) == FWK_SUCCESS);
    now += FWK_US(60000);
    expire(alarm_id);
    assert(timeouts() == 1);

    /* A dropped, failed or invalid-phase status cannot satisfy the monitor. */
    for (i = 0; i < 4; ++i) {
        id = setup(0);
        now = FWK_US(100);
        if (i == 0) {
            enqueue_status = FWK_E_NOMEM;
            pfdi_monitor_onl_status(id, 0);
            enqueue_status = FWK_SUCCESS;
        } else if (i == 1) {
            pfdi_monitor_onl_status(id, 1);
        } else if (i == 2) {
            pfdi_monitor_oor_status(id, 0);
        }
        now = FWK_US(60000);
        expire(alarm_id);
        assert(timeouts() == 1);
    }

    /* On-time means strictly before expiry, across counter wrap as well. */
    id = setup(UINT64_MAX - FWK_US(30000));
    now += FWK_US(59999);
    pfdi_monitor_onl_status(id, 0);
    now += FWK_US(2);
    pfdi_monitor_onl_status(id, 0);
    expire(alarm_id);
    assert(timeouts() == 0);

    for (i = 0; i <= 1; ++i) {
        id = setup(0);
        now = FWK_US(60000 + i);
        pfdi_monitor_onl_status(id, 0);
        expire(alarm_id);
        assert(timeouts() == 1);
        /* Later dispatch doesn't cancel the already queued deadline fault. */
        assert(pfdi_monitor_process_event(&events[0], NULL) == FWK_SUCCESS);
        assert(timeouts() == 1);
    }

    /* A late normal event runs before the delayed timer ISR. */
    id = setup(0);
    now = FWK_US(61000);
    pfdi_monitor_onl_status(id, 0);
    assert(pfdi_monitor_process_event(&events[0], NULL) == FWK_SUCCESS);
    assert(timeouts() == 1);
    assert(pfdi_monitor_process_event(&events[1], NULL) == FWK_SUCCESS);
    assert(strstr(last_log, "age_us=61000 period_us=60000 receipt_us=61000 flags=3"));

    /* Replay the AP monitor deadline and measured late receipt from QEMU. */
    config.onl_pfdi_period_us = 100000;
    id = setup(0);
    now = FWK_US(100308);
    expire(alarm_id);
    now = FWK_US(104282);
    pfdi_monitor_onl_status(id, 0);
    assert(timeouts() == 1);
    assert(pfdi_monitor_process_event(&events[1], NULL) == FWK_SUCCESS);
    assert(timeouts() == 1 && armed_period == 100000);
    assert(pfdi_monitor_process_event(&events[0], NULL) == FWK_SUCCESS);
    assert(strstr(last_log, "age_us=100308 period_us=100000 receipt_us=0 flags=0"));

    /* A valid OoR report also satisfies the out-of-reset window. */
    core.core_state = PFDI_MONITOR_STATE_WAIT_FOR_OOR;
    now += FWK_US(1000);
    pfdi_monitor_oor_status(id, 0);
    now += FWK_US(99000);
    expire(alarm_id);
    assert(timeouts() == 1);
    assert(pfdi_monitor_process_event(&events[2], NULL) == FWK_SUCCESS);
    assert(armed_period == config.boot_timeout_us);
    puts("PFDI deadline ordering PASS");
    return 0;
}
