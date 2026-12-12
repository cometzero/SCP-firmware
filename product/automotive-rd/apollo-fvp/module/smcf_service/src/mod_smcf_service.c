/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "platform_monitoring_sources.h"
#include "si0_smcf.h"

#include <si0_cfgd_power_domain.h>

#include <mod_amu_smcf_drv.h>
#include <mod_power_domain.h>
#include <mod_sensor_smcf_drv.h>
#include <mod_smcf.h>
#include <mod_smcf_platform.h>
#include <mod_smcf_service.h>

#include <interface_amu.h>

#include <fwk_core.h>
#include <fwk_id.h>
#include <fwk_log.h>
#include <fwk_mm.h>
#include <fwk_module.h>
#ifdef BUILD_HAS_NOTIFICATION
#    include <fwk_notification.h>
#endif /* BUILD_HAS_NOTIFICATION */
#include <fwk_status.h>
#include <fwk_string.h>
#include <fwk_time.h>

#include <stdbool.h>

#define MOD_NAME "[SMCF_SERVICE] "

/*!
 * \brief Maximum payload size for a single Apollo FVP source cache entry.
 *
 * \details Apollo FVP currently exposes one sensor source with 12 x 32-bit values
 *      and four AMU sources with 12 x 64-bit counters. A 96-byte cache entry
 *      covers both cases and keeps the service-side storage layout simple.
 */
#define SMCF_SERVICE_SENSOR_PAYLOAD_BYTES \
    (NUM_OF_SENSOR_VALUES * MOD_SMCF_SERVICE_SENSOR_VALUE_SIZE)
#define SMCF_SERVICE_AMU_PAYLOAD_BYTES \
    (NUM_OF_AMU_COUNTERS * MOD_SMCF_SERVICE_AMU_COUNTER_VALUE_SIZE)
#define SMCF_SERVICE_SOURCE_PAYLOAD_BYTES \
    ((SMCF_SERVICE_SENSOR_PAYLOAD_BYTES > SMCF_SERVICE_AMU_PAYLOAD_BYTES) ? \
         SMCF_SERVICE_SENSOR_PAYLOAD_BYTES : \
         SMCF_SERVICE_AMU_PAYLOAD_BYTES)

#ifdef BUILD_HAS_DEBUGGER
static bool print_is_on_flag;
#endif /* BUILD_HAS_DEBUGGER */

#ifdef BUILD_HAS_NOTIFICATION
static fwk_id_t pd_transition_notification_id = FWK_ID_NOTIFICATION_INIT(
    FWK_MODULE_IDX_POWER_DOMAIN,
    MOD_PD_NOTIFICATION_IDX_POWER_STATE_TRANSITION);
#endif /* BUILD_HAS_NOTIFICATION */

/*!
 * \brief Runtime cache for one source exported by the service.
 *
 * \details This cache is intentionally source-centric. It remembers the latest
 *      value associated with one MGI/MLI pair, but it does not contain
 *      client-specific identifiers, shared-memory offsets, or payload formats.
 */
struct smcf_service_source_cache {
    bool enabled;
    bool valid;
    uint32_t sequence;
    uint64_t timestamp;
    uint8_t payload[SMCF_SERVICE_SOURCE_PAYLOAD_BYTES];
};

/*!
 * \brief One entry in the service-owned source catalog.
 */
struct smcf_service_source_catalog_entry {
    /*! Descriptor copied to callers through the source API. */
    struct mod_smcf_service_source_desc desc;
    /*! Runtime cache holding the latest sample for this source. */
    struct smcf_service_source_cache cache;
};

/* Module context */
struct si0_smcf_service_ctx {
    size_t mgi_count;
    uint32_t source_count;
    struct smcf_data_api *platform_sampling_api;
    struct amu_api *amu_data_api;
    struct mod_sensor_smcf_drv_multiple_samples_api *sensor_data_api;
    const struct mod_smcf_service_mgi_conf **mgi_conf;
    struct smcf_service_source_catalog_entry *source_catalog;
} ctx;

