/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "si0_cfgd_dvfs.h"
#include "si0_cfgd_scmi.h"
#include "si0_cfgd_timer.h"
#include "platform_core.h"
#include "si0_cfgd_power_domain.h"
#include "si_pd_layout.h"
#include "si0_cfgd_transport.h"
#include "si0_scmi_perf.h"

#include <internal/scmi_perf.h>
#include <si0_mmap.h>

#include <mod_scmi_perf.h>
#include <mod_transport.h>

#include <fwk_module.h>
#include <fwk_module_idx.h>

#include <stdint.h>

#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
#    define APOLLO_FVP_SCMI_PERF_DOMAIN_COUNT SCMI_PERF_QOS_DOMAIN_IDX_COUNT
#else
#    define APOLLO_FVP_SCMI_PERF_DOMAIN_COUNT DVFS_ELEMENT_IDX_COUNT
#endif

static const struct mod_scmi_perf_domain_config
    domains[APOLLO_FVP_SCMI_PERF_DOMAIN_COUNT] = {
        [DVFS_ELEMENT_IDX_CLUSTER0] = {
#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
            .qos_domain_id = FWK_ID_ELEMENT_INIT(
                FWK_MODULE_IDX_SCMI_PERF_QOS_DOMAIN,
                SCMI_PERF_QOS_DOMAIN_IDX_CLUSTER0),
#endif
#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
         .fch_config = (struct scmi_perf_fch_config[]) {
            [MOD_SCMI_PERF_FAST_CHANNEL_LEVEL_SET] =
                FCH_INIT(SI0_CFGD_MOD_TRANSPORT_EIDX_SCMI_PERF_FCH_CLUSTER0_LEVEL_SET),
            [MOD_SCMI_PERF_FAST_CHANNEL_LIMIT_SET] =
                FCH_INIT(SI0_CFGD_MOD_TRANSPORT_EIDX_SCMI_PERF_FCH_CLUSTER0_LIMIT_SET),
            [MOD_SCMI_PERF_FAST_CHANNEL_LEVEL_GET] =
                FCH_INIT(SI0_CFGD_MOD_TRANSPORT_EIDX_SCMI_PERF_FCH_CLUSTER0_LEVEL_GET),
            [MOD_SCMI_PERF_FAST_CHANNEL_LIMIT_GET] =
                FCH_INIT(SI0_CFGD_MOD_TRANSPORT_EIDX_SCMI_PERF_FCH_CLUSTER0_LIMIT_GET),
        },
        .supports_fast_channels = true,
#endif
        },
        [DVFS_ELEMENT_IDX_CLUSTER1] = {
#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
            .qos_domain_id = FWK_ID_ELEMENT_INIT(
                FWK_MODULE_IDX_SCMI_PERF_QOS_DOMAIN,
                SCMI_PERF_QOS_DOMAIN_IDX_CLUSTER1),
#endif
#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
         .fch_config = (struct scmi_perf_fch_config[]) {
            [MOD_SCMI_PERF_FAST_CHANNEL_LEVEL_SET] =
                FCH_INIT(SI0_CFGD_MOD_TRANSPORT_EIDX_SCMI_PERF_FCH_CLUSTER1_LEVEL_SET),
            [MOD_SCMI_PERF_FAST_CHANNEL_LIMIT_SET] =
                FCH_INIT(SI0_CFGD_MOD_TRANSPORT_EIDX_SCMI_PERF_FCH_CLUSTER1_LIMIT_SET),
            [MOD_SCMI_PERF_FAST_CHANNEL_LEVEL_GET] =
                FCH_INIT(SI0_CFGD_MOD_TRANSPORT_EIDX_SCMI_PERF_FCH_CLUSTER1_LEVEL_GET),
            [MOD_SCMI_PERF_FAST_CHANNEL_LIMIT_GET] =
                FCH_INIT(SI0_CFGD_MOD_TRANSPORT_EIDX_SCMI_PERF_FCH_CLUSTER1_LIMIT_GET),
         },
         .supports_fast_channels = true,
#endif
        },
        [DVFS_ELEMENT_IDX_CLUSTER2] = {
#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
            .qos_domain_id = FWK_ID_ELEMENT_INIT(
                FWK_MODULE_IDX_SCMI_PERF_QOS_DOMAIN,
                SCMI_PERF_QOS_DOMAIN_IDX_CLUSTER2),
#endif
#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
         .fch_config = (struct scmi_perf_fch_config[]) {
            [MOD_SCMI_PERF_FAST_CHANNEL_LEVEL_SET] =
                FCH_INIT(SI0_CFGD_MOD_TRANSPORT_EIDX_SCMI_PERF_FCH_CLUSTER2_LEVEL_SET),
            [MOD_SCMI_PERF_FAST_CHANNEL_LIMIT_SET] =
                FCH_INIT(SI0_CFGD_MOD_TRANSPORT_EIDX_SCMI_PERF_FCH_CLUSTER2_LIMIT_SET),
            [MOD_SCMI_PERF_FAST_CHANNEL_LEVEL_GET] =
                FCH_INIT(SI0_CFGD_MOD_TRANSPORT_EIDX_SCMI_PERF_FCH_CLUSTER2_LEVEL_GET),
            [MOD_SCMI_PERF_FAST_CHANNEL_LIMIT_GET] =
                FCH_INIT(SI0_CFGD_MOD_TRANSPORT_EIDX_SCMI_PERF_FCH_CLUSTER2_LIMIT_GET),
         },
         .supports_fast_channels = true,
#endif
        },
        [DVFS_ELEMENT_IDX_CLUSTER3] = {
#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
            .qos_domain_id = FWK_ID_ELEMENT_INIT(
                FWK_MODULE_IDX_SCMI_PERF_QOS_DOMAIN,
                SCMI_PERF_QOS_DOMAIN_IDX_CLUSTER3),
#endif
#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
         .fch_config = (struct scmi_perf_fch_config[]) {
            [MOD_SCMI_PERF_FAST_CHANNEL_LEVEL_SET] =
                FCH_INIT(SI0_CFGD_MOD_TRANSPORT_EIDX_SCMI_PERF_FCH_CLUSTER3_LEVEL_SET),
            [MOD_SCMI_PERF_FAST_CHANNEL_LIMIT_SET] =
                FCH_INIT(SI0_CFGD_MOD_TRANSPORT_EIDX_SCMI_PERF_FCH_CLUSTER3_LIMIT_SET),
            [MOD_SCMI_PERF_FAST_CHANNEL_LEVEL_GET] =
                FCH_INIT(SI0_CFGD_MOD_TRANSPORT_EIDX_SCMI_PERF_FCH_CLUSTER3_LEVEL_GET),
            [MOD_SCMI_PERF_FAST_CHANNEL_LIMIT_GET] =
                FCH_INIT(SI0_CFGD_MOD_TRANSPORT_EIDX_SCMI_PERF_FCH_CLUSTER3_LIMIT_GET),
         },
         .supports_fast_channels = true,
#endif
        },
#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
        [SCMI_PERF_QOS_DOMAIN_IDX_CPU_SUBSYSTEM] = {
            .qos_domain_id = FWK_ID_ELEMENT_INIT(
                FWK_MODULE_IDX_SCMI_PERF_QOS_DOMAIN,
                SCMI_PERF_QOS_DOMAIN_IDX_CPU_SUBSYSTEM),
        },
#endif
    };

