/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Description:
 *     Configuration data for module 'scmi_power_domain'.
 */

#include <si0_cfgd_timer.h>
#include <mod_scmi_power_domain.h>
#include <fwk_module.h>
#include <fwk_module_idx.h>

/* Software acceptance deadline, not a physical core power-off deadline. */
static const struct mod_scmi_pd_config config = {
    .core_off_policy_timeout_us = 5000,
    .core_off_policy_timer_id =
        FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_TIMER, SI0_SI0_TIMER_ALARM_ELEMENT_IDX),
    .core_off_policy_alarm_id = FWK_ID_SUB_ELEMENT_INIT(FWK_MODULE_IDX_TIMER,
        SI0_SI0_TIMER_ALARM_ELEMENT_IDX, SI0_CFGD_SCMI_CORE_OFF_POLICY_ALARM_IDX),
};
struct fwk_module_config config_scmi_power_domain = { .data = &config };