static int smcf_service_validate_source_payload_size(
    enum mod_smcf_service_source_type_idx type,
    size_t payload_size_bytes)
{
    switch (type) {
    case MOD_SMCF_SERVICE_SOURCE_TYPE_IDX_AMU:
        return (payload_size_bytes == SMCF_SERVICE_AMU_PAYLOAD_BYTES) ?
            FWK_SUCCESS :
            FWK_E_PARAM;

    case MOD_SMCF_SERVICE_SOURCE_TYPE_IDX_SENSOR:
        return (payload_size_bytes == SMCF_SERVICE_SENSOR_PAYLOAD_BYTES) ?
            FWK_SUCCESS :
            FWK_E_PARAM;

    default:
        return FWK_E_PARAM;
    }
}

static bool smcf_service_source_matches_mgi(
    const struct smcf_service_source_catalog_entry *source,
    size_t mgi_idx)
{
    fwk_id_t smcf_mgi_id = FWK_ID_ELEMENT(FWK_MODULE_IDX_SMCF, mgi_idx);

    return source->desc.smcf_mgi_id.value == smcf_mgi_id.value;
}

static bool smcf_service_source_matches_mli(
    const struct smcf_service_source_catalog_entry *source,
    size_t mgi_idx,
    size_t mli_idx)
{
    fwk_id_t smcf_mli_id =
        FWK_ID_SUB_ELEMENT(FWK_MODULE_IDX_SMCF, mgi_idx, mli_idx);

    return source->desc.smcf_mli_id.value == smcf_mli_id.value;
}

/*!
 * \brief Return whether a configured platform source ID is in range.
 */
static bool smcf_service_plt_source_id_is_in_range(
    enum platform_monitoring_source_id plt_source_id)
{
    return plt_source_id < PLATFORM_MONITORING_SOURCE_COUNT;
}

/*!
 * \brief Return whether a platform source ID already exists in the catalog.
 */
static bool smcf_service_plt_source_id_is_duplicate(
    enum platform_monitoring_source_id plt_source_id,
    uint32_t source_count)
{
    uint32_t idx;

    for (idx = 0; idx < source_count; idx++) {
        if (ctx.source_catalog[idx].desc.plt_source_id == plt_source_id) {
            return true;
        }
    }

    return false;
}

/*!
 * \brief Translate a platform source ID into the private source catalog index.
 */
static int smcf_service_find_source_catalog_idx_by_plt_source_id(
    enum platform_monitoring_source_id plt_source_id,
    uint32_t *source_catalog_idx)
{
    uint32_t idx;

    if (source_catalog_idx == NULL) {
        return FWK_E_PARAM;
    }

    if (!smcf_service_plt_source_id_is_in_range(plt_source_id)) {
        return FWK_E_RANGE;
    }

    for (idx = 0; idx < ctx.source_count; idx++) {
        if (ctx.source_catalog[idx].desc.plt_source_id == plt_source_id) {
            *source_catalog_idx = idx;
            return FWK_SUCCESS;
        }
    }

    return FWK_E_RANGE;
}

/*!
 * \brief Translate an MGI/MLI pair into the private source catalog index.
 */
static int smcf_service_find_source_catalog_idx_by_mgi_mli(
    size_t mgi_idx,
    size_t mli_idx,
    uint32_t *source_catalog_idx)
{
    uint32_t idx;

    if (source_catalog_idx == NULL) {
        return FWK_E_PARAM;
    }

    for (idx = 0; idx < ctx.source_count; idx++) {
        const struct smcf_service_source_catalog_entry *source =
            &ctx.source_catalog[idx];

        if (smcf_service_source_matches_mgi(source, mgi_idx) &&
            smcf_service_source_matches_mli(source, mgi_idx, mli_idx)) {
            *source_catalog_idx = idx;
            return FWK_SUCCESS;
        }
    }

    return FWK_E_RANGE;
}

/*!
 * \brief Update source runtime state for all sources belonging to one MGI.
 *
 * \details The public source API is intentionally read-oriented. The service
 *      still tracks whether a source is actively being sampled so callers can
 *      observe meaningful runtime status without taking control of the service.
 */
