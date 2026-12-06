/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "telemetry_client_metrics.h"

#include <fwk_status.h>

#include <stddef.h>
#include <stdint.h>

/*!
 * \brief Calculate the maximum value in a source sample.
 */
int telemetry_client_metrics_sensor_max_value(
    const struct mod_smcf_service_source_sample *sample,
    struct mod_telemetry_de_data *de_data)
{
    const uint32_t *values;
    uint32_t max_value;
    size_t idx;
    size_t value_count;

    if ((sample == NULL) || (sample->payload == NULL) || (de_data == NULL) ||
        (de_data->data == NULL)) {
        return FWK_E_PARAM;
    }

    values = sample->payload;
    if ((sample->payload_size_bytes < sizeof(values[0])) ||
        (de_data->data_qword_count == 0U)) {
        return FWK_E_SIZE;
    }

    value_count = sample->payload_size_bytes / sizeof(values[0]);
    max_value = values[0];

    for (idx = 1; idx < value_count; idx++) {
        if (values[idx] > max_value) {
            max_value = values[idx];
        }
    }

    de_data->data[0] = max_value;

    return FWK_SUCCESS;
}

/*!
 * \brief Calculate the average value of a source sample.
 */
int telemetry_client_metrics_sensor_average_value(
    const struct mod_smcf_service_source_sample *sample,
    struct mod_telemetry_de_data *de_data)
{
    const uint32_t *values;
    uint64_t sum;
    size_t idx;
    size_t value_count;

    if ((sample == NULL) || (sample->payload == NULL) || (de_data == NULL) ||
        (de_data->data == NULL)) {
        return FWK_E_PARAM;
    }

    values = sample->payload;
    if ((sample->payload_size_bytes < sizeof(values[0])) ||
        (de_data->data_qword_count == 0U)) {
        return FWK_E_SIZE;
    }

    value_count = sample->payload_size_bytes / sizeof(values[0]);
    sum = 0;

    for (idx = 0; idx < value_count; idx++) {
        sum += values[idx];
    }

    de_data->data[0] = sum / value_count;

    return FWK_SUCCESS;
}
