/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Description:
 *     Configuration data for module 'scmi_telemetry'.
 */

#include "si0_cfgd_scmi.h"

#include <mod_scmi_telemetry.h>

#include <fwk_align.h>
#include <fwk_assert.h>
#include <fwk_module.h>

#define SI0_TELEMETRY_SHMTI_ID   0U
#define SI0_TELEMETRY_SHMTI_SIZE 256U

/*!
 * \brief SHMTI backing store for protocol bring-up.
 *
 * This temporary buffer lets the SCMI telemetry protocol expose one
 * valid SHMTI region before Aspen-specific DE population and SMCF-backed data
 * flow are reintroduced.
 */
static alignas(uint64_t) uint8_t
    si0_telemetry_shmti_buffer[SI0_TELEMETRY_SHMTI_SIZE];

static_assert(
    (SI0_TELEMETRY_SHMTI_SIZE % sizeof(uint64_t)) == 0U,
    "Telemetry SHMTI size must be a multiple of 8 bytes");

/*!
 * \brief Global SHMTI list exposed to the generic SCMI telemetry module.
 */
static const struct mod_telemetry_shmti_info telemetry_shmti_list[] = {
    [0] = {
        .shmti_id = SI0_TELEMETRY_SHMTI_ID,
        .start_addr = (uintptr_t)si0_telemetry_shmti_buffer,
        .length = sizeof(si0_telemetry_shmti_buffer),
    },
};

/*!
 * \brief Agent-local SHMTI view used by the protocol for address reporting.
 *
 * Note: Right now, every agent sees the same SHMTI placeholder region.
 */
static const struct mod_scmi_telemetry_agent_shmti_config telemetry_shmtis[] = {
    [0] = {
        .shmti_id = SI0_TELEMETRY_SHMTI_ID,
        .start_addr = (uint64_t)(uintptr_t)si0_telemetry_shmti_buffer,
    },
};

/*!
 * \brief Empty device table used while no Aspen DE catalog is published yet.
 *
 * The protocol still requires a valid per-agent device table, so provide a
 * single invalid placeholder entry and report an active count of zero.
 */
static const struct mod_scmi_telemetry_device no_devices[] = {
    [0] = {
        .telemetry_source_id = FWK_ID_NONE_INIT,
        .permissions = MOD_SCMI_TELEMETRY_PERM_INVALID,
    },
};

/*!
 * \brief Per-agent protocol view for the minimal telemetry enablement.
 *
 * All current Aspen agents are wired to the same placeholder SHMTI region,
 * while the DE/device tables remain empty until a real telemetry source
 * adapter is introduced.
 */
static const struct mod_scmi_telemetry_agent telemetry_agent_table
    [SI0_SCMI_AGENT_IDX_COUNT] = {
        [0] = {
            .device_table = no_devices,
            .agent_device_count = 0U,
            .shmti_count = FWK_ARRAY_SIZE(telemetry_shmtis),
            .shmtis = telemetry_shmtis,
        },
        [SI0_SCMI_AGENT_IDX_RSE] = {
            .device_table = no_devices,
            .agent_device_count = 0U,
            .shmti_count = FWK_ARRAY_SIZE(telemetry_shmtis),
            .shmtis = telemetry_shmtis,
        },
        [SI0_SCMI_AGENT_IDX_PSCI] = {
            .device_table = no_devices,
            .agent_device_count = 0U,
            .shmti_count = FWK_ARRAY_SIZE(telemetry_shmtis),
            .shmtis = telemetry_shmtis,
        },
        [SI0_SCMI_AGENT_IDX_PFDI_MONITOR] = {
            .device_table = no_devices,
            .agent_device_count = 0U,
            .shmti_count = FWK_ARRAY_SIZE(telemetry_shmtis),
            .shmtis = telemetry_shmtis,
        },
        [SI0_SCMI_AGENT_IDX_OSPM] = {
            .device_table = no_devices,
            .agent_device_count = 0U,
            .shmti_count = FWK_ARRAY_SIZE(telemetry_shmtis),
            .shmtis = telemetry_shmtis,
        },
};

const struct fwk_module_config config_scmi_telemetry = {
    .data = &((struct mod_scmi_telemetry_config){
        .agent_table = telemetry_agent_table,
        .agent_count = SI0_SCMI_AGENT_IDX_COUNT,
        /*
         * Leave room for a small enabled-DE list even though no DEs are wired
         * yet. This keeps the protocol configuration structurally valid for
         * later incremental feature bring-up.
         * Note: Revisit this count once the real Aspen DE catalog is defined
         *  and the protocol's DE management APIs are exercised against it.
         */
        .max_enabled_de_count = 16U,
        .shmti_count = FWK_ARRAY_SIZE(telemetry_shmti_list),
        .shmti_list = telemetry_shmti_list,
        /* Note: Below are to be implemented alpha-spec features. */
        .single_sample_async_read_support = false,
        .continuous_update_notification_support = false,
        .event_group_sampling_config_support = false,
        .telemetry_reset_support = false,
        .fastchannel_support = false,
    }),
};