static void smcf_service_set_mgi_source_state(size_t mgi_idx, bool enabled)
{
    uint32_t source_catalog_idx;

    for (source_catalog_idx = 0; source_catalog_idx < ctx.source_count;
         source_catalog_idx++) {
        struct smcf_service_source_catalog_entry *source =
            &ctx.source_catalog[source_catalog_idx];

        if (!smcf_service_source_matches_mgi(source, mgi_idx)) {
            continue;
        }

        source->cache.enabled = enabled;

        if (!enabled) {
            source->cache.valid = false;
            source->cache.timestamp = 0;
            source->cache.sequence = 0;
            fwk_str_memset(
                source->cache.payload, 0, source->desc.payload_size_bytes);
        }
    }
}

/*!
 * \brief Build the immutable source catalog from the Apollo FVP product config.
 *
 * \details Consumers use the resulting flat source catalog as the
 *      service-facing inventory. This helper constructs that catalog once
 *      after all element configuration has been registered.
 */
static int smcf_service_build_source_catalog(void)
{
    uint32_t source_catalog_idx;
    size_t mgi_idx;
    size_t mli_count;
    int status;

    ctx.source_count = 0;

    /* Count all configured MLI streams under all platform MGIs. */
    for (mgi_idx = 0; mgi_idx < ctx.mgi_count; mgi_idx++) {
        status = fwk_module_get_sub_element_count(
            ctx.mgi_conf[mgi_idx]->smcf_mgi_id, &mli_count);
        if (status != FWK_SUCCESS) {
            return status;
        }

        ctx.source_count += (uint32_t)mli_count;
    }

    if (ctx.source_count == 0) {
        return FWK_SUCCESS;
    }

    ctx.source_catalog = fwk_mm_calloc(
        ctx.source_count, sizeof(struct smcf_service_source_catalog_entry));
    if (ctx.source_catalog == NULL) {
        return FWK_E_NOMEM;
    }

    /*
     * Validate each MLI configuration and populate the matching catalog entry.
     * The source_catalog_idx table position is private to this service; clients
     * use the product-specific plt_source_id stored in the descriptor.
     */
    source_catalog_idx = 0;
    for (mgi_idx = 0; mgi_idx < ctx.mgi_count; mgi_idx++) {
        size_t mli_idx;

        status = fwk_module_get_sub_element_count(
            ctx.mgi_conf[mgi_idx]->smcf_mgi_id, &mli_count);
        if (status != FWK_SUCCESS) {
            return status;
        }

        if ((mli_count != 0) && (ctx.mgi_conf[mgi_idx]->mlis == NULL)) {
            FWK_LOG_ERR(MOD_NAME "Missing MLI configuration");
            return FWK_E_PARAM;
        }

        for (mli_idx = 0; mli_idx < mli_count;
             mli_idx++, source_catalog_idx++) {
            const struct mod_smcf_service_mli_conf *mli_cfg =
                &ctx.mgi_conf[mgi_idx]->mlis[mli_idx];
            struct smcf_service_source_catalog_entry *source =
                &ctx.source_catalog[source_catalog_idx];

            /* Validate the configured source properties before copying them
             * into the catalog descriptor.
             */
            if (mli_cfg->type >= MOD_SMCF_SERVICE_SOURCE_TYPE_COUNT) {
                FWK_LOG_ERR(MOD_NAME "Configured source type is invalid");
                return FWK_E_PARAM;
            }

            status = smcf_service_validate_source_payload_size(
                mli_cfg->type, mli_cfg->payload_size_bytes);
            if (status != FWK_SUCCESS) {
                FWK_LOG_ERR(
                    MOD_NAME "Configured source payload size is invalid");
                return status;
            }

            if (!smcf_service_plt_source_id_is_in_range(
                    mli_cfg->plt_source_id)) {
                FWK_LOG_ERR(
                    MOD_NAME "Configured platform source ID is invalid");
                return FWK_E_PARAM;
            }

            if (smcf_service_plt_source_id_is_duplicate(
                    mli_cfg->plt_source_id, source_catalog_idx)) {
                FWK_LOG_ERR(
                    MOD_NAME "Configured platform source ID is duplicated");
                return FWK_E_PARAM;
            }

            source->desc.plt_source_id = mli_cfg->plt_source_id;
            source->desc.name = (mli_cfg->name != NULL) ?
                mli_cfg->name :
                fwk_module_get_element_name(ctx.mgi_conf[mgi_idx]->smcf_mgi_id);
            source->desc.type = mli_cfg->type;

            /*
             * Keep the SMCF MGI/MLI IDs in the descriptor so refresh code can
             * reach the backing source without exposing the SMCF topology as
             * the public client identifier.
             */
            source->desc.smcf_mgi_id = ctx.mgi_conf[mgi_idx]->smcf_mgi_id;
            source->desc.smcf_mli_id =
                FWK_ID_SUB_ELEMENT(FWK_MODULE_IDX_SMCF, mgi_idx, mli_idx);
            source->desc.payload_size_bytes = mli_cfg->payload_size_bytes;
            source->desc.supports_timestamp = mli_cfg->supports_timestamp;
        }
    }

    return FWK_SUCCESS;
}

