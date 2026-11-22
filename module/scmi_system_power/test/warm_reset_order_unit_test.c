/* SPDX-License-Identifier: BSD-3-Clause */
#include <assert.h>
#include <stdio.h>
#include "../src/mod_scmi_system_power.c"

static int response;
static int agent_type(unsigned int agent, enum scmi_agent_type *type)
{
    *type = SCMI_AGENT_TYPE_PSCI;
    return FWK_SUCCESS;
}
static int respond(fwk_id_t service, const void *payload, size_t size)
{
    response = *(const int32_t *)payload;
    return FWK_SUCCESS;
}
static void busy_request(fwk_id_t service, uint32_t state)
{
    struct scmi_sys_power_state_set_a2p request = {
        .flags = STATE_SET_FLAGS_GRACEFUL_REQUEST, .system_state = state,
    };
    response = 0;
    /* No power-domain API is installed: any premature dispatch is a failure. */
    assert(scmi_sys_power_state_set_handler(service, (uint32_t *)&request) == FWK_SUCCESS);
    assert(response == SCMI_BUSY);
}
static unsigned int notifications;
static uint32_t last_state, last_flags;
static int agent_id(fwk_id_t service, unsigned int *agent)
{
    *agent = 1;
    return FWK_SUCCESS;
}
static void notify(fwk_id_t service, int protocol, int message,
                  const void *payload, size_t size)
{
    const struct scmi_sys_power_state_notifier *p = payload;
    assert(size == sizeof(*p));
    notifications++;
    last_state = p->system_state;
    last_flags = p->flags;
}
static int request_status = FWK_SUCCESS;
static unsigned int request_count = 1;
int fwk_notification_notify(struct fwk_event *event, unsigned int *count)
{
    assert(fwk_id_is_equal(event->id,
        FWK_ID_NOTIFICATION(FWK_MODULE_IDX_SCMI_SYSTEM_POWER,
            MOD_SCMI_SYS_POWER_NOTIFICATION_PRE_SHUTDOWN)));
    *count = request_count;
    return request_status;
}

int main(void)
{
    struct mod_scmi_system_power_config config = { 0 };
    const struct mod_scmi_from_protocol_api api = {
        .get_agent_id = agent_id, .get_agent_type = agent_type,
        .respond = respond, .notify = notify,
    };
    fwk_id_t subscriptions[] = { FWK_ID_NONE,
        FWK_ID_ELEMENT(FWK_MODULE_IDX_SCMI, 1) };
    fwk_id_t service = FWK_ID_ELEMENT(FWK_MODULE_IDX_SCMI, 0);
    struct fwk_event ready = {
        .id = FWK_ID_NOTIFICATION(FWK_MODULE_IDX_POWER_DOMAIN, 0),
        .source_id = FWK_ID_MODULE(FWK_MODULE_IDX_POWER_DOMAIN),
    };
    scmi_sys_power_ctx.config = &config;
    scmi_sys_power_ctx.scmi_api = &api;
    scmi_sys_power_ctx.agent_count = 2;
    scmi_sys_power_ctx.system_power_notifications = subscriptions;
    config.warm_reset_ready_id = ready.id;
    config.warm_reset_ready_source_id = ready.source_id;
    /* Warm command is acknowledged, but SRAM owner is not released yet. */
    scmi_sys_power_notify_or_defer(service, SCMI_SYSTEM_STATE_WARM_RESET, true);
    assert(notifications == 0);
    assert(scmi_sys_power_ctx.warm_notification_pending);
    busy_request(service, SCMI_SYSTEM_STATE_WARM_RESET);
    busy_request(service, SCMI_SYSTEM_STATE_SHUTDOWN);
    assert(scmi_sys_power_prepare_shutdown(service) == FWK_E_BUSY);
    /* An unrelated event must neither release RSE nor consume the request. */
    ready.source_id = FWK_ID_MODULE(FWK_MODULE_IDX_TIMER);
    assert(scmi_sys_power_process_notification(&ready, NULL) == FWK_E_PARAM);
    assert(notifications == 0 && scmi_sys_power_ctx.warm_notification_pending);
    ready.source_id = config.warm_reset_ready_source_id;
    assert(scmi_sys_power_process_notification(&ready, NULL) == FWK_SUCCESS);
    assert(notifications == 1 && last_state == SCMI_SYSTEM_STATE_WARM_RESET);
    assert(last_flags == 0 && !scmi_sys_power_ctx.warm_notification_pending);
    scmi_sys_power_process_notification(&ready, NULL);
    assert(notifications == 1); /* Duplicate completion cannot reload twice. */
    /* Each subsequent warm request has its own completion barrier. */
    scmi_sys_power_notify_or_defer(service, SCMI_SYSTEM_STATE_WARM_RESET, false);
    assert(notifications == 1);
    scmi_sys_power_process_notification(&ready, NULL);
    assert(notifications == 2 && last_flags == 1);
    /* Non-warm transitions and products without a barrier remain immediate. */
    scmi_sys_power_notify_or_defer(service, SCMI_SYSTEM_STATE_COLD_RESET, true);
    assert(notifications == 3 && last_state == SCMI_SYSTEM_STATE_COLD_RESET);
    config.warm_reset_ready_id = FWK_ID_NONE;
    scmi_sys_power_notify_or_defer(service, SCMI_SYSTEM_STATE_WARM_RESET, true);
    assert(notifications == 4);
    /* Shutdown is acknowledged only with an actual AP-OFF subscriber. */
    config.shutdown_ready_id = FWK_ID_NOTIFICATION(FWK_MODULE_IDX_POWER_DOMAIN, 1);
    config.shutdown_ready_source_id = FWK_ID_MODULE(FWK_MODULE_IDX_POWER_DOMAIN);
    request_count = 0;
    assert(scmi_sys_power_prepare_shutdown(service) == FWK_E_STATE);
    assert(!scmi_sys_power_ctx.shutdown_notification_pending);
    request_count = 1;
    request_status = FWK_E_NOMEM;
    assert(scmi_sys_power_prepare_shutdown(service) == FWK_E_NOMEM);
    request_status = FWK_SUCCESS;
    assert(scmi_sys_power_prepare_shutdown(service) == FWK_SUCCESS);
    assert(scmi_sys_power_ctx.shutdown_notification_pending);
    busy_request(service, SCMI_SYSTEM_STATE_WARM_RESET);
    busy_request(service, SCMI_SYSTEM_STATE_SHUTDOWN);
    assert(notifications == 4);
    assert(scmi_sys_power_prepare_shutdown(service) == FWK_E_BUSY);
    ready.id = config.shutdown_ready_id;
    ready.source_id = FWK_ID_MODULE(FWK_MODULE_IDX_TIMER);
    assert(scmi_sys_power_process_notification(&ready, NULL) == FWK_E_PARAM);
    assert(notifications == 4 && scmi_sys_power_ctx.shutdown_notification_pending);
    ready.source_id = config.shutdown_ready_source_id;
    assert(scmi_sys_power_process_notification(&ready, NULL) == FWK_SUCCESS);
    assert(notifications == 5 && last_state == SCMI_SYSTEM_STATE_SHUTDOWN);
    assert(last_flags == 1 && !scmi_sys_power_ctx.shutdown_notification_pending);
    scmi_sys_power_process_notification(&ready, NULL);
    assert(notifications == 5);
    puts("warm and shutdown notification ordering: 17 cases PASS");
    return 0;
}
