/* SPDX-License-Identifier: BSD-3-Clause */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/mod_si0_platform.c"
#include SCMI_IMPL
#undef MOD_NAME
#include PPU_IMPL

#define NCORE 16
static struct ppu_v1_ppu_reg registers[NCORE];
static struct ppu_v1_pd_ctx domains[NCORE];
static struct mod_ppu_v1_pd_config domain_config = { .cooperative_core_off = true };
static struct fwk_event notifications[32];
static unsigned int notification_count, response_count, rse_calls, rse_notifies;
static unsigned int pd_requests, generation, queue_generation, schedules;
static int response_status, driver_error, schedule_error, response_error;
static bool pre_reset_queued;
static uint64_t now;
static fwk_id_t service;
static struct mod_scmi_system_power_config scmi_config;
static int counter(fwk_id_t id, uint64_t *value) { *value = now; return FWK_SUCCESS; }
static int timestamp(fwk_id_t id, uint32_t us, uint64_t *value)
{ *value = us; return FWK_SUCCESS; }
static int alarm_start(fwk_id_t id, uint32_t us, enum mod_timer_alarm_type type,
                       void (*callback)(uintptr_t), uintptr_t param)
{ assert(us == 1000); return FWK_SUCCESS; }
static int report(fwk_id_t id, unsigned int state) { return FWK_SUCCESS; }
static struct mod_timer_api timer = { .get_counter = counter, .time_to_timestamp = timestamp };
static struct mod_timer_alarm_api alarm = { .start = alarm_start };
static struct mod_pd_driver_input_api driver = { .report_power_state_transition = report };
static struct mod_ppu_v1_config ppu_config = { .core_off_timeout_us = 10000 };
void fwk_log_printf(const char *level, const char *format, ...) { }
int __fwk_put_event(struct fwk_event *event) { return FWK_SUCCESS; }
const char *fwk_module_get_element_name(fwk_id_t id) { return "core"; }
const void *fwk_module_get_data(fwk_id_t id) { return NULL; }
int fwk_module_get_element_count(fwk_id_t id, size_t *count)
{ *count = 0; return FWK_SUCCESS; }
void prepare_rse_response(void) { generation++; }
bool warm_reset_check_is_current(const struct fwk_event *event)
{ return event->params[0] == generation; }
int schedule_warm_reset_check(void)
{ schedules++; queue_generation = generation; return schedule_error; }
int notify_rse_and_wait_for_response(void) { rse_calls++; return FWK_PENDING; }
int pd_transition_ap_platform_hook(unsigned int state) { return FWK_SUCCESS; }
int fwk_notification_notify(struct fwk_event *event, unsigned int *count)
{
    assert(notification_count < 32);
    notifications[notification_count++] = *event;
    *count = 1;
    return FWK_SUCCESS;
}
static int get_agent_id(fwk_id_t id, unsigned int *agent)
{ *agent = 1; return FWK_SUCCESS; }
static int get_agent_type(unsigned int agent, enum scmi_agent_type *type)
{ *type = SCMI_AGENT_TYPE_PSCI; return FWK_SUCCESS; }
static int respond(fwk_id_t id, const void *payload, size_t size)
{ assert(fwk_id_is_equal(id, service)); if (response_error != FWK_SUCCESS) return response_error; response_count++; response_status = *(int32_t *)payload; return FWK_SUCCESS; }
static void notify(fwk_id_t id, int protocol, int message, const void *payload, size_t size)
{ rse_notifies++; }
static struct mod_scmi_from_protocol_api scmi_api = {
    .get_agent_id = get_agent_id, .get_agent_type = get_agent_type,
    .respond = respond, .notify = notify,
};
static int pd_shutdown(enum mod_pd_system_shutdown type)
{ assert(type == MOD_PD_SYSTEM_WARM_RESET); pre_reset_queued = true; return FWK_PENDING; }
static int pd_set(fwk_id_t id, bool response, unsigned int state)
{ pd_requests++; return pd_requests == 2 ? driver_error : FWK_SUCCESS; }
static int pd_get(fwk_id_t id, unsigned int *state)
{
    unsigned int i = NCORE - 1 - fwk_id_get_element_idx(id);
    *state = (registers[i].PWSR & 0x10fU) == 0 ? MOD_PD_STATE_OFF : MOD_PD_STATE_ON;
    return FWK_SUCCESS;
}
static struct mod_pd_restricted_api pd_api = {
    .system_shutdown = pd_shutdown, .set_state = pd_set, .get_state = pd_get,
};
static fwk_id_t subscriptions[2];
static void set_state(unsigned int core, uint32_t value)
{ *(volatile uint32_t *)&registers[NCORE - 1 - core].PWSR = value; }
static void setup(void)
{
    static const struct mod_si0_platform_config platform = { 0 };

    memset(&si0_platform_ctx, 0, sizeof(si0_platform_ctx));
    si0_platform_ctx.config = &platform;
    memset(&scmi_sys_power_ctx, 0, sizeof(scmi_sys_power_ctx));
    memset(&ppu_v1_ctx, 0, sizeof(ppu_v1_ctx));
    memset(domains, 0, sizeof(domains)); memset(registers, 0, sizeof(registers));
    notification_count = response_count = rse_calls = rse_notifies = pd_requests = schedules = 0;
    generation = queue_generation = 0; now = 0; driver_error = schedule_error = FWK_SUCCESS;
    pre_reset_queued = false; response_status = 123; response_error = FWK_SUCCESS;
    service = FWK_ID_ELEMENT(FWK_MODULE_IDX_SCMI, 0);
    scmi_config = (struct mod_scmi_system_power_config) {
        .warm_reset_ready_id = FWK_ID_NOTIFICATION(FWK_MODULE_IDX_SI0_PLATFORM,
            MOD_SI0_PLATFORM_NOTIFICATION_IDX_WARM_RESET_READY),
        .warm_reset_ready_source_id = FWK_ID_MODULE(FWK_MODULE_IDX_SI0_PLATFORM),
        .policy_completion_source_id = FWK_ID_MODULE(FWK_MODULE_IDX_SI0_PLATFORM),
    };
    scmi_sys_power_ctx.config = &scmi_config;
    scmi_sys_power_ctx.scmi_api = &scmi_api;
    scmi_sys_power_ctx.pd_api = &pd_api;
    subscriptions[0] = FWK_ID_NONE;
    subscriptions[1] = FWK_ID_ELEMENT(FWK_MODULE_IDX_SCMI, 1);
    scmi_sys_power_ctx.system_power_notifications = subscriptions;
    scmi_sys_power_ctx.agent_count = 2;
    si0_platform_ctx.mod_pd_restricted_api = &pd_api;
    si0_platform_ctx.policy_status_api = &policy_status_api;
    si0_platform_ctx.policy_api = &policy_api;
    ppu_v1_ctx.pd_ctx_table = domains; ppu_v1_ctx.pd_ctx_table_size = NCORE;
    ppu_v1_ctx.config = &ppu_config; ppu_v1_ctx.off_timer_api = &timer;
    ppu_v1_ctx.off_alarm_api = &alarm;
    for (unsigned int i = 0; i < NCORE; i++) {
        domains[i].config = &domain_config;
        domains[i].bound_id = FWK_ID_ELEMENT(FWK_MODULE_IDX_POWER_DOMAIN, NCORE - 1 - i);
        domains[i].ppu.ppu_reg = &registers[i];
        domains[i].pd_driver_input_api = &driver;
        registers[i].PWPR = PPU_V1_PWPR_DYNAMIC_EN;
        set_state(i, PPU_V1_PWSR_PWR_DYN_STATUS | PPU_V1_MODE_ON);
    }
}
static void command(void)
{
    struct scmi_sys_power_state_set_a2p request = { .system_state = SCMI_SYSTEM_STATE_WARM_RESET };
    assert(scmi_sys_power_state_set_handler(service, (const uint32_t *)&request) == FWK_SUCCESS);
}
static void start_platform(void)
{
    struct fwk_event event = {
        .id = mod_pd_notification_id_pre_warmreset,
        .source_id = FWK_ID_MODULE(FWK_MODULE_IDX_POWER_DOMAIN),
        .target_id = FWK_ID_MODULE(FWK_MODULE_IDX_SI0_PLATFORM),
    };
    assert(pre_reset_queued);
    assert(si0_platform_process_notification(&event, NULL) == FWK_SUCCESS);
}
static void install_policies(void)
{
    assert(pd_requests == NCORE);
    for (unsigned int i = 0; i < NCORE; i++)
        assert(ppu_v1_core_pd_set_state(FWK_ID_ELEMENT(FWK_MODULE_IDX_PPU_V1, i), MOD_PD_STATE_OFF) == FWK_SUCCESS);
}
static int tick(void)
{
    struct fwk_event event = { .id = mod_si0_platform_event_check_ppu_off };
    event.params[0] = queue_generation;
    now += 1000;
    return si0_platform_process_event(&event, NULL);
}
static void deliver(void)
{
    unsigned int count = notification_count;
    notification_count = 0;
    for (unsigned int i = 0; i < count; i++)
        assert(scmi_sys_power_process_notification(&notifications[i], NULL) == FWK_SUCCESS);
}
static void policy_ready(void)
{
    for (unsigned int i = 0; i < NCORE; i++) set_state(i, i == 0 ? PPU_V1_MODE_ON : PPU_V1_MODE_OFF);
}
static void failure_late_off(void)
{
    deliver();
    assert(response_count == 1 && response_status == SCMI_GENERIC_ERROR);
    assert(!si0_platform_ctx.power_down_active);
    for (unsigned int i = 0; i < NCORE; i++) set_state(i, PPU_V1_MODE_OFF);
    assert(tick() == FWK_SUCCESS);
    assert(rse_calls == 0 && rse_notifies == 0 && notification_count == 0);
}
int main(void)
{
    setup();
    /* A prior CPU_OFF timed out while leaving WFI to a later instruction. */
    domains[6].off_status = FWK_E_TIMEOUT;
    domains[6].off_report_overdue = true;
    set_state(NCORE - 1 - 6, PPU_V1_MODE_OFF);
    assert(reconcile_core_off() == FWK_SUCCESS);
    assert(domains[6].off_status == FWK_E_TIMEOUT); /* dynamic policy */
    registers[6].PWPR = PPU_V1_MODE_OFF;
    set_state(NCORE - 1 - 6, PPU_V1_MODE_ON);
    assert(reconcile_core_off() == FWK_SUCCESS);
    assert(domains[6].off_status == FWK_E_TIMEOUT); /* still ON */
    set_state(NCORE - 1 - 6, PPU_V1_MODE_OFF);
    command(); start_platform();
    assert(domains[6].off_status == FWK_SUCCESS);
    assert(response_count == 0 && rse_calls == 0);
    setup(); command(); assert(response_count == 0 && pd_requests == 0);
    start_platform(); assert(response_count == 0 && pd_requests == NCORE);
    install_policies(); assert(tick() == FWK_SUCCESS && notification_count == 0);
    const void *api = NULL;
    assert(scmi_sys_power_process_bind_request(FWK_ID_MODULE(FWK_MODULE_IDX_TIMER),
        FWK_ID_MODULE(FWK_MODULE_IDX_SCMI_SYSTEM_POWER),
        FWK_ID_API(FWK_MODULE_IDX_SCMI_SYSTEM_POWER, MOD_SCMI_SYS_POWER_API_IDX_POLICY), &api) == FWK_E_ACCESS);
    assert(scmi_sys_power_process_bind_request(FWK_ID_MODULE(FWK_MODULE_IDX_SI0_PLATFORM),
        FWK_ID_MODULE(FWK_MODULE_IDX_SCMI_SYSTEM_POWER),
        FWK_ID_API(FWK_MODULE_IDX_SCMI_SYSTEM_POWER, MOD_SCMI_SYS_POWER_API_IDX_POLICY), &api) == FWK_SUCCESS);
    assert(api == &policy_api);
    policy_ready(); assert(tick() == FWK_SUCCESS);
    assert(registers[NCORE - 1].PWSR == PPU_V1_MODE_ON);
    assert(response_count == 1 && response_status == SCMI_SUCCESS && rse_calls == 0);
    assert(policy_api.complete(FWK_SUCCESS) == FWK_E_STATE);
    assert(response_count == 1);
    assert(si0_platform_ctx.warm_reset_check_cnt == 2);
    set_state(0, PPU_V1_MODE_OFF); assert(tick() == FWK_SUCCESS); deliver();
    assert(rse_calls == 1 && rse_notifies == 1);
    puts("queued policy ON/dyn0 -> AP reply -> actual OFF -> RSE; dyn1/wrong source/duplicate: PASS");
    setup(); command(); start_platform(); install_policies();
    for (int i = 0; i < 10; i++) assert(tick() == FWK_SUCCESS);
    assert(si0_platform_ctx.warm_reset_check_cnt == 10); failure_late_off();
    puts("policy timeout uses original ten ticks; failure then late OFF cannot release RSE: PASS");
    unsigned int old_generation = generation;
    for (unsigned int i = 0; i < NCORE; i++) {
        assert(complete_core_off(&domains[i]) == FWK_SUCCESS);
        registers[i].PWPR = PPU_V1_PWPR_DYNAMIC_EN;
        set_state(i, PPU_V1_PWSR_PWR_DYN_STATUS | PPU_V1_MODE_ON);
    }
    pd_requests = 0;
    command(); assert(response_count == 1 && scmi_sys_power_ctx.policy_response_pending);
    start_platform(); assert(generation == old_generation + 1);
    struct fwk_event stale = { .id = mod_si0_platform_event_check_ppu_off };
    stale.params[0] = old_generation;
    assert(si0_platform_process_event(&stale, NULL) == FWK_SUCCESS);
    assert(si0_platform_ctx.warm_reset_check_cnt == 0 && response_count == 1);
    install_policies(); policy_ready(); assert(tick() == FWK_SUCCESS);
    assert(response_count == 2 && response_status == SCMI_SUCCESS && rse_calls == 0);
    puts("new transaction rejects stale queued check and requires fresh policy completion: PASS");
    setup(); command(); start_platform(); install_policies();
    registers[0].PWPR = PPU_V1_MODE_ON; assert(tick() == FWK_SUCCESS); failure_late_off();
    puts("PPU policy denial unblocks AP with failure, never RSE: PASS");
    setup(); command(); driver_error = FWK_E_DEVICE; start_platform(); failure_late_off();
    puts("partial request/driver failure is fail-closed: PASS");
    setup(); command(); start_platform(); install_policies();
    for (int i = 0; i < 8; i++) assert(tick() == FWK_SUCCESS);
    policy_ready(); assert(tick() == FWK_SUCCESS); deliver();
    assert(si0_platform_ctx.warm_reset_check_cnt == 9);
    assert(tick() == FWK_E_TIMEOUT); assert(!si0_platform_ctx.power_down_active && rse_calls == 0);
    puts("policy acceptance does not restart actual-OFF budget: PASS");
    setup(); command(); start_platform(); install_policies(); policy_ready();
    response_error = FWK_E_DEVICE;
    assert(tick() == FWK_E_DEVICE);
    assert(response_count == 0 && scmi_sys_power_ctx.policy_response_pending);
    assert(!si0_platform_ctx.power_down_active);
    for (unsigned int i = 0; i < NCORE; i++) set_state(i, PPU_V1_MODE_OFF);
    assert(tick() == FWK_SUCCESS && rse_calls == 0 && rse_notifies == 0);
    puts("response transport failure is not AP delivery and cannot release RSE: PASS");
    setup(); command(); start_platform(); install_policies();
    for (int i = 0; i < 9; i++) assert(tick() == FWK_SUCCESS);
    policy_ready(); assert(tick() == FWK_SUCCESS); failure_late_off();
    puts("policy acceptance at exhausted OFF budget fails without new deadline: PASS");
    setup(); command(); start_platform();
    struct fwk_event request = { .id = mod_pd_notification_id_pre_warmreset,
        .source_id = FWK_ID_MODULE(FWK_MODULE_IDX_POWER_DOMAIN),
        .target_id = FWK_ID_MODULE(FWK_MODULE_IDX_SI0_PLATFORM) };
    assert(si0_platform_process_notification(&request, NULL) == FWK_E_BUSY);
    request.source_id = FWK_ID_MODULE(FWK_MODULE_IDX_TIMER);
    assert(si0_platform_process_notification(&request, NULL) == FWK_E_ACCESS);
    assert(pd_requests == NCORE && generation == 1);
    command(); assert(response_status == SCMI_BUSY && scmi_sys_power_ctx.policy_response_pending);
    puts("duplicate/wrong-source requests cannot reset transaction or budget: PASS");
    setup(); command(); schedule_error = FWK_E_DEVICE; start_platform();
    failure_late_off();
    puts("policy check scheduling failure unblocks AP with failure: PASS");
    setup();
    scmi_config.shutdown_ready_id = FWK_ID_NOTIFICATION(FWK_MODULE_IDX_SI0_PLATFORM,
        MOD_SI0_PLATFORM_NOTIFICATION_IDX_SHUTDOWN_READY);
    scmi_config.shutdown_ready_source_id = FWK_ID_MODULE(FWK_MODULE_IDX_SI0_PLATFORM);
    struct scmi_sys_power_state_set_a2p shutdown = {
        .flags = STATE_SET_FLAGS_GRACEFUL_REQUEST, .system_state = SCMI_SYSTEM_STATE_SHUTDOWN };
    assert(scmi_sys_power_state_set_handler(service, (const uint32_t *)&shutdown) == FWK_SUCCESS);
    assert(response_count == 0 && notification_count == 1);
    struct fwk_event shutdown_request = notifications[0]; notification_count = 0;
    shutdown_request.target_id = FWK_ID_MODULE(FWK_MODULE_IDX_SI0_PLATFORM);
    assert(si0_platform_process_notification(&shutdown_request, NULL) == FWK_SUCCESS);
    install_policies(); policy_ready(); assert(tick() == FWK_SUCCESS);
    assert(response_count == 1 && response_status == SCMI_SUCCESS && rse_calls == 0);
    set_state(0, PPU_V1_MODE_OFF); assert(tick() == FWK_SUCCESS); deliver();
    assert(rse_calls == 0 && rse_notifies == 1 && !si0_platform_ctx.power_down_active);
    puts("graceful shutdown replies after policy, notifies RSE only after OFF, never boots AP: PASS");
    setup(); scmi_config.policy_completion_source_id = FWK_ID_NONE; command();
    assert(response_count == 1 && response_status == SCMI_SUCCESS);
    puts("nonconfigured SCMI response remains immediate: PASS");
    return 0;
}