/*!
 * \brief Copy a cached source payload into the format requested by callers.
 */
static int smcf_service_get_source_sample(
    enum platform_monitoring_source_id plt_source_id,
    struct mod_smcf_service_source_sample *sample)
{
    int status;
    uint32_t source_catalog_idx;
    const struct smcf_service_source_catalog_entry *source;

    if ((sample == NULL) || (sample->payload == NULL)) {
        return FWK_E_PARAM;
    }

    status = smcf_service_find_source_catalog_idx_by_plt_source_id(
        plt_source_id, &source_catalog_idx);
    if (status != FWK_SUCCESS) {
        return status;
    }

    source = &ctx.source_catalog[source_catalog_idx];
    if (sample->payload_size_bytes < source->desc.payload_size_bytes) {
        return FWK_E_SIZE;
    }

    fwk_str_memcpy(
        sample->payload,
        source->cache.payload,
        source->desc.payload_size_bytes);
    sample->payload_size_bytes = source->desc.payload_size_bytes;
    sample->timestamp = source->cache.timestamp;
    sample->sequence = source->cache.sequence;
    sample->valid = source->cache.valid;
    sample->enabled = source->cache.enabled;
    sample->timestamp_enabled = source->cache.valid && source->cache.enabled &&
        source->desc.supports_timestamp;

    return FWK_SUCCESS;
}

/*!
 * \brief Print a cached measurement payload for test and debug flows.
 */
#ifdef BUILD_HAS_DEBUGGER
static unsigned int smcf_service_source_mli_idx(
    const struct smcf_service_source_catalog_entry *source)
{
    return source->desc.smcf_mli_id.sub_element.sub_element_idx;
}

static void smcf_service_print_cached_source(
    const struct smcf_service_source_catalog_entry *source)
{
    unsigned int val_idx;

    fwk_assert(source != NULL);

    switch (source->desc.type) {
    case MOD_SMCF_SERVICE_SOURCE_TYPE_IDX_SENSOR: {
        const uint32_t *values = (const uint32_t *)source->cache.payload;

        fwk_log_printf(
            FWK_LOG_LEVEL_INFO_STR,
            MOD_NAME "Values for MGI %s MLI %u (Sensor)",
            fwk_module_get_element_name(source->desc.smcf_mgi_id),
            smcf_service_source_mli_idx(source));

        for (val_idx = 0; val_idx < NUM_OF_SENSOR_VALUES; val_idx++) {
            fwk_log_printf(
                FWK_LOG_LEVEL_INFO_STR,
                MOD_NAME "Value[%u] data = 0x%x",
                val_idx,
                values[val_idx]);
        }
        break;
    }

    case MOD_SMCF_SERVICE_SOURCE_TYPE_IDX_AMU: {
        const uint64_t *values = (const uint64_t *)source->cache.payload;
        uint32_t val;
        uint64_t packed;

        fwk_log_printf(
            FWK_LOG_LEVEL_INFO_STR,
            MOD_NAME "Values for MGI %s MLI %u (AMU)",
            fwk_module_get_element_name(source->desc.smcf_mgi_id),
            smcf_service_source_mli_idx(source));

        for (val_idx = 0; val_idx < NUM_OF_AMU_COUNTERS; val_idx++) {
            packed = values[val_idx / 2];
            val = (val_idx & 1u) ? (uint32_t)(packed >> 32) :
                                   (uint32_t)(packed & UINT64_C(0xFFFFFFFF));
            fwk_log_printf(
                FWK_LOG_LEVEL_INFO_STR,
                MOD_NAME "Value[%u] data = 0x%x",
                val_idx,
                val);
        }
        break;
    }

    default:
        FWK_LOG_WARN(MOD_NAME "Unrecognized source type.");
        break;
    }
}
#endif /* BUILD_HAS_DEBUGGER */

