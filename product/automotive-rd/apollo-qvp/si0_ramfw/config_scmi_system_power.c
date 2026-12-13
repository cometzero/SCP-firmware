/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Description:
 *     Configuration data for module 'scmi_system_power'.
 */

#include "si0_cfgd_timer.h"
#include "si0_cfgd_scmi.h"
#include <mod_si0_platform.h>

#include <internal/scmi_system_power.h>

#include <mod_scmi_system_power.h>
#include <mod_si0_platform.h>
#include <mod_system_power.h>

#include <fwk_id.h>
#include <fwk_log.h>
#include <fwk_module.h>
#include <fwk_module_idx.h>
#include <fwk_status.h>

const struct fwk_module_config config_scmi_system_power = {
    .data = &((struct mod_scmi_system_power_config){
        .system_view = MOD_SCMI_SYSTEM_VIEW_FULL,
        .system_suspend_state = MOD_PD_STATE_OFF,
        /* SYSTOP is ON-only and there is no system wake IRQ. */
        .disable_system_suspend = true,
#ifdef BUILD_HAS_SCMI_NOTIFICATIONS
        .alarm_id = FWK_ID_SUB_ELEMENT_INIT(
            FWK_MODULE_IDX_TIMER,
            SI0_SI0_TIMER_ALARM_ELEMENT_IDX,
            SI0_CFGD_SCMI_NOTIFICATION_ALARM_IDX),
        .graceful_timeout = 1000000, /* us */
#endif
    }),
};

int scmi_sys_power_state_set_policy(
    enum mod_scmi_sys_power_policy_status *policy_status,
    const uint32_t *state,
    fwk_id_t service_id,
    bool graceful)
{
    int status;

    if (!graceful && (*state == SCMI_SYSTEM_STATE_WARM_RESET)) {
        status = si0_platform_schedule_ras_recovery();
        if (status != FWK_SUCCESS) {
            return status;
        }

        *policy_status = MOD_SCMI_SYS_POWER_MESSAGE_HANDLED;
        return FWK_SUCCESS;
    }

    /* An explicitly armed vMCU shutdown retains SYSTOP and SI/RSE. Only the
     * secure PSCI service may complete that handshake after Linux shutdown. */
    if (*state == SCMI_SYSTEM_STATE_SHUTDOWN &&
        fwk_id_is_equal(service_id,
            FWK_ID_ELEMENT(FWK_MODULE_IDX_SCMI, SI0_CFGD_MOD_SCMI_EIDX_PSCI))) {
        status = si0_vmcu_accept_shutdown();
        if (status == FWK_SUCCESS) {
            *policy_status = MOD_SCMI_SYS_POWER_MESSAGE_HANDLED;
            return FWK_SUCCESS;
        }
        if (status != FWK_E_STATE)
            return status;
    }
    if (graceful && (*state != SCMI_SYSTEM_STATE_WARM_RESET)) {
        *policy_status = MOD_SCMI_SYS_POWER_SKIP_MESSAGE_HANDLER;
    } else {
        *policy_status = MOD_SCMI_SYS_POWER_EXECUTE_MESSAGE_HANDLER;
    }
#ifdef BUILD_HAS_SCMI_NOTIFICATIONS
    FWK_LOG_INFO(
        "[SI0 PLATFORM][SCMI] Performing power state notification request");
#endif
    return FWK_SUCCESS;
}