#if APOLLO_FVP_TEST_SUSPEND_WAKE_US > 0
static fwk_id_t fast_channel_power_domain_id(void)
{
    return FWK_ID_ELEMENT(
        FWK_MODULE_IDX_POWER_DOMAIN,
        platform_get_systop_pd_element_idx());
}
#endif

const struct fwk_module_config config_scmi_perf = {
    .data = &((struct mod_scmi_perf_config){
        .domains = &domains,
        .perf_doms_count = FWK_ARRAY_SIZE(domains),
#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
        .qos_agent_id = SI0_SCMI_AGENT_IDX_OSPM,
#    ifdef BUILD_HAS_SCMI_NOTIFICATIONS
        .qos_notification_retry_alarm_id = FWK_ID_SUB_ELEMENT_INIT(
            FWK_MODULE_IDX_TIMER,
            SI0_SI0_TIMER_ALARM_ELEMENT_IDX,
            SI0_CFGD_SCMI_PERF_QOS_NOTIFICATION_RETRY_ALARM_IDX),
        /* Product policy: retry mailbox backpressure after one millisecond. */
        .qos_notification_retry_period_us = 1000U,
#    endif
#endif
#if APOLLO_FVP_TEST_SUSPEND_WAKE_US > 0
        .fast_channel_power_domain_id = fast_channel_power_domain_id,
        /* Content retention does not permit accessing SRAM while SYS0 is OFF. */
        .fast_channel_memory_retained = APOLLO_FVP_AP_SRAM_RETAINED,
#endif
#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
        .fast_channels_rate_limit = APOLLO_FVP_FCH_RATE,
#endif
    }),
};