/*!
 * \brief Capture one AMU-backed source into the runtime cache.
 */
static int smcf_service_capture_amu_source(
    struct smcf_service_source_catalog_entry *source)
{
    uint64_t counter_values[NUM_OF_AMU_COUNTERS];
    int status;

    status = ctx.amu_data_api->get_counters(
        source->desc.smcf_mli_id, counter_values, NUM_OF_AMU_COUNTERS);
    if (status != FWK_SUCCESS) {
        return status;
    }

    fwk_str_memcpy(
        source->cache.payload, counter_values, source->desc.payload_size_bytes);
    source->cache.valid = true;
    source->cache.sequence++;
    source->cache.timestamp = fwk_time_current();

    return FWK_SUCCESS;
}

/*!
 * \brief Capture one sensor-backed source into the runtime cache.
 */
static int smcf_service_capture_sensor_source(
    struct smcf_service_source_catalog_entry *source)
{
    uint32_t sensor_values[NUM_OF_SENSOR_VALUES];
    int status;

    status = ctx.sensor_data_api->get_samples(
        source->desc.smcf_mgi_id,
        sensor_values,
        source->desc.payload_size_bytes);
    if (status != FWK_SUCCESS) {
        return status;
    }

    fwk_str_memcpy(
        source->cache.payload, sensor_values, source->desc.payload_size_bytes);
    source->cache.valid = true;
    source->cache.sequence++;
    source->cache.timestamp = fwk_time_current();

    return FWK_SUCCESS;
}

/*!
 * \brief Refresh one cached source sample.
 *
 * \details This helper is used by the notification path and by internal
 *      service control flow. That keeps the fetch logic and the optional print
 *      path unified.
 */
static int smcf_service_refresh_source_internal(
    struct smcf_service_source_catalog_entry *source,
    bool allow_print)
{
    int status;

    fwk_assert(source != NULL);

    switch (source->desc.type) {
    case MOD_SMCF_SERVICE_SOURCE_TYPE_IDX_AMU:
        status = smcf_service_capture_amu_source(source);
        break;

    case MOD_SMCF_SERVICE_SOURCE_TYPE_IDX_SENSOR:
        status = smcf_service_capture_sensor_source(source);
        break;

    default:
        return FWK_E_SUPPORT;
    }

#ifdef BUILD_HAS_DEBUGGER
    if ((status == FWK_SUCCESS) && allow_print && print_is_on_flag) {
        smcf_service_print_cached_source(source);
    }
#else
    (void)allow_print;
#endif /* BUILD_HAS_DEBUGGER */

    return status;
}

/*!
 * \brief Return the number of sources exported by the service.
 */
static int smcf_service_get_source_count(uint32_t *count)
{
    if (count == NULL) {
        return FWK_E_PARAM;
    }

    *count = ctx.source_count;
    return FWK_SUCCESS;
}

/*!
 * \brief Return the descriptor associated with one source.
 */
static int smcf_service_get_source_desc(
    enum platform_monitoring_source_id plt_source_id,
    struct mod_smcf_service_source_desc *desc)
{
    int status;
    uint32_t source_catalog_idx;

    if (desc == NULL) {
        return FWK_E_PARAM;
    }

    status = smcf_service_find_source_catalog_idx_by_plt_source_id(
        plt_source_id, &source_catalog_idx);
    if (status != FWK_SUCCESS) {
        return status;
    }

    *desc = ctx.source_catalog[source_catalog_idx].desc;
    return FWK_SUCCESS;
}

/*!
 * \brief Start sampling on every MGI exposed by the service.
 */
static int start_sampling_all_mgis(void)
{
    int status;
    size_t mgi_idx;

    for (mgi_idx = 0; mgi_idx < ctx.mgi_count; mgi_idx++) {
        FWK_LOG_INFO(MOD_NAME "start data_sampling for MGI[%zu]", mgi_idx);
        status = ctx.platform_sampling_api->start_data_sampling(
            FWK_ID_ELEMENT(FWK_MODULE_IDX_SMCF, mgi_idx));
        if (status != FWK_SUCCESS) {
            FWK_LOG_ERR(
                MOD_NAME "FAILED to start data_sampling for MGI[%zu]", mgi_idx);
            return status;
        }

        smcf_service_set_mgi_source_state(mgi_idx, true);
    }

    return FWK_SUCCESS;
}

