/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef MOD_TELEMETRY_CLIENT_H
#define MOD_TELEMETRY_CLIENT_H

#include <platform_monitoring_sources.h>

#include <mod_smcf_service.h>
#include <mod_telemetry.h>

#include <fwk_id.h>

#include <stddef.h>
#include <stdint.h>

struct mod_telemetry_client_de_config;

/*! Metric callback used to process raw SMCF data before TDCF update. */
typedef int (*mod_telemetry_client_metric_callback)(
    const struct mod_smcf_service_source_sample *sample,
    struct mod_telemetry_de_data *de_data);

/*! Static configuration for one SCMI Telemetry Data Event. */
struct mod_telemetry_client_de_config {
    /*! Product-specific platform monitoring source identifier. */
    enum platform_monitoring_source_id plt_source_id;

    /*! Human-readable DE name. */
    const char *name;

    /*! Line timestamp rate in kHz. */
    uint32_t line_ts_rate_khz;

    /*! Callback that converts the raw SMCF sample into DE data. */
    mod_telemetry_client_metric_callback process_metric;
};

/*!
 * \brief Telemetry client module configuration.
 */
struct mod_telemetry_client_config {
    /*!
     * \brief API ID of the SMCF-backed source provider.
     */
    fwk_id_t source_api_id;

    /*! Static SCMI Telemetry Data Event descriptions. */
    const struct mod_telemetry_de_desc *de_desc_table;

    /*! Static per-DE SMCF source and metric configuration. */
    const struct mod_telemetry_client_de_config *de_config_table;

    /*! Number of entries in the DE tables. */
    uint32_t de_count;
};

#endif /* MOD_TELEMETRY_CLIENT_H */
