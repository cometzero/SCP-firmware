/* SPDX-License-Identifier: BSD-3-Clause */
#include <assert.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "../src/mod_ppu_v1.c"
static uint64_t ticks;
static int counter_error;
static unsigned int alarms, reports, queued;
static struct fwk_event queued_event;
int __fwk_put_event(struct fwk_event *event)
{
    queued_event = *event;
    queued++;
    return FWK_SUCCESS;
}
void fwk_log_printf(const char *level, const char *format, ...) { }
static int counter(fwk_id_t id, uint64_t *value)
{ *value = ticks; return counter_error; }
static int timestamp(fwk_id_t id, uint32_t us, uint64_t *value)
{ *value = us; return FWK_SUCCESS; }
static int alarm_start(fwk_id_t id, uint32_t us, enum mod_timer_alarm_type type,
                       void (*callback)(uintptr_t), uintptr_t param)
{
    assert(us == 1000 && type == MOD_TIMER_ALARM_TYPE_ONCE);
    alarms++;
    return FWK_SUCCESS;
}
static int report(fwk_id_t id, unsigned int state)
{ assert(state == MOD_PD_STATE_OFF); reports++; return FWK_SUCCESS; }
static struct ppu_v1_ppu_reg regs[2];
static struct ppu_v1_pd_ctx pd[2];
static const struct mod_ppu_v1_pd_config pd_config = {
    .cooperative_core_off = true,
};
static const struct mod_ppu_v1_config config = {
    .core_off_timer_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_TIMER, 0),
    .core_off_alarm_id = FWK_ID_SUB_ELEMENT_INIT(FWK_MODULE_IDX_TIMER, 0, 0),
    .core_off_timeout_us = 10000,
};
static const struct mod_timer_api timer = {
    .get_counter = counter, .time_to_timestamp = timestamp,
};
static const struct mod_timer_alarm_api alarm = { .start = alarm_start };
static struct mod_pd_driver_input_api driver = {
    .report_power_state_transition = report,
};
static void state(unsigned int core, uint32_t value)
{ *(volatile uint32_t *)&regs[core].PWSR = value; }
static void setup(void)
{
    memset(&ppu_v1_ctx, 0, sizeof(ppu_v1_ctx));
    memset(pd, 0, sizeof(pd)); memset(regs, 0, sizeof(regs));
    ticks = alarms = reports = queued = 0;
    counter_error = FWK_SUCCESS;
    ppu_v1_ctx.config = &config;
    ppu_v1_ctx.off_timer_api = &timer;
    ppu_v1_ctx.off_alarm_api = &alarm;
    ppu_v1_ctx.pd_ctx_table = pd;
    ppu_v1_ctx.pd_ctx_table_size = 2;
    for (int i = 0; i < 2; i++) {
        pd[i].config = &pd_config;
        pd[i].ppu.ppu_reg = &regs[i];
        pd[i].pd_driver_input_api = &driver;
        state(i, PPU_V1_MODE_ON);
    }
}
static int poll(uint64_t at)
{
    ticks = at;
    core_off_alarm(0);
    assert(queued && reports <= 2);
    return ppu_v1_process_event(&queued_event, NULL);
}
int main(void)
{
    fwk_id_t core = FWK_ID_ELEMENT(FWK_MODULE_IDX_PPU_V1, 0);
    setup();
    /* Requesting real OFF returns while PWSR remains ON: no fake completion. */
    assert(ppu_v1_core_pd_set_state(core, MOD_PD_STATE_OFF) == FWK_SUCCESS);
    assert(regs[0].PWPR == PPU_V1_MODE_OFF && reports == 0);
    assert(pd[0].off_pending && alarms == 1);
    ticks = 500;
    assert(request_core_off(&pd[0]) == FWK_SUCCESS);
    assert(pd[0].off_started == 0 && alarms == 1); /* No deadline refresh. */
    assert(ppu_v1_core_pd_set_state(core, MOD_PD_STATE_ON) == FWK_E_BUSY);
    assert(poll(1000) == FWK_SUCCESS && reports == 0 && alarms == 2);
    /* Other framework work/SCMI replies can run before hardware completion. */
    state(0, PPU_V1_MODE_OFF);
    assert(poll(2000) == FWK_SUCCESS && reports == 1);
    assert(!pd[0].off_pending && alarms == 2);
    assert(poll(3000) == FWK_SUCCESS && reports == 1); /* Stale alarm harmless. */
    setup();
    assert(request_core_off(&pd[0]) == FWK_SUCCESS);
    assert(poll(9999) == FWK_SUCCESS && reports == 0);
    assert(poll(10000) == FWK_E_TIMEOUT && reports == 0);
    assert(!pd[0].off_pending && regs[0].PWSR == PPU_V1_MODE_ON);
    assert(reconcile_core_off() == FWK_SUCCESS && reports == 0);
    state(0, PPU_V1_PWSR_PWR_DYN_STATUS | PPU_V1_MODE_OFF);
    assert(reconcile_core_off() == FWK_SUCCESS && reports == 0);
    state(0, PPU_V1_MODE_OFF);
    assert(reconcile_core_off() == FWK_SUCCESS && reports == 1);
    assert(reconcile_core_off() == FWK_SUCCESS && reports == 1);
    assert(!pd[0].off_report_overdue && pd[0].off_status == FWK_SUCCESS);
    setup();
    assert(request_core_off(&pd[0]) == FWK_SUCCESS);
    assert(request_core_off(&pd[1]) == FWK_SUCCESS && alarms == 1);
    state(0, PPU_V1_MODE_OFF);
    assert(poll(1000) == FWK_SUCCESS && reports == 1 && pd[1].off_pending);
    state(1, PPU_V1_MODE_OFF);
    assert(poll(2000) == FWK_SUCCESS && reports == 2);
    setup();
    state(0, PPU_V1_MODE_OFF);
    assert(request_core_off(&pd[0]) == FWK_SUCCESS && reports == 1 && alarms == 0);
    setup();
    /* OFF power bits alone do not acknowledge leaving dynamic policy. */
    state(0, PPU_V1_PWSR_PWR_DYN_STATUS | PPU_V1_MODE_OFF);
    assert(request_core_off(&pd[0]) == FWK_SUCCESS && reports == 0);
    assert(poll(1000) == FWK_SUCCESS && reports == 0 && pd[0].off_pending);
    state(0, PPU_V1_MODE_OFF);
    assert(poll(2000) == FWK_SUCCESS && reports == 1);
    /* Completed hardware wins when the framework observes it late. */
    for (uint64_t at = 10000; at <= 10001; at++) {
        setup();
        assert(request_core_off(&pd[0]) == FWK_SUCCESS);
        state(0, PPU_V1_MODE_OFF);
        assert(poll(at) == FWK_SUCCESS && reports == 1);
        assert(!pd[0].off_pending && pd[0].off_status == FWK_SUCCESS);
    }
    setup();
    assert(request_core_off(&pd[0]) == FWK_SUCCESS);
    state(0, PPU_V1_PWSR_PWR_DYN_STATUS | PPU_V1_MODE_OFF);
    assert(poll(10000) == FWK_E_TIMEOUT && reports == 0);
    assert(pd[0].off_status == FWK_E_TIMEOUT);
    setup();
    assert(request_core_off(&pd[0]) == FWK_SUCCESS);
    state(0, PPU_V1_MODE_OFF);
    counter_error = FWK_E_DEVICE;
    assert(poll(10001) == FWK_E_DEVICE && reports == 0);
    puts("cooperative PPU OFF: 13 cases PASS");
    return 0;
}