/*!
 * \brief Stop sampling on every MGI exposed by the service.
 */
static int stop_sampling_all_mgis(void)
{
    int status;
    size_t mgi_idx;

    for (mgi_idx = 0; mgi_idx < ctx.mgi_count; mgi_idx++) {
        FWK_LOG_INFO(MOD_NAME "Stop data_sampling for MGI[%zu]", mgi_idx);
        status = ctx.platform_sampling_api->stop_data_sampling(
            FWK_ID_ELEMENT(FWK_MODULE_IDX_SMCF, mgi_idx));
        if (status != FWK_SUCCESS) {
            FWK_LOG_ERR(
                MOD_NAME "FAILED to stop data_sampling for MGI[%zu]", mgi_idx);
            return status;
        }

        smcf_service_set_mgi_source_state(mgi_idx, false);
    }

    return FWK_SUCCESS;
}

/*!
 * \brief Toggle sample printing for integration-test, unit-test, and debug
 *      flows.
 */
#ifdef BUILD_HAS_DEBUGGER
static int toggle_print(void)
{
    print_is_on_flag = !print_is_on_flag;
    return print_is_on_flag;
}
#endif /* BUILD_HAS_DEBUGGER */

static const struct mod_smcf_service_control_api smcf_service_ctrl_api = {
    .start_sampling_all_mgis = start_sampling_all_mgis,
    .stop_sampling_all_mgis = stop_sampling_all_mgis,
};

static const struct mod_smcf_service_source_api smcf_service_source_api = {
    .get_source_count = smcf_service_get_source_count,
    .get_source_desc = smcf_service_get_source_desc,
    .get_source_sample = smcf_service_get_source_sample,
};

#ifdef BUILD_HAS_DEBUGGER
static const struct mod_smcf_service_debug_api smcf_service_debug_api = {
    .toggle_print = toggle_print,
};
#endif /* BUILD_HAS_DEBUGGER */

static int smcf_service_init(
    fwk_id_t module_id,
    unsigned int element_count,
    const void *data)
{
    int status = fwk_module_get_element_count(
        FWK_ID_MODULE(FWK_MODULE_IDX_SMCF), &ctx.mgi_count);
    if (status != FWK_SUCCESS) {
        FWK_LOG_ERR(MOD_NAME "Can not get SMCF element count");
        return status;
    }

    if (element_count == 0) {
        ctx.mgi_conf = NULL;
        return FWK_SUCCESS;
    }

    if (ctx.mgi_count != element_count) {
        FWK_LOG_ERR(MOD_NAME "element_count does not match SMCF element_count");
        return FWK_E_PARAM;
    }

    /*
     * Keep the per-MGI config table separate from the source table.
     * The service first records Apollo FVP topology at the MGI level, then builds a
     * flat source catalog during bind once all element data is present.
     */
    ctx.mgi_conf = fwk_mm_calloc(
        element_count, sizeof(struct mod_smcf_service_mgi_conf *));

    return (ctx.mgi_conf == NULL) ? FWK_E_NOMEM : FWK_SUCCESS;
}

static int smcf_service_element_init(
    fwk_id_t element_id,
    unsigned int sub_element_count,
    const void *data)
{
    unsigned int element_idx = fwk_id_get_element_idx(element_id);
    const struct mod_smcf_service_mgi_conf *config = data;
    fwk_id_t expected_smcf_mgi_id =
        FWK_ID_ELEMENT(FWK_MODULE_IDX_SMCF, element_idx);

    fwk_assert(data != NULL);
    fwk_assert(element_idx < ctx.mgi_count);

    if (config->smcf_mgi_id.value != expected_smcf_mgi_id.value) {
        FWK_LOG_ERR(MOD_NAME "SMCF MGI configuration ID mismatch");
        return FWK_E_PARAM;
    }

    ctx.mgi_conf[element_idx] = config;

    return FWK_SUCCESS;
}

