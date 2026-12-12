/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Description:
 *     Minimal configuration data for module 'telemetry'.
 */

#include "si0_cfgd_timer.h"

#include <mod_telemetry.h>

#include <fwk_element.h>
#include <fwk_id.h>
#include <fwk_macros.h>
#include <fwk_module.h>
#include <fwk_module_idx.h>

/*!
 * \brief Minimal interval table used to validate the rebased telemetry stack.
 *
 * The initial Apollo QVP enablement only exposes one discrete update interval so
 * the generic telemetry module can be built and configured before any
 * platform-specific source adapter is added back on top.
 */
static uint32_t telemetry_sampling_rates[] = { 1000U };

static const struct fwk_element telemetry_element_table[] = {
#if (APOLLO_QVP_PLATFORM_VARIANT == APOLLO_QVP_VARIANT_FVP)
    [0] = {
        .name = "TELEMETRY_CLIENT",
        .data = &((struct mod_telemetry_source_config){
            .drv_api_id = FWK_ID_API(
                FWK_MODULE_IDX_TELEMETRY_CLIENT,
                MOD_TELEMETRY_API_IDX_DRIVER_SUPPORT),
            .uses_blk_ts = false,
        }),
    },
    [1] = { 0 },
#else
    [0] = {
        0,
    },
#endif
};

const struct fwk_module_config config_telemetry = {
    .elements = FWK_MODULE_STATIC_ELEMENTS_PTR(telemetry_element_table),
    .data = &((struct mod_telemetry_config){
        /*
         * Reserve a timer alarm for the telemetry module even in this minimal
         * bring-up. The rebased generic telemetry module expects an alarm ID in
         * its configuration because periodic refresh is timer driven.
         */
        .alarm_id = FWK_ID_SUB_ELEMENT_INIT(
            FWK_MODULE_IDX_TIMER,
            SI0_SI0_TIMER_ALARM_ELEMENT_IDX,
            SI0_CFGD_TELEMETRY_ALARM_IDX),
        /* The minimal enablement only advertises a single supported rate. */
        .num_intervals = FWK_ARRAY_SIZE(telemetry_sampling_rates),
        .interval_format = MOD_TELEMETRY_UPDATE_INTERVALS_DISCRETE,
        .sampling_rates = telemetry_sampling_rates,
        .max_enabled_de_count = 16U,
    }),
};
