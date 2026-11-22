/* SPDX-License-Identifier: BSD-3-Clause */
/* Native source-backed policy barrier test; no physical power timing model. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/mod_scmi_power_domain.c"
#include PPU_IMPL

static struct scmi_pd_operations operations[2];
static struct ppu_v1_ppu_reg registers[2];
static struct ppu_v1_pd_ctx domains[2];
static struct mod_scmi_pd_config config = { .core_off_policy_timeout_us = 5000 };
static uint64_t now;
static unsigned responses, requests, starts, stops, enqueues;
static int32_t response;
static int counter_error, set_error, alarm_error, queue_error, respond_error;
static bool in_isr;
static uintptr_t alarm_generation;
static struct fwk_event queued;
static int counter(fwk_id_t id, uint64_t *value)
{ *value = now; return counter_error; }
static int start(fwk_id_t id, uint32_t us, enum mod_timer_alarm_type type,
                 void (*callback)(uintptr_t), uintptr_t param)
{
    assert(!in_isr && us == 1000 && type == MOD_TIMER_ALARM_TYPE_PERIODIC);
    assert(callback == core_off_policy_alarm); starts++; alarm_generation = param;
    return alarm_error;
}
static int stop(fwk_id_t id) { assert(!in_isr); stops++; return FWK_SUCCESS; }
static int reply(fwk_id_t id, const void *payload, size_t size)
{ assert(!in_isr && size == 4); responses++; response = *(int32_t *)payload; return respond_error; }
static int agent(fwk_id_t id, unsigned int *value) { *value = 1; return FWK_SUCCESS; }
static int agent_type(unsigned int id, enum scmi_agent_type *value)
{ *value = SCMI_AGENT_TYPE_PSCI; return FWK_SUCCESS; }
static int pd_type(fwk_id_t id, enum mod_pd_type *value)
{ *value = MOD_PD_TYPE_CORE; return FWK_SUCCESS; }
static int pd_set(fwk_id_t id, bool sync, unsigned int state)
{ assert(!sync); requests++; return set_error; }
static struct mod_timer_api timer = { .get_counter = counter };
static struct mod_timer_alarm_api alarm = { .start = start, .stop = stop };
static struct mod_pd_restricted_api pd = { .set_state = pd_set, .get_domain_type = pd_type };
static struct mod_scmi_from_protocol_api scmi = {
    .respond = reply, .get_agent_id = agent, .get_agent_type = agent_type,
};
void fwk_log_printf(const char *level, const char *format, ...) { }
int __fwk_put_event(struct fwk_event *event)
{
    assert(in_isr);
    assert(fwk_id_is_equal(event->source_id, FWK_ID_MODULE(FWK_MODULE_IDX_SCMI_POWER_DOMAIN)));
    assert(fwk_id_is_equal(event->target_id, event->source_id));
    assert(fwk_id_get_event_idx(event->id) == SCMI_PD_EVENT_IDX_CORE_OFF_POLICY);
    enqueues++; queued = *event; return queue_error;
}
bool fwk_module_is_valid_element_id(fwk_id_t id)
{ return fwk_id_get_element_idx(id) < 2; }
const char *fwk_module_get_element_name(fwk_id_t id) { return "core"; }
static void setup(void)
{
    memset(&scmi_pd_ctx, 0, sizeof(scmi_pd_ctx));
    memset(&ppu_v1_ctx, 0, sizeof(ppu_v1_ctx));
    memset(operations, 0, sizeof(operations)); memset(registers, 0, sizeof(registers));
    memset(domains, 0, sizeof(domains));
    responses = requests = starts = stops = enqueues = 0; now = 0;
    counter_error = set_error = alarm_error = queue_error = respond_error = FWK_SUCCESS;
    in_isr = false; response = 123;
    scmi_pd_ctx.ops = operations; scmi_pd_ctx.domain_count = 2;
    scmi_pd_ctx.config = &config; scmi_pd_ctx.pd_api = &pd; scmi_pd_ctx.scmi_api = &scmi;
    scmi_pd_ctx.policy_api = &policy_status_api; scmi_pd_ctx.policy_timeout = 5000;
    scmi_pd_ctx.policy_timer_api = &timer; scmi_pd_ctx.policy_alarm_api = &alarm;
    ppu_v1_ctx.pd_ctx_table = domains; ppu_v1_ctx.pd_ctx_table_size = 2;
    for (unsigned i = 0; i < 2; i++) {
        operations[i].service_id = FWK_ID_NONE;
        domains[i].bound_id = FWK_ID_ELEMENT(FWK_MODULE_IDX_POWER_DOMAIN, i);
        domains[i].ppu.ppu_reg = &registers[i];
        registers[i].PWPR = PPU_V1_PWPR_DYNAMIC_EN;
        *(volatile uint32_t *)&registers[i].PWSR = PPU_V1_PWSR_PWR_DYN_STATUS | PPU_V1_MODE_ON;
    }
}
static int command(unsigned domain, unsigned state)
{
    struct scmi_pd_power_state_set_a2p request = { .domain_id = domain, .power_state = state };
    return scmi_pd_power_state_set_handler(FWK_ID_ELEMENT(FWK_MODULE_IDX_SCMI, domain),
        (const uint32_t *)&request);
}
static int tick(void)
{
    unsigned before = responses;
    in_isr = true; core_off_policy_alarm(alarm_generation); in_isr = false;
    assert(responses == before);
    now += 1000;
    return queue_error == FWK_SUCCESS ? scmi_pd_process_event(&queued, NULL) : FWK_SUCCESS;
}
static void installed(unsigned domain)
{
    registers[domain].PWPR = PPU_V1_MODE_OFF;
    *(volatile uint32_t *)&registers[domain].PWSR = PPU_V1_MODE_ON;
}
static void idle(unsigned expected)
{
    assert(responses == expected && scmi_pd_ctx.policy_pending_count == 0);
    assert(fwk_id_is_equal(operations[0].service_id, FWK_ID_NONE));
}
int main(void)
{
    setup(); scmi_pd_ctx.config = NULL; assert(command(0, MOD_PD_STATE_OFF) == FWK_SUCCESS);
    assert(responses == 1 && response == SCMI_SUCCESS && starts == 0);
    setup(); assert(command(0, MOD_PD_STATE_OFF) == FWK_SUCCESS);
    assert(responses == 0 && requests == 1 && starts == 1);
    assert(tick() == FWK_SUCCESS && responses == 0);
    registers[0].PWPR = 0; assert(tick() == FWK_SUCCESS && responses == 0);
    installed(0); assert(tick() == FWK_SUCCESS); idle(1);
    assert(response == SCMI_SUCCESS && registers[0].PWSR == PPU_V1_MODE_ON && stops == 1);
    assert(tick() == FWK_SUCCESS); idle(1);

    setup(); command(0, MOD_PD_STATE_OFF);
    command(0, MOD_PD_STATE_ON); assert(response == SCMI_BUSY && requests == 1);
    command(0, MOD_PD_STATE_OFF); assert(response == SCMI_BUSY && requests == 1);
    installed(0); tick(); idle(3);

    setup(); command(0, MOD_PD_STATE_OFF); command(1, MOD_PD_STATE_OFF);
    assert(starts == 1); installed(0); tick(); assert(responses == 1 && stops == 0);
    installed(1); tick(); idle(2); assert(stops == 1);

    /* A delayed poll must accept an installed static policy. */
    setup(); command(0, MOD_PD_STATE_OFF); now = 5000; installed(0); tick(); idle(1);
    assert(response == SCMI_SUCCESS);
    /* At the exact deadline only an unresolved policy times out. */
    setup(); command(0, MOD_PD_STATE_OFF); now = 4000; installed(0); tick(); idle(1);
    assert(response == SCMI_SUCCESS);
    setup(); command(0, MOD_PD_STATE_OFF); now = 4000; tick(); idle(1);
    assert(response == SCMI_GENERIC_ERROR);
    setup(); command(0, MOD_PD_STATE_OFF); now = 5000; tick(); idle(1);
    assert(response == SCMI_GENERIC_ERROR);
    /* Static PWPR is insufficient while PWSR still reports dynamic mode. */
    setup(); command(0, MOD_PD_STATE_OFF); registers[0].PWPR = 0;
    now = 4000; tick(); idle(1); assert(response == SCMI_GENERIC_ERROR);
    /* A driver failure wins even when the registers show acceptance. */
    setup(); command(0, MOD_PD_STATE_OFF); installed(0);
    domains[0].off_status = FWK_E_DEVICE; now = 5000; tick(); idle(1);
    assert(response == SCMI_GENERIC_ERROR);
    /* Preserve the separate PPU actual-OFF timeout (configured as 10 ms). */
    setup(); command(0, MOD_PD_STATE_OFF); installed(0);
    domains[0].off_status = FWK_E_TIMEOUT; now = 10000; tick(); idle(1);
    assert(response == SCMI_GENERIC_ERROR);
    setup(); command(0, MOD_PD_STATE_OFF); domains[0].off_status = FWK_E_DEVICE; tick(); idle(1);
    assert(response == SCMI_GENERIC_ERROR);
    setup(); set_error = FWK_E_NOMEM; command(0, MOD_PD_STATE_OFF); idle(1);
    assert(response == SCMI_GENERIC_ERROR && starts == 0 && stops == 0);
    setup(); alarm_error = FWK_E_DEVICE; command(0, MOD_PD_STATE_OFF); idle(1);
    assert(response == SCMI_GENERIC_ERROR && stops == 1);
    setup(); counter_error = FWK_E_DEVICE; command(0, MOD_PD_STATE_OFF); idle(1);
    assert(response == SCMI_GENERIC_ERROR && requests == 0);
    setup(); command(0, MOD_PD_STATE_OFF); counter_error = FWK_E_DEVICE; tick(); idle(1);
    assert(response == SCMI_GENERIC_ERROR);
    setup(); command(0, MOD_PD_STATE_OFF); installed(0);
    counter_error = FWK_E_DEVICE; tick(); idle(1);
    assert(response == SCMI_GENERIC_ERROR);

    setup(); command(0, MOD_PD_STATE_OFF); queue_error = FWK_E_NOMEM;
    for (unsigned i = 0; i < 6; i++) tick();
    assert(responses == 0 && enqueues == 6);
    queue_error = FWK_SUCCESS; installed(0); tick(); idle(1);
    assert(response == SCMI_SUCCESS);

    setup(); command(0, MOD_PD_STATE_OFF); installed(0); respond_error = FWK_E_DEVICE;
    assert(tick() == FWK_E_DEVICE); idle(1); tick(); idle(1);

    setup(); command(0, MOD_PD_STATE_OFF); installed(0); tick();
    struct fwk_event stale = queued;
    registers[0].PWPR = PPU_V1_PWPR_DYNAMIC_EN;
    command(0, MOD_PD_STATE_OFF);
    assert(scmi_pd_process_event(&stale, NULL) == FWK_SUCCESS && responses == 1);
    installed(0); tick(); idle(2);
    puts("PASS: core OFF policy barrier native failure/lifetime scenarios");
    return 0;
}