static int smcf_service_bind(fwk_id_t id, unsigned int round)
{
    int status;

    if (round > 0) {
        return FWK_SUCCESS;
    }

    if (fwk_id_is_type(id, FWK_ID_TYPE_ELEMENT)) {
        return FWK_SUCCESS;
    }

    /*
     * Build the source catalog before consumers start binding to the source
     * API so that exported source indices and metadata do not change after
     * clients have discovered them.
     */
    status = smcf_service_build_source_catalog();
    if (status != FWK_SUCCESS) {
        FWK_LOG_ERR(MOD_NAME "Failed to build source catalog");
        return status;
    }

    status = fwk_module_bind(
        FWK_ID_MODULE(FWK_MODULE_IDX_SMCF_PLATFORM),
        FWK_ID_API(
            FWK_MODULE_IDX_SMCF_PLATFORM,
            MOD_SMCF_PLATFORM_API_IDX_SAMPLING_API),
        &ctx.platform_sampling_api);
    if (status != FWK_SUCCESS) {
        FWK_LOG_ERR(MOD_NAME "Bind to Platform SMCF sampling API FAILED");
        return status;
    }

    status = fwk_module_bind(
        FWK_ID_MODULE(FWK_MODULE_IDX_AMU_SMCF_DRV),
        FWK_ID_API(FWK_MODULE_IDX_AMU_SMCF_DRV, MOD_AMU_SMCF_DRV_API_IDX_DATA),
        &ctx.amu_data_api);
    if (status != FWK_SUCCESS) {
        FWK_LOG_ERR(MOD_NAME "Bind to AMU SMCF Drv data API FAILED");
        return status;
    }

    status = fwk_module_bind(
        FWK_ID_MODULE(FWK_MODULE_IDX_SENSOR_SMCF_DRV),
        FWK_ID_API(
            FWK_MODULE_IDX_SENSOR_SMCF_DRV,
            MOD_SENSOR_SMCF_DRV_API_IDX_GET_MULTIPLE_SAMPLES),
        &ctx.sensor_data_api);
    if (status != FWK_SUCCESS) {
        FWK_LOG_ERR(MOD_NAME "Bind to Sensor Sensor API FAILED");
        return status;
    }

    return FWK_SUCCESS;
}

#ifdef BUILD_HAS_NOTIFICATION
/*!
 * \brief Update caches for every source attached to the notifying MGI.
 *
 * \details The existing print path is preserved, but printing now happens after
 *      the service cache is updated. That lets later bridge consumers reuse the
 *      same data path instead of re-fetching data on their own.
 */
static int smcf_service_process_new_sample(const struct fwk_event *event)
{
    size_t mgi_idx = (size_t)fwk_id_get_element_idx(event->source_id);
    uint32_t source_catalog_idx;
    size_t mli_count;
    int status;

    status = fwk_module_get_sub_element_count(event->source_id, &mli_count);
    if (status != FWK_SUCCESS) {
        FWK_LOG_ERR(MOD_NAME "Can not get sub element count.");
        return status;
    }

    if (mgi_idx >= ctx.mgi_count) {
        FWK_LOG_ERR(MOD_NAME "mgi_idx out of range");
        return FWK_E_RANGE;
    }

    for (size_t mli_idx = 0; mli_idx < mli_count; mli_idx++) {
        status = smcf_service_find_source_catalog_idx_by_mgi_mli(
            mgi_idx, mli_idx, &source_catalog_idx);
        if (status != FWK_SUCCESS) {
            return status;
        }

        status = smcf_service_refresh_source_internal(
            &ctx.source_catalog[source_catalog_idx], true);
        if (status != FWK_SUCCESS) {
            FWK_LOG_ERR(
                MOD_NAME "Failed to refresh source for MGI %zu MLI %zu",
                mgi_idx,
                mli_idx);
            return status;
        }
    }

    return FWK_SUCCESS;
}

static int smcf_service_process_pd_transition(const struct fwk_event *event)
{
    int status = FWK_SUCCESS;
    struct mod_pd_power_state_transition_notification_params *params =
        (struct mod_pd_power_state_transition_notification_params *)
            event->params;

    switch (params->state) {
    case (unsigned int)MOD_PD_STATE_OFF:
    case (unsigned int)MOD_PD_STATE_OFF_0:
    case (unsigned int)MOD_PD_STATE_OFF_1:
    case (unsigned int)MOD_PD_STATE_OFF_2:
    case (unsigned int)MOD_PD_STATE_SLEEP:
        status = stop_sampling_all_mgis();
        break;

    case (unsigned int)MOD_PD_STATE_ON:
        status = start_sampling_all_mgis();
        break;

    default:
        FWK_LOG_ERR(MOD_NAME "Power Domain notification not supported");
        status = FWK_E_SUPPORT;
    }

    return status;
}

