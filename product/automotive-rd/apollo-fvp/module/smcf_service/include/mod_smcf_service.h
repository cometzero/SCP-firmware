/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Description:
 *     SMCF Service Support
 */

#ifndef MOD_SMCF_SERVICE_H
#define MOD_SMCF_SERVICE_H

#include <platform_monitoring_sources.h>

#include <fwk_id.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MOD_SMCF_SERVICE_SENSOR_VALUE_SIZE      sizeof(uint32_t)
#define MOD_SMCF_SERVICE_AMU_COUNTER_VALUE_SIZE sizeof(uint64_t)

/*!
 * \brief Indices of the interfaces exposed by the module.
 */
enum mod_smcf_service_api_idx {
    MOD_SMCF_SERVICE_API_IDX_CONTROL, /* Sampling control API. */
    MOD_SMCF_SERVICE_API_IDX_SOURCE, /* Source API for service consumers. */
#ifdef BUILD_HAS_DEBUGGER
    MOD_SMCF_SERVICE_API_IDX_DEBUG, /* Debug API for test/debug flows. */
#endif /* BUILD_HAS_DEBUGGER */
    MOD_SMCF_SERVICE_API_COUNT, /* Number of exposed APIs. */
};

/*!
 * \brief Supported monitor-backed source types.
 */
enum mod_smcf_service_source_type_idx {
    MOD_SMCF_SERVICE_SOURCE_TYPE_IDX_AMU, /* AMU-backed source. */
    MOD_SMCF_SERVICE_SOURCE_TYPE_IDX_SENSOR, /* Sensor-backed source. */
    MOD_SMCF_SERVICE_SOURCE_TYPE_COUNT, /* Number of source types. */
};

/*!
 *  \brief Control API
 */
struct mod_smcf_service_control_api {
    /*! Start sampling on all configured MGIs. */
    int (*start_sampling_all_mgis)(void);

    /*! Stop sampling on all configured MGIs. */
    int (*stop_sampling_all_mgis)(void);
};

#ifdef BUILD_HAS_DEBUGGER
/*!
 *  \brief Debug API
 */
struct mod_smcf_service_debug_api {
    /*!
     * Toggle sample printing for integration-test, unit-test, and debug flows.
     */
    int (*toggle_print)(void);
};
#endif /* BUILD_HAS_DEBUGGER */

/*!
 * \brief Source description exported by the service.
 *
 * \details A source is the service-facing abstraction used by generic
 *      consumers. It identifies a single cached measurement stream derived
 *      from one MGI/MLI combination.
 */
struct mod_smcf_service_source_desc {
    /*! Product-specific platform monitoring source identifier. */
    enum platform_monitoring_source_id plt_source_id;

    /*! Human-readable source name from product configuration. */
    const char *name;

    /*! Source type used to select the correct low-level reader. */
    enum mod_smcf_service_source_type_idx type;

    /*! Backing SMCF monitor-group identifier. */
    fwk_id_t smcf_mgi_id;

    /*! Backing SMCF monitor identifier. */
    fwk_id_t smcf_mli_id;

    /*! Source payload size in bytes. */
    size_t payload_size_bytes;

    /*!
     * \brief Whether the source can provide a meaningful timestamp.
     *
     * \details For the current implementation this reflects service-level
     *      timestamping performed when samples are cached.
     */
    bool supports_timestamp;
};

/*!
 * \brief Cached source sample.
 */
struct mod_smcf_service_source_sample {
    /*! Caller-owned buffer receiving the cached payload. */
    void *payload;

    /*! Input buffer size. Updated with the copied payload size on success. */
    size_t payload_size_bytes;

    /*! Timestamp associated with the cached payload. */
    uint64_t timestamp;

    /*! Sequence value associated with the cached payload. */
    uint32_t sequence;

    /*! Whether the cached payload is valid. */
    bool valid;

    /*! Whether the backing MGI is currently being sampled. */
    bool enabled;

    /*! Whether timestamps should be considered valid for this source. */
    bool timestamp_enabled;
};

/*!
 * \brief Source-oriented API exposed by the service.
 *
 * \details This API is used by consumers to build those abstractions on
 *      top of the source catalog and cached samples returned here.
 */
struct mod_smcf_service_source_api {
    /*! Return the total number of sources exported by the service. */
    int (*get_source_count)(uint32_t *count);

    /*! Copy the descriptor for a platform source ID. */
    int (*get_source_desc)(
        enum platform_monitoring_source_id plt_source_id,
        struct mod_smcf_service_source_desc *desc);

    /*! Copy the cached sample and runtime status for a platform source ID. */
    int (*get_source_sample)(
        enum platform_monitoring_source_id plt_source_id,
        struct mod_smcf_service_source_sample *sample);
};

/*!
 * \brief Element configuration for one SMCF monitor group.
 */
struct mod_smcf_service_mgi_conf {
    /*! Element ID in the SMCF module. */
    fwk_id_t smcf_mgi_id;

    /*! Array of per-MLI source descriptions for this MGI. */
    struct mod_smcf_service_mli_conf *mlis;
};

/*!
 * \brief Configuration for one SMCF monitor within an MGI.
 */
struct mod_smcf_service_mli_conf {
    /*! Product-specific platform monitoring source identifier. */
    enum platform_monitoring_source_id plt_source_id;

    /*! Source type read through the corresponding low-level driver. */
    enum mod_smcf_service_source_type_idx type;

    /*! Human-readable source name exported by the service. */
    const char *name;

    /*! Payload size exposed for this source. */
    size_t payload_size_bytes;

    /*! Whether cached timestamps should be exposed for this source. */
    bool supports_timestamp;
};

#endif /* MOD_SMCF_SERVICE_H */
