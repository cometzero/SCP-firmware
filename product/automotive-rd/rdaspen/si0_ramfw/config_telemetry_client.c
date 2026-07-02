/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "telemetry_client_metrics.h"

#include <internal/scmi_telemetry.h>
#include <platform_monitoring_sources.h>
#include <si0_smcf.h>

#include <mod_smcf_service.h>
#include <mod_telemetry_client.h>

#include <fwk_id.h>
#include <fwk_macros.h>
#include <fwk_module.h>

#include <stdbool.h>
#include <stdint.h>

enum si0_telemetry_client_de_idx {
    SI0_TELEMETRY_CLIENT_DE_IDX_SENSOR_MAX_VALUE,
    SI0_TELEMETRY_CLIENT_DE_IDX_SENSOR_AVERAGE_VALUE,
    SI0_TELEMETRY_CLIENT_DE_IDX_COUNT,
};

#define SI0_TELEMETRY_CLIENT_METRIC_DATA_SIZE sizeof(uint64_t)

/* SMCF timestamps returned by fwk_time_current() are in nanoseconds. */
#define SI0_TELEMETRY_CLIENT_LINE_TS_RATE_KHZ UINT32_C(1000000)

#define SI0_SCMI_TELEMETRY_UNIT_VOLTS          5U
#define SI0_SCMI_TELEMETRY_UNIT_HERTZ          20U
#define SI0_SCMI_TELEMETRY_DE_TYPE_UNSPECIFIED UINT32_C(0x0)
#define SI0_SCMI_TELEMETRY_DE_TYPE_AVERAGING   UINT32_C(0x6)
#define SI0_SCMI_TELEMETRY_COMPONENT_TYPE_CPU  UINT32_C(0x1)
#define SI0_SCMI_TELEMETRY_GROUP_ID_NONE       UINT32_C(0xFFFFFFFF)

#define SI0_TELEMETRY_CLIENT_SENSOR_AVG_DE_INSTANCE_ID UINT32_C(0x1)

static const struct mod_telemetry_de_desc telemetry_client_de_desc_table[] = {
    [SI0_TELEMETRY_CLIENT_DE_IDX_SENSOR_MAX_VALUE] = {
        .de_id = SI0_TELEMETRY_CLIENT_DE_IDX_SENSOR_MAX_VALUE,
        .group_id = SI0_SCMI_TELEMETRY_GROUP_ID_NONE,
        .de_data_size = SI0_TELEMETRY_CLIENT_METRIC_DATA_SIZE,
        .attributes = {
            SCMI_TELEMETRY_DE_ATTR_1(
                1,
                0,
                SI0_SCMI_TELEMETRY_DE_TYPE_UNSPECIFIED,
                0,
                0,
                SI0_SCMI_TELEMETRY_UNIT_VOLTS,
                1),
            SCMI_TELEMETRY_DE_ATTR_2(
                0,
                0,
                SI0_SCMI_TELEMETRY_COMPONENT_TYPE_CPU),
            0,
        },
    },
    [SI0_TELEMETRY_CLIENT_DE_IDX_SENSOR_AVERAGE_VALUE] = {
        .de_id = SI0_TELEMETRY_CLIENT_DE_IDX_SENSOR_AVERAGE_VALUE,
        .group_id = SI0_SCMI_TELEMETRY_GROUP_ID_NONE,
        .de_data_size = SI0_TELEMETRY_CLIENT_METRIC_DATA_SIZE,
        .attributes = {
            SCMI_TELEMETRY_DE_ATTR_1(
                1,
                0,
                SI0_SCMI_TELEMETRY_DE_TYPE_AVERAGING,
                0,
                0,
                SI0_SCMI_TELEMETRY_UNIT_HERTZ,
                1),
            SCMI_TELEMETRY_DE_ATTR_2(
                SI0_TELEMETRY_CLIENT_SENSOR_AVG_DE_INSTANCE_ID,
                0,
                SI0_SCMI_TELEMETRY_COMPONENT_TYPE_CPU),
            0,
        },
    },
};

static const struct mod_telemetry_client_de_config
    telemetry_client_de_config_table[] = {
    [SI0_TELEMETRY_CLIENT_DE_IDX_SENSOR_MAX_VALUE] = {
        .plt_source_id = PLATFORM_MONITORING_SOURCE_SMD_SENSOR,
        .name = "sensor_max",
        .line_ts_rate_khz = SI0_TELEMETRY_CLIENT_LINE_TS_RATE_KHZ,
        .process_metric = telemetry_client_metrics_sensor_max_value,
    },
    [SI0_TELEMETRY_CLIENT_DE_IDX_SENSOR_AVERAGE_VALUE] = {
        .plt_source_id = PLATFORM_MONITORING_SOURCE_SMD_SENSOR,
        .name = "sensor_avg",
        .line_ts_rate_khz = SI0_TELEMETRY_CLIENT_LINE_TS_RATE_KHZ,
        .process_metric = telemetry_client_metrics_sensor_average_value,
    },
};

static_assert(
    FWK_ARRAY_SIZE(telemetry_client_de_desc_table) ==
        FWK_ARRAY_SIZE(telemetry_client_de_config_table),
    "Telemetry client DE table sizes not consistent");

const struct fwk_module_config config_telemetry_client = {
    .data = &((struct mod_telemetry_client_config){
        .source_api_id = FWK_ID_API(
            FWK_MODULE_IDX_SMCF_SERVICE,
            MOD_SMCF_SERVICE_API_IDX_SOURCE),
        .de_desc_table = telemetry_client_de_desc_table,
        .de_config_table = telemetry_client_de_config_table,
        .de_count = FWK_ARRAY_SIZE(telemetry_client_de_desc_table),
    }),
};