static int smcf_service_process_notification(
    const struct fwk_event *event,
    struct fwk_event *resp_event)
{
    if (fwk_id_is_equal(
            event->id, mod_smcf_notification_id_new_data_sample_ready)) {
        return smcf_service_process_new_sample(event);
    }

    if (fwk_id_is_equal(event->id, pd_transition_notification_id)) {
        return smcf_service_process_pd_transition(event);
    }

    FWK_LOG_ERR(MOD_NAME "Notification not supported");
    return FWK_E_SUPPORT;
}
#endif /* BUILD_HAS_NOTIFICATION */

static int smcf_service_process_bind_request(
    fwk_id_t requester_id,
    fwk_id_t target_id,
    fwk_id_t api_id,
    const void **api)
{
    enum mod_smcf_service_api_idx api_id_type;

    api_id_type = (enum mod_smcf_service_api_idx)fwk_id_get_api_idx(api_id);

    switch (api_id_type) {
    case MOD_SMCF_SERVICE_API_IDX_CONTROL:
        *api = &smcf_service_ctrl_api;
        break;

    case MOD_SMCF_SERVICE_API_IDX_SOURCE:
        *api = &smcf_service_source_api;
        break;

#ifdef BUILD_HAS_DEBUGGER
    case MOD_SMCF_SERVICE_API_IDX_DEBUG:
        *api = &smcf_service_debug_api;
        break;
#endif /* BUILD_HAS_DEBUGGER */

    default:
        return FWK_E_PARAM;
    }

    return FWK_SUCCESS;
}

static int smcf_service_start(fwk_id_t id)
{
    size_t mgi_idx;
    int status = FWK_SUCCESS;
    fwk_id_t pd_transition_source_id;
    fwk_id_t mgi;
    size_t element_count;

    if (fwk_id_is_type(id, FWK_ID_TYPE_ELEMENT)) {
        return FWK_SUCCESS;
    }

    status = fwk_module_get_element_count(id, &element_count);
    if (status != FWK_SUCCESS) {
        return status;
    }

    if (element_count == 0) {
        return FWK_SUCCESS;
    }

#ifdef BUILD_HAS_NOTIFICATION
    pd_transition_source_id = fwk_id_build_element_id(
        fwk_module_id_power_domain, PD_STATIC_DEV_IDX_SYSTOP);
    status = fwk_notification_subscribe(
        pd_transition_notification_id, pd_transition_source_id, id);
    if (status != FWK_SUCCESS) {
        FWK_LOG_ERR(
            MOD_NAME "Failed to subscribe to Power Domain notification for %s",
            fwk_module_get_element_name(id));
        return status;
    }

    for (mgi_idx = 0; mgi_idx < ctx.mgi_count; mgi_idx++) {
        mgi = FWK_ID_ELEMENT(FWK_MODULE_IDX_SMCF, mgi_idx);

        status = fwk_notification_subscribe(
            mod_smcf_notification_id_new_data_sample_ready, mgi, id);
        if (status != FWK_SUCCESS) {
            FWK_LOG_CRIT(MOD_NAME "Failed to subscribe platform notification");
            return status;
        }
    }
#endif /* BUILD_HAS_NOTIFICATION */

    return FWK_SUCCESS;
}

const struct fwk_module module_smcf_service = {
    .type = FWK_MODULE_TYPE_SERVICE,
    .api_count = MOD_SMCF_SERVICE_API_COUNT,
    .init = smcf_service_init,
    .element_init = smcf_service_element_init,
    .bind = smcf_service_bind,
    .process_bind_request = smcf_service_process_bind_request,
    .start = smcf_service_start,
#ifdef BUILD_HAS_NOTIFICATION
    .process_notification = smcf_service_process_notification,
#endif /* BUILD_HAS_NOTIFICATION */
};
