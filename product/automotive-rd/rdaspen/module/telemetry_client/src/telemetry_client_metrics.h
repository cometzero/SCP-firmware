/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef TELEMETRY_CLIENT_METRICS_H
#define TELEMETRY_CLIENT_METRICS_H

#include <mod_smcf_service.h>
#include <mod_telemetry.h>

int telemetry_client_metrics_sensor_max_value(
    const struct mod_smcf_service_source_sample *sample,
    struct mod_telemetry_de_data *de_data);

int telemetry_client_metrics_sensor_average_value(
    const struct mod_smcf_service_source_sample *sample,
    struct mod_telemetry_de_data *de_data);

#endif /* TELEMETRY_CLIENT_METRICS_H */
