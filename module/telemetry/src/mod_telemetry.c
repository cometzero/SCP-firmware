/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Description:
 *     Telemetry domain HAL (Hardware Abstraction Layer).
 *
 *     This module provides telemetry functionalities, including memory
 *     management for SHMTI (Shared Memory Telemetry Interface), bitmaps for
 *     allocation tracking, and functions for telemetry source and event
 *     management.
 */

#include <internal/shmti_macros.h>
#include <internal/telemetry.h>

#include <fwk_core.h>
#include <fwk_event.h>
#include <fwk_log.h>
#include <fwk_mm.h>
#include <fwk_module.h>
#include <fwk_module_idx.h>
#include <fwk_string.h>

#include <stdint.h>

#define MOD_NAME "[telemetry]"

#define TELEMETRY_MICROSECONDS_PER_MILLISECOND 1000U
#define TELEMETRY_MAX_SAMPLING_RATE_MS \
    (UINT32_MAX / TELEMETRY_MICROSECONDS_PER_MILLISECOND)

#define CONSTRUCT_DE_HANDLE(handle, src_idx, grp_idx, de_idx) \
    do { \
        (handle).valid = 1; \
        (handle).source_index = (uint8_t)(src_idx); \
        (handle).group_index = (uint8_t)(grp_idx); \
        (handle).de_offset_index = (uint8_t)(de_idx); \
    } while (0)

#define VALIDATE_DE_HANDLE(handle)  ((bool)(handle.valid))
#define GET_SOURCE_INDEX(handle)    (handle.source_index)
#define GET_GROUP_INDEX(handle)     (handle.group_index)
#define GET_SOURCE_DE_INDEX(handle) (handle.de_offset_index)

/* Global telemetry context instance */
static struct mod_telemetry_context telemetry_ctx;
/* Forward declaration for telemetry update function */
static int start_telemetry_update(uint32_t sampling_rate_ms);
static int telemetry_disable(void);

/* Internal telemetry events handled by the framework event loop. */
enum mod_telemetry_event_idx {
    /* Event used to collect source data and update SHMTI. */
    MOD_TELEMETRY_EVENT_IDX_UPDATE,
    /* Number of internal telemetry events. */
    MOD_TELEMETRY_EVENT_IDX_COUNT,
};

static const fwk_id_t telemetry_update_event_id =
    FWK_ID_EVENT_INIT(FWK_MODULE_IDX_TELEMETRY, MOD_TELEMETRY_EVENT_IDX_UPDATE);

/*
 * Validate a DE handle and decode it into the source context and source-local
 * DE index it references.
 */
static int get_source_from_de_handle(
    telemetry_de_handle_st de_handle,
    struct telemetry_source_context **source_ctx,
    uint8_t *source_de_idx)
{
    uint8_t source_idx;

    if ((source_ctx == NULL) || (source_de_idx == NULL)) {
        return FWK_E_PARAM;
    }

    if (!VALIDATE_DE_HANDLE(de_handle)) {
        return FWK_E_PARAM;
    }

    source_idx = GET_SOURCE_INDEX(de_handle);
    *source_de_idx = GET_SOURCE_DE_INDEX(de_handle);

    if ((telemetry_ctx.source_ctx_table == NULL) ||
        (source_idx >= telemetry_ctx.num_sources)) {
        return FWK_E_PARAM;
    }

    *source_ctx = &telemetry_ctx.source_ctx_table[source_idx];
    if (*source_de_idx >= (*source_ctx)->num_de) {
        return FWK_E_PARAM;
    }

    if (((*source_ctx)->de_list == NULL) ||
        ((*source_ctx)->de_status_list == NULL)) {
        return FWK_E_PARAM;
    }

    return FWK_SUCCESS;
}

static int telemetry_shmti_init(
    const struct mod_telemetry_shmti_info *shmti_info,
    uint32_t shmti_count)
{
    int status;
    struct telemetry_shmti_context *shmti_ctx_list;
    unsigned int index;

    /* SHMTI setup requires at least one valid shared memory region. */
    if ((shmti_info == NULL) || (shmti_count == 0U)) {
        return FWK_E_PARAM;
    }

    /* Allocate memory for SHMTI context structures */
    shmti_ctx_list =
        fwk_mm_alloc(shmti_count, sizeof(struct telemetry_shmti_context));
    if (shmti_ctx_list == NULL) {
        return FWK_E_NOMEM;
    }

    /* Initialize each SHMTI context */
    for (index = 0; index < shmti_count; index++) {
        shmti_ctx_list[index].shmti_info = &shmti_info[index];
        status = shmti_create(&shmti_ctx_list[index]);
        if (status != FWK_SUCCESS) {
            return FWK_E_PANIC;
        }
    }

    telemetry_ctx.shmti_count = shmti_count;
    telemetry_ctx.shmti_ctx_table = shmti_ctx_list;

    return FWK_SUCCESS;
}

static int telemetry_get_num_de(uint32_t *num_de)
{
    if (num_de == NULL) {
        return FWK_E_PARAM;
    }

    *num_de = telemetry_ctx.total_de_count;

    return FWK_SUCCESS;
}

static int shmti_id_to_ctx_index(uint32_t shmti_id, uint32_t *shmti_ctx_index)
{
    struct telemetry_shmti_context *shmti_ctx;
    uint32_t index;

    for (index = 0; index < telemetry_ctx.shmti_count; index++) {
        shmti_ctx = &telemetry_ctx.shmti_ctx_table[index];
        if (shmti_id == shmti_ctx->shmti_info->shmti_id) {
            *shmti_ctx_index = index;
            return FWK_SUCCESS;
        }
    }

    return FWK_E_PARAM;
}

/* Data Event and Event groups APIs. */
static bool get_de_source_list_index(
    struct telemetry_source_context *source_ctx,
    uint32_t de_id,
    uint32_t *source_de_list_index)
{
    unsigned int idx;

    if (source_ctx == NULL || source_de_list_index == NULL) {
        return false;
    }

    for (idx = 0; idx < source_ctx->num_de; idx++) {
        if (de_id == source_ctx->de_list[idx].de_id) {
            *source_de_list_index = idx;
            return true;
        }
    }

    return false;
}

static struct telemetry_source_context *get_source_for_de_id(
    uint32_t de_id,
    uint32_t *source_de_list_index)
{
    size_t source_index;
    struct telemetry_source_context *source_ctx;

    if (source_de_list_index == NULL) {
        return NULL;
    }

    for (source_index = 0; source_index < telemetry_ctx.num_sources;
         source_index++) {
        source_ctx = &telemetry_ctx.source_ctx_table[source_index];

        if (get_de_source_list_index(source_ctx, de_id, source_de_list_index)) {
            return source_ctx;
        }
    }

    return NULL;
}

const struct telemetry_source_context *get_source_for_de_index(
    uint32_t de_index,
    uint32_t *source_de_list_index)
{
    unsigned int i;
    uint32_t de_relative_index = de_index;
    struct telemetry_source_context *source_ctx;

    if (de_index >= telemetry_ctx.total_de_count) {
        return NULL;
    }

    /* Locate the DE within the source contexts */
    for (i = 0; i < telemetry_ctx.num_sources; i++) {
        source_ctx = &telemetry_ctx.source_ctx_table[i];
        if (source_ctx == NULL) {
            return NULL;
        }

        if (source_ctx->num_de <= de_relative_index) {
            de_relative_index -= source_ctx->num_de;
        } else {
            *source_de_list_index = de_relative_index;
            return source_ctx;
        }
    }

    return NULL; /* No matching telemetry source found */
}

static int telemetry_get_de_desc(
    uint32_t de_index,
    struct mod_telemetry_de_desc *de_desc)
{
    const struct telemetry_source_context *source_ctx;
    uint32_t source_de_list_index;

    /* Validate input parameters */
    if (de_desc == NULL) {
        return FWK_E_PARAM;
    }

    source_ctx = get_source_for_de_index(de_index, &source_de_list_index);
    if (source_ctx == NULL) {
        return FWK_E_PARAM;
    }
    memcpy(
        de_desc,
        &source_ctx->de_list[source_de_list_index],
        sizeof(struct mod_telemetry_de_desc));

    return FWK_SUCCESS;
}

static int telemetry_get_de_fch_attr(
    uint32_t de_index,
    struct mod_telemetry_de_fch_attr *de_fch_attr)
{
    const struct telemetry_source_context *source_ctx;
    uint32_t source_de_list_index;

    /* Validate input parameters */
    if (de_fch_attr == NULL) {
        return FWK_E_PARAM;
    }

    source_ctx = get_source_for_de_index(de_index, &source_de_list_index);
    if (source_ctx == NULL) {
        return FWK_E_PARAM;
    }

    return source_ctx->api->get_de_fch_attr(source_de_list_index, de_fch_attr);
}

static int telemetry_get_de_line_ts_rate(
    uint32_t de_index,
    uint32_t *line_ts_rate)
{
    const struct telemetry_source_context *source_ctx;
    uint32_t source_de_list_index;

    if (line_ts_rate == NULL) {
        return FWK_E_PARAM;
    }

    source_ctx = get_source_for_de_index(de_index, &source_de_list_index);
    if (source_ctx == NULL) {
        return FWK_E_PARAM;
    }

    if (source_ctx->api->get_de_line_ts_rate == NULL) {
        *line_ts_rate = 0U;
        return FWK_SUCCESS;
    }

    return source_ctx->api->get_de_line_ts_rate(
        source_de_list_index, line_ts_rate);
}

static int telemetry_get_de_name(
    uint32_t de_index,
    char *name,
    size_t name_size)
{
    const struct telemetry_source_context *source_ctx;
    uint32_t source_de_list_index;

    /* Validate input parameters */
    if (name == NULL) {
        return FWK_E_PARAM;
    }

    source_ctx = get_source_for_de_index(de_index, &source_de_list_index);
    if (source_ctx == NULL) {
        return FWK_E_PARAM;
    }
    return source_ctx->api->get_de_name(source_de_list_index, name, name_size);
}

static int telemetry_get_enabled_de_status(
    telemetry_de_handle_st de_handle,
    struct mod_telemetry_de_status *de_status)
{
    int status;
    struct telemetry_source_context *source_ctx = NULL;
    uint8_t source_de_index;

    /* Validate input parameters */
    if (de_status == NULL) {
        return FWK_E_PARAM;
    }

    status =
        get_source_from_de_handle(de_handle, &source_ctx, &source_de_index);
    if (status != FWK_SUCCESS) {
        return status;
    }

    /* Populate the DE status structure */
    de_status->de_id = source_ctx->de_list[source_de_index].de_id;
    de_status->ts_enabled =
        source_ctx->de_status_list[source_de_index].ts_enabled;
    de_status->shmti_id = source_ctx->de_status_list[source_de_index]
                              .curr_shmti_ctx->shmti_info->shmti_id;
    de_status->shmti_de_offset =
        source_ctx->de_status_list[source_de_index].shmti_de_offset;
    de_status->blk_ts_offset = 0U;

    return FWK_SUCCESS;
}

static int telemetry_get_enabled_de_count(uint32_t *enabled_de_count)
{
    if (enabled_de_count == NULL) {
        return FWK_E_PARAM;
    }

    *enabled_de_count = telemetry_ctx.total_de_enabled_count;

    return FWK_SUCCESS;
}

static int telemetry_get_enabled_de(
    uint32_t enabled_de_index,
    struct mod_telemetry_de_status *de_status)
{
    uint32_t source_index;
    uint32_t source_de_index;
    telemetry_de_handle_st de_handle;
    struct telemetry_source_context *source_ctx;

    if (de_status == NULL) {
        return FWK_E_PARAM;
    }

    if (enabled_de_index >= telemetry_ctx.total_de_enabled_count) {
        return FWK_E_RANGE;
    }

    /* Flatten source-local lists in source configuration order. */
    for (source_index = 0U; source_index < telemetry_ctx.num_sources;
         ++source_index) {
        source_ctx = &telemetry_ctx.source_ctx_table[source_index];
        if (enabled_de_index >= source_ctx->de_enabled_count) {
            /*
             * Skip this source's enabled DEs. The remaining index becomes
             * relative to the enabled DE lists of the following sources.
             */
            enabled_de_index -= source_ctx->de_enabled_count;
            continue;
        }

        source_de_index = source_ctx->de_enabled_index_list[enabled_de_index];
        CONSTRUCT_DE_HANDLE(de_handle, source_ctx->index, 0U, source_de_index);
        return telemetry_get_enabled_de_status(de_handle, de_status);
    }

    return FWK_E_STATE;
}

/* Find a DE's position in its source-local enabled list */
static bool find_source_enabled_de_index(
    const struct telemetry_source_context *source_ctx,
    uint32_t source_de_index,
    uint32_t *enabled_de_index)
{
    uint32_t source_enabled_index;

    if ((source_ctx == NULL) || (enabled_de_index == NULL)) {
        return false;
    }

    for (source_enabled_index = 0U;
         source_enabled_index < source_ctx->de_enabled_count;
         ++source_enabled_index) {
        if (source_ctx->de_enabled_index_list[source_enabled_index] ==
            source_de_index) {
            *enabled_de_index = source_enabled_index;
            return true;
        }
    }

    return false;
}

/* Report whether a DE is present in its source-local enabled list */
static bool is_source_de_enabled(
    const struct telemetry_source_context *source_ctx,
    uint32_t source_de_index)
{
    uint32_t enabled_de_index;

    return find_source_enabled_de_index(
        source_ctx, source_de_index, &enabled_de_index);
}

static int telemetry_get_de_status(
    uint32_t de_id,
    bool *enabled,
    struct mod_telemetry_de_status *de_status)
{
    uint32_t source_de_index;
    telemetry_de_handle_st de_handle;
    struct telemetry_source_context *source_ctx;

    if ((enabled == NULL) || (de_status == NULL)) {
        return FWK_E_PARAM;
    }

    source_ctx = get_source_for_de_id(de_id, &source_de_index);
    if (source_ctx == NULL) {
        return FWK_E_PARAM;
    }
    *enabled = is_source_de_enabled(source_ctx, source_de_index);
    if (!*enabled) {
        memset(de_status, 0, sizeof(*de_status));
        return FWK_SUCCESS;
    }

    CONSTRUCT_DE_HANDLE(de_handle, source_ctx->index, 0U, source_de_index);
    return telemetry_get_enabled_de_status(de_handle, de_status);
}

/* Remove a DE from telemetry-owned enabled state */
static void remove_enabled_de(
    struct telemetry_source_context *source_ctx,
    uint32_t enabled_de_index,
    struct telemetry_de_status *de_status)
{
    uint32_t move_count = source_ctx->de_enabled_count - enabled_de_index - 1U;

    if (move_count > 0U) {
        memmove(
            &source_ctx->de_enabled_index_list[enabled_de_index],
            &source_ctx->de_enabled_index_list[enabled_de_index + 1U],
            move_count * sizeof(source_ctx->de_enabled_index_list[0]));
    }
    memset(
        &source_ctx->de_enabled_index_list[source_ctx->de_enabled_count - 1U],
        0,
        sizeof(source_ctx->de_enabled_index_list[0]));

    de_status->ts_enabled = false;
    de_status->curr_shmti_ctx = NULL;
    de_status->shmti_de_offset = 0U;
    source_ctx->de_enabled_count--;
    telemetry_ctx.total_de_enabled_count--;
}

/*!
 * \brief Validate the configured telemetry update intervals.
 *
 * \param[in] config Telemetry module configuration.
 *
 * \return True if the update interval configuration is valid.
 */
static bool is_update_interval_config_valid(
    const struct mod_telemetry_config *config)
{
    size_t idx;
    uint32_t min_rate;
    uint32_t max_rate;
    uint32_t step_rate;

    if ((config == NULL) || (config->sampling_rates == NULL) ||
        (config->num_intervals == 0U)) {
        return false;
    }

    switch (config->interval_format) {
    case MOD_TELEMETRY_UPDATE_INTERVALS_DISCRETE:
        for (idx = 0; idx < config->num_intervals; idx++) {
            if ((config->sampling_rates[idx] == 0U) ||
                (config->sampling_rates[idx] >
                 TELEMETRY_MAX_SAMPLING_RATE_MS)) {
                return false;
            }
        }

        return true;

    case MOD_TELEMETRY_UPDATE_INTERVALS_LINEAR:
        if (config->num_intervals != 3U) {
            return false;
        }

        min_rate = config->sampling_rates[0];
        max_rate = config->sampling_rates[1];
        step_rate = config->sampling_rates[2];

        if ((min_rate == 0U) || (min_rate > max_rate) ||
            (max_rate > TELEMETRY_MAX_SAMPLING_RATE_MS)) {
            return false;
        }

        if (min_rate == max_rate) {
            return true;
        }

        if (step_rate == 0U) {
            return false;
        }

        return ((max_rate - min_rate) % step_rate) == 0U;

    default:
        return false;
    }
}

/*!
 * \brief Check whether a sampling rate is supported by the configuration.
 *
 * \param[in] sampling_rate Sampling rate in milliseconds.
 *
 * \return True if the sampling rate is supported.
 */
static bool is_sampling_rate_supported(uint32_t sampling_rate)
{
    const struct mod_telemetry_config *config = telemetry_ctx.config;
    size_t idx;
    uint32_t min_rate;
    uint32_t max_rate;
    uint32_t step_rate;

    if ((config == NULL) || (sampling_rate == 0U) ||
        (sampling_rate > TELEMETRY_MAX_SAMPLING_RATE_MS)) {
        return false;
    }

    switch (config->interval_format) {
    case MOD_TELEMETRY_UPDATE_INTERVALS_DISCRETE:
        for (idx = 0; idx < config->num_intervals; idx++) {
            if (sampling_rate == config->sampling_rates[idx]) {
                return true;
            }
        }
        return false;

    case MOD_TELEMETRY_UPDATE_INTERVALS_LINEAR:
        min_rate = config->sampling_rates[0];
        max_rate = config->sampling_rates[1];
        step_rate = config->sampling_rates[2];

        if (min_rate == max_rate) {
            return sampling_rate == min_rate;
        }

        if ((sampling_rate < min_rate) || (sampling_rate > max_rate)) {
            return false;
        }

        return ((sampling_rate - min_rate) % step_rate) == 0U;

    default:
        return false;
    }
}

static inline bool is_de_using_line_ts(bool enable_ts, bool uses_blk_ts)
{
    return enable_ts && !uses_blk_ts;
}

static inline size_t get_de_line_size(bool enable_ts, bool uses_blk_ts)
{
    return is_de_using_line_ts(enable_ts, uses_blk_ts) ?
        MOD_TELEMETRY_DE_LINE_SIZE_TS :
        MOD_TELEMETRY_DE_LINE_SIZE_NON_TS;
}

static inline void write_de_data(
    const struct telemetry_source_context *source_ctx,
    unsigned int de_enabled_index)
{
    unsigned int i;
    uint32_t source_de_index;
    size_t line_size;
    bool data_valid;
    uint64_t data;
    uint64_t timestamp;
    bool use_line_ts;
    const struct mod_telemetry_de_data *de_data;
    const struct telemetry_de_status *de_status;
    const struct telemetry_shmti_context *shmti_ctx;
    uint8_t *curr_addr;

    /*
     * DE data is compacted in enabled-list order, while DE status and
     * descriptors remain indexed by the source-local DE index.
     */
    source_de_index = source_ctx->de_enabled_index_list[de_enabled_index];
    de_data = &source_ctx->de_data_list[de_enabled_index];
    de_status = &source_ctx->de_status_list[source_de_index];
    shmti_ctx = de_status->curr_shmti_ctx;
    curr_addr = (uint8_t *)(shmti_ctx->shmti_info->start_addr +
                            de_status->shmti_de_offset);
    use_line_ts = is_de_using_line_ts(
        de_status->ts_enabled, source_ctx->config->uses_blk_ts);
    line_size = get_de_line_size(
        de_status->ts_enabled, source_ctx->config->uses_blk_ts);
    data_valid = de_data->data_valid;
    timestamp = data_valid ? de_data->timestamp : 0U;

    /* Write each QWORD of DE data as one TDCF line. */
    for (i = 0; i < de_data->data_qword_count; ++i) {
        data = data_valid ? de_data->data[i] : 0U;
        if (use_line_ts) {
            WRITE_DATA_LINE_LINE_TIMESTAMP(
                curr_addr,
                data,
                source_ctx->de_list[source_de_index].de_id,
                timestamp,
                data_valid);
        } else {
            WRITE_DATA_LINE_NON_TIMESTAMP(
                curr_addr,
                data,
                source_ctx->de_list[source_de_index].de_id,
                data_valid);
        }
        curr_addr += line_size;
    }
}

static int telemetry_write_data(void)
{
    int status;
    int operation_status = FWK_SUCCESS;
    int32_t shmti_iter;
    unsigned int i, de_idx;
    struct telemetry_source_context *source_ctx;

    /* Blocks agent read. */
    for (shmti_iter = 0; shmti_iter < (int32_t)telemetry_ctx.shmti_count;
         ++shmti_iter) {
        status = shmti_seq_inc(&telemetry_ctx.shmti_ctx_table[shmti_iter]);
        if (status != FWK_SUCCESS) {
            operation_status = FWK_E_ACCESS;
            goto restore;
        }
    }

    /* Write all the updated data in SHMTI. */
    for (i = 0; i < telemetry_ctx.num_sources; ++i) {
        source_ctx = &telemetry_ctx.source_ctx_table[i];
        fwk_assert(source_ctx != NULL);
        if (source_ctx->de_enabled_count == 0) {
            continue;
        }
        for (de_idx = 0; de_idx < source_ctx->de_enabled_count; ++de_idx) {
            write_de_data(source_ctx, de_idx);
        }
    }

restore:
    /* Unblocks agent read for changed SHMTIs. */
    for (shmti_iter = shmti_iter - 1; shmti_iter >= 0; --shmti_iter) {
        status = shmti_seq_inc(&telemetry_ctx.shmti_ctx_table[shmti_iter]);
        if (status != FWK_SUCCESS) {
            return status;
        }
    }

    return operation_status;
}

static void update_telemetry_data(void)
{
    int status;
    unsigned int i;
    struct telemetry_source_context *source_ctx;

    /* Iterate through all telemetry sources and update their data */
    for (i = 0; i < telemetry_ctx.num_sources; ++i) {
        source_ctx = &telemetry_ctx.source_ctx_table[i];
        fwk_assert(source_ctx != NULL);

        /* Ensure the source API is valid and atleast one DE is enabled from
         * the source.
         */
        if (source_ctx->api == NULL || source_ctx->api->get_data == NULL ||
            source_ctx->de_enabled_count == 0) {
            continue;
        }

        /* Invoke the telemetry update function for the source. */
        status = source_ctx->api->get_data(
            source_ctx->de_enabled_index_list,
            source_ctx->de_enabled_count,
            &source_ctx->de_data_list);
        if (status != FWK_SUCCESS ||
            (source_ctx->de_enabled_count > 0 &&
             source_ctx->de_data_list == NULL)) {
            FWK_LOG_CRIT("Failed to get data for Source (%u)", i);
        }
    }

    /* Write Data if all sources has been updated. */
    status = telemetry_write_data();
    if (status != FWK_SUCCESS) {
        FWK_LOG_CRIT("Failed to write data to interfaces");
    }
}

/*
 * Queue a telemetry update event from the timer interrupt callback.
 */
static void telemetry_update_alarm_callback(uintptr_t param)
{
    int status;
    struct fwk_event event = {
        .id = telemetry_update_event_id,
        .source_id = FWK_ID_MODULE(FWK_MODULE_IDX_TELEMETRY),
        .target_id = FWK_ID_MODULE(FWK_MODULE_IDX_TELEMETRY),
    };

    /*
     * Keep the interrupt callback short. Source reads and SHMTI writes are
     * handled later by the telemetry update event.
     */
    if (!telemetry_ctx.is_telemetry_update_ongoing ||
        telemetry_ctx.is_update_event_pending) {
        return;
    }

    telemetry_ctx.is_update_event_pending = true;

    status = fwk_put_event(&event);
    if (status != FWK_SUCCESS) {
        telemetry_ctx.is_update_event_pending = false;
    }
}

/*
 * Handle a queued telemetry update event in framework event context.
 */
static int telemetry_process_update_event(const struct fwk_event *event)
{
    /*
     * A queued update event can be handled after telemetry was disabled or
     * reset. Treat that stale event as consumed so the framework does not see
     * a false processing error.
     */
    if (!telemetry_ctx.telemetry_enabled ||
        !telemetry_ctx.is_telemetry_update_ongoing ||
        (telemetry_ctx.total_de_enabled_count == 0U)) {
        telemetry_ctx.is_update_event_pending = false;
        return FWK_SUCCESS;
    }

    update_telemetry_data();
    telemetry_ctx.is_update_event_pending = false;

    return FWK_SUCCESS;
}

static int start_telemetry_update(uint32_t sampling_rate_ms)
{
    int status;

    if (!telemetry_ctx.telemetry_enabled ||
        telemetry_ctx.is_telemetry_update_ongoing ||
        (telemetry_ctx.total_de_enabled_count == 0U) ||
        (telemetry_ctx.alarm_api == NULL)) {
        return FWK_E_STATE;
    }

    /* Start the periodic telemetry update using the alarm API */
    status = telemetry_ctx.alarm_api->start(
        telemetry_ctx.config->alarm_id,
        sampling_rate_ms * TELEMETRY_MICROSECONDS_PER_MILLISECOND,
        MOD_TIMER_ALARM_TYPE_PERIODIC,
        telemetry_update_alarm_callback,
        (uintptr_t)NULL);

    if (status != FWK_SUCCESS) {
        return status;
    }

    telemetry_ctx.is_telemetry_update_ongoing = true;
    telemetry_ctx.is_update_event_pending = false;

    return FWK_SUCCESS;
}

static int stop_telemetry_update(void)
{
    int status;

    if (!telemetry_ctx.is_telemetry_update_ongoing ||
        (telemetry_ctx.alarm_api == NULL)) {
        return FWK_E_STATE;
    }

    /* Stop the telemetry update using the alarm API */
    status = telemetry_ctx.alarm_api->stop(telemetry_ctx.config->alarm_id);
    if (status != FWK_SUCCESS) {
        return status;
    }

    telemetry_ctx.is_telemetry_update_ongoing = false;
    telemetry_ctx.is_update_event_pending = false;

    return FWK_SUCCESS;
}

static int telemetry_get_update_intervals_info(
    uint32_t *num_intervals,
    enum mod_telemetry_update_interval_formats *interval_format)
{
    /* Validate input parameters */
    if (num_intervals == NULL || interval_format == NULL) {
        return FWK_E_PARAM;
    }
    *num_intervals = telemetry_ctx.config->num_intervals;
    *interval_format = telemetry_ctx.config->interval_format;

    return FWK_SUCCESS;
}

static int telemetry_get_update_interval(
    uint32_t interval_index,
    uint32_t *interval)
{
    /* Validate input parameters */
    if (interval == NULL ||
        interval_index >= telemetry_ctx.config->num_intervals) {
        return FWK_E_PARAM;
    }
    *interval = telemetry_ctx.config->sampling_rates[interval_index];

    return FWK_SUCCESS;
}

static int set_sampling_rate(uint32_t sampling_rate_msecs)
{
    int status;

    /* Validate the requested sampling rate */
    if (!is_sampling_rate_supported(sampling_rate_msecs)) {
        return FWK_E_PARAM;
    }
    if (telemetry_ctx.current_sampling_rate_msecs == sampling_rate_msecs) {
        return FWK_SUCCESS;
    }

    /* Restart the timer only when periodic updates are active. */
    if (telemetry_ctx.telemetry_enabled &&
        telemetry_ctx.is_telemetry_update_ongoing) {
        status = stop_telemetry_update();
        if (status != FWK_SUCCESS) {
            return FWK_E_STATE;
        }
        status = start_telemetry_update(sampling_rate_msecs);
        if (status != FWK_SUCCESS) {
            return FWK_E_STATE;
        }
    }
    /* Update the telemetry context with the new sampling rate */
    telemetry_ctx.current_sampling_rate_msecs = sampling_rate_msecs;

    return FWK_SUCCESS;
}

static inline size_t get_de_line_count(uint32_t de_data_size)
{
    const uint32_t data_size_per_line = MOD_TELEMETRY_DE_DATA_SIZE_PER_LINE;
    uint32_t aligned_data_size;

    if (de_data_size == 0U) {
        return 0U;
    }

    aligned_data_size =
        FWK_ALIGN_TO_NEXT_PWR_OF_2(de_data_size, data_size_per_line);

    return aligned_data_size / data_size_per_line;
}

static inline size_t calculate_shmti_bytes(
    uint32_t de_data_size,
    bool enable_ts,
    bool uses_blk_ts)
{
    size_t lines_required = get_de_line_count(de_data_size);

    return lines_required * get_de_line_size(enable_ts, uses_blk_ts);
}

static inline void write_de_meta_data(
    uint32_t *addr,
    uint32_t de_data_size,
    bool ts_enabled,
    bool uses_blk_ts)
{
    uint8_t *curr_addr = (uint8_t *)addr;
    size_t line_size;
    uint32_t metadata;
    size_t lines_required = get_de_line_count(de_data_size);

    if (lines_required == 0U) {
        return;
    }

    if (is_de_using_line_ts(ts_enabled, uses_blk_ts)) {
        metadata = METADATA_BUILD_DATA_LINE(true, false, true);
    } else {
        metadata = METADATA_BUILD(false, uses_blk_ts, false, true);
    }
    line_size = get_de_line_size(ts_enabled, uses_blk_ts);

    while (lines_required != 0) {
        *(uint32_t *)curr_addr = metadata;
        curr_addr += line_size;
        --lines_required;
    }
}

/* Enable a source DE and record its telemetry-owned runtime state */
static int enable_event(
    uint32_t id,
    uint32_t shmti_id,
    bool enable_ts,
    telemetry_de_handle_st *de_handle,
    uint32_t *shmti_de_offset,
    uint32_t *blk_ts_offset)
{
    bool rollback_enabled_state = false;
    bool source_was_disabled = false;
    int status;
    int enable_status;
    uint32_t source_de_list_index;
    uint32_t shmti_ctx_index;
    struct telemetry_source_context *source_ctx;
    struct telemetry_shmti_context *requested_shmti_ctx;
    uint32_t shmti_bytes_required;
    struct mod_telemetry_de_fch_attr fch_attr;

    if (blk_ts_offset == NULL) {
        return FWK_E_PARAM;
    }

    *blk_ts_offset = 0U;

    /* Locate the source context for the DE */
    source_ctx = get_source_for_de_id(id, &source_de_list_index);
    if (source_ctx == NULL) {
        return FWK_E_PARAM;
    }

    CONSTRUCT_DE_HANDLE(
        *de_handle, source_ctx->index, 0U, source_de_list_index);
    /* Protocol consumers decide how to handle a repeated enable request. */
    if (is_source_de_enabled(source_ctx, source_de_list_index)) {
        return FWK_E_STATE;
    }

    if (telemetry_ctx.total_de_enabled_count >=
        telemetry_ctx.config->max_enabled_de_count) {
        return FWK_E_RANGE;
    }
    status = source_ctx->api->get_de_fch_attr(source_de_list_index, &fch_attr);
    if (status != FWK_SUCCESS) {
        return FWK_E_PARAM;
    }
    /* DE via FCH is not suported yet. */
    if (fch_attr.fch_size != 0) {
        return FWK_E_SUPPORT;
    }

    /* Try to allocate event in SHMTI. */
    status = shmti_id_to_ctx_index(shmti_id, &shmti_ctx_index);
    if (status != FWK_SUCCESS) {
        return status;
    }
    requested_shmti_ctx = &telemetry_ctx.shmti_ctx_table[shmti_ctx_index];
    shmti_bytes_required = calculate_shmti_bytes(
        source_ctx->de_list[source_de_list_index].de_data_size,
        enable_ts,
        source_ctx->config->uses_blk_ts);
    status = shmti_alloc_pool(
        requested_shmti_ctx, shmti_bytes_required, shmti_de_offset);
    if (status != FWK_SUCCESS) {
        return FWK_E_NOMEM;
    }

    /* Enable the DE based on its timestamp requirement */
    if (source_ctx->api->enable_de != NULL) {
        status = source_ctx->api->enable_de(source_de_list_index);
        if (status != FWK_SUCCESS) {
            enable_status = status;
            goto rollback_shmti;
        }
    }

    /* If enabling was successful, update the enabled DE state. */
    source_ctx->de_enabled_index_list[source_ctx->de_enabled_count] =
        source_de_list_index;
    source_ctx->de_enabled_count++;
    telemetry_ctx.total_de_enabled_count++;
    source_ctx->de_status_list[source_de_list_index].ts_enabled = enable_ts;
    source_ctx->de_status_list[source_de_list_index].curr_shmti_ctx =
        requested_shmti_ctx;
    source_ctx->de_status_list[source_de_list_index].shmti_de_offset =
        *shmti_de_offset;

    /* Write metadata for the DE in SHMTI. */
    write_de_meta_data(
        (uint32_t *)(requested_shmti_ctx->shmti_info->start_addr +
                     *shmti_de_offset),
        source_ctx->de_list[source_de_list_index].de_data_size,
        enable_ts,
        source_ctx->config->uses_blk_ts);

    /*!
     * If this is the first enabled DE, start telemetry updating.
     */
    if ((telemetry_ctx.total_de_enabled_count == 1U) &&
        telemetry_ctx.telemetry_enabled &&
        !telemetry_ctx.is_telemetry_update_ongoing) {
        status =
            start_telemetry_update(telemetry_ctx.current_sampling_rate_msecs);
        if (status != FWK_SUCCESS) {
            enable_status = status;

            /* Roll back source, SHMTI, and generic enabled state */
            if (source_ctx->api->disable_de != NULL) {
                status = source_ctx->api->disable_de(source_de_list_index);
                if (status != FWK_SUCCESS) {
                    FWK_LOG_CRIT(
                        MOD_NAME "Failed to roll back telemetry source DE");
                    return FWK_E_STATE;
                }
                source_was_disabled = true;
            }

            rollback_enabled_state = true;
            goto rollback_shmti;
        }
    }
    return FWK_SUCCESS;

rollback_shmti:
    /* Release SHMTI space after an enable failure. */
    status = shmti_free_pool(
        requested_shmti_ctx, shmti_bytes_required, *shmti_de_offset);
    if (status != FWK_SUCCESS) {
        if (source_was_disabled && (source_ctx->api->enable_de != NULL)) {
            status = source_ctx->api->enable_de(source_de_list_index);
            if (status != FWK_SUCCESS) {
                FWK_LOG_CRIT(MOD_NAME "Failed to restore telemetry source DE");
            }
        }
        FWK_LOG_CRIT(MOD_NAME "Failed to roll back SHMTI allocation");
        return FWK_E_STATE;
    }

    if (rollback_enabled_state) {
        remove_enabled_de(
            source_ctx,
            source_ctx->de_enabled_count - 1U,
            &source_ctx->de_status_list[source_de_list_index]);
    }

    return enable_status;
}

static int telemetry_enable_de(
    uint32_t de_id,
    uint32_t shmti_id,
    bool timestamp_enabled,
    uint32_t *shmti_de_offset,
    uint32_t *blk_ts_offset)
{
    int status;
    telemetry_de_handle_st de_handle;

    if ((shmti_de_offset == NULL) || (blk_ts_offset == NULL)) {
        return FWK_E_PARAM;
    }

    status = enable_event(
        de_id,
        shmti_id,
        timestamp_enabled,
        &de_handle,
        shmti_de_offset,
        blk_ts_offset);

    return status;
}

/* Disable a DE and release its source and SHMTI runtime state */
static int disable_de_handle(telemetry_de_handle_st de_handle)
{
    int status;
    int disable_status;
    size_t shmti_bytes_allocated;
    struct telemetry_source_context *source_ctx;
    struct telemetry_de_status *de_status;
    uint8_t source_de_index;
    uint32_t enabled_list_index;
    bool last_de_disable_stops_update;

    status =
        get_source_from_de_handle(de_handle, &source_ctx, &source_de_index);
    if (status != FWK_SUCCESS) {
        return status;
    }

    de_status = &source_ctx->de_status_list[source_de_index];

    /* The DE must be present in telemetry's enabled list before disabling */
    if (!find_source_enabled_de_index(
            source_ctx, source_de_index, &enabled_list_index)) {
        return FWK_E_STATE;
    }
    last_de_disable_stops_update =
        (telemetry_ctx.total_de_enabled_count == 1U) &&
        telemetry_ctx.is_telemetry_update_ongoing;

    /*
     * Stop the writer before removing the final DE. If this fails, the DE and
     * its SHMTI allocation remain unchanged so the operation can be retried.
     */
    if (last_de_disable_stops_update) {
        status = stop_telemetry_update();
        if (status != FWK_SUCCESS) {
            return status;
        }
    }

    /* Disable the DE in the source. */
    if (source_ctx->api->disable_de != NULL) {
        status = source_ctx->api->disable_de(source_de_index);
        if (status != FWK_SUCCESS) {
            disable_status = status;
            goto restore_update;
        }
    }

    /* Deallocate the DE from shmti. */
    shmti_bytes_allocated = calculate_shmti_bytes(
        source_ctx->de_list[source_de_index].de_data_size,
        de_status->ts_enabled,
        source_ctx->config->uses_blk_ts);
    status = shmti_free_pool(
        de_status->curr_shmti_ctx,
        shmti_bytes_allocated,
        de_status->shmti_de_offset);
    if (status != FWK_SUCCESS) {
        disable_status = status;
        if (source_ctx->api->enable_de != NULL) {
            status = source_ctx->api->enable_de(source_de_index);
            if (status != FWK_SUCCESS) {
                FWK_LOG_CRIT(MOD_NAME "Failed to restore telemetry source DE");
                return FWK_E_STATE;
            }
        }
        goto restore_update;
    }

    remove_enabled_de(source_ctx, enabled_list_index, de_status);

    return FWK_SUCCESS;

restore_update:
    if (last_de_disable_stops_update) {
        status =
            start_telemetry_update(telemetry_ctx.current_sampling_rate_msecs);
        if (status != FWK_SUCCESS) {
            FWK_LOG_CRIT(MOD_NAME "Failed to restore telemetry updates");
            return FWK_E_STATE;
        }
    }

    return disable_status;
}

static int telemetry_disable_de(uint32_t de_id)
{
    uint32_t source_de_index;
    telemetry_de_handle_st de_handle;
    struct telemetry_source_context *source_ctx;

    source_ctx = get_source_for_de_id(de_id, &source_de_index);
    if (source_ctx == NULL) {
        return FWK_E_PARAM;
    }

    CONSTRUCT_DE_HANDLE(de_handle, source_ctx->index, 0U, source_de_index);
    if (!is_source_de_enabled(source_ctx, source_de_index)) {
        return FWK_E_STATE;
    }

    return disable_de_handle(de_handle);
}

static int telemetry_disable(void)
{
    int status;

    if (telemetry_ctx.is_telemetry_update_ongoing) {
        /* Stop telemetry updates */
        status = stop_telemetry_update();
        if (status != FWK_SUCCESS) {
            return status;
        }
    }
    /* Mark telemetry as disabled */
    telemetry_ctx.telemetry_enabled = false;

    return FWK_SUCCESS;
}

/*
 * Disable every DE tracked by the generic telemetry module.
 */
static int telemetry_disable_all_de(void)
{
    int status;
    uint32_t source_idx;
    uint32_t de_idx;
    telemetry_de_handle_st de_handle;
    struct telemetry_source_context *source_ctx;

    for (source_idx = 0U; source_idx < telemetry_ctx.num_sources;
         ++source_idx) {
        source_ctx = &telemetry_ctx.source_ctx_table[source_idx];

        if (source_ctx->de_enabled_count == 0U) {
            continue;
        }

        for (de_idx = 0U; de_idx < source_ctx->num_de; ++de_idx) {
            if (source_ctx->de_status_list[de_idx].curr_shmti_ctx == NULL) {
                continue;
            }

            CONSTRUCT_DE_HANDLE(de_handle, source_ctx->index, 0U, de_idx);
            status = disable_de_handle(de_handle);
            if (status != FWK_SUCCESS) {
                return status;
            }
        }
    }

    return FWK_SUCCESS;
}

static int telemetry_enable(void)
{
    uint32_t sampling_rate;
    int status;
    bool begin_update = false;

    /* If telemetry is already enabled, return success */
    if (telemetry_ctx.telemetry_enabled) {
        return FWK_SUCCESS;
    }

    /* Determine the sampling rate to use */
    if (telemetry_ctx.current_sampling_rate_msecs == 0) {
        /* Use the default sampling rate if none is set */
        sampling_rate = telemetry_ctx.config->sampling_rates[0];
    } else {
        sampling_rate = telemetry_ctx.current_sampling_rate_msecs;
    }

    /* Start telemetry updates only if at least one DE is enabled */
    if (telemetry_ctx.total_de_enabled_count > 0) {
        begin_update = true;
    }

    /* Mark telemetry as enabled and store the sampling rate */
    telemetry_ctx.telemetry_enabled = true;
    telemetry_ctx.current_sampling_rate_msecs = sampling_rate;

    if (begin_update) {
        status = start_telemetry_update(sampling_rate);
        if (status != FWK_SUCCESS) {
            telemetry_ctx.telemetry_enabled = false;
            return status;
        }
    }

    return FWK_SUCCESS;
}

static int telemetry_get_config(bool *enabled, uint32_t *sampling_rate)
{
    if ((enabled == NULL) || (sampling_rate == NULL)) {
        return FWK_E_PARAM;
    }

    *enabled = telemetry_ctx.telemetry_enabled;
    *sampling_rate = telemetry_ctx.current_sampling_rate_msecs;

    return FWK_SUCCESS;
}

static int telemetry_reset(void)
{
    int status;
    uint32_t de_idx;
    uint32_t shmti_idx;
    uint32_t source_idx;
    struct telemetry_source_context *source_ctx;

    status = telemetry_disable();
    if (status != FWK_SUCCESS) {
        return status;
    }

    status = telemetry_disable_all_de();
    if (status != FWK_SUCCESS) {
        return status;
    }

    for (shmti_idx = 0U; shmti_idx < telemetry_ctx.shmti_count; ++shmti_idx) {
        status = shmti_verify_no_payload_allocations(
            &telemetry_ctx.shmti_ctx_table[shmti_idx]);
        if (status != FWK_SUCCESS) {
            return status;
        }
    }

    for (source_idx = 0U; source_idx < telemetry_ctx.num_sources;
         ++source_idx) {
        source_ctx = &telemetry_ctx.source_ctx_table[source_idx];

        for (de_idx = 0U; de_idx < source_ctx->num_de; ++de_idx) {
            source_ctx->de_status_list[de_idx].ts_enabled = false;
            source_ctx->de_status_list[de_idx].curr_shmti_ctx = NULL;
            source_ctx->de_status_list[de_idx].shmti_de_offset = 0U;
        }

        source_ctx->de_enabled_count = 0U;
        source_ctx->is_data_updated = false;
    }

    telemetry_ctx.current_sampling_rate_msecs = 0U;
    telemetry_ctx.total_de_enabled_count = 0U;
    telemetry_ctx.is_telemetry_update_ongoing = false;
    telemetry_ctx.is_update_event_pending = false;

    return FWK_SUCCESS;
}

static struct mod_telemetry_protocol_support_api scmi_protocol_support_api = {
    /* SHMTI APIs. */
    .shmti_init = telemetry_shmti_init,
    /* Data Event fetcher APIs. */
    .get_num_de = telemetry_get_num_de,
    .get_de_desc = telemetry_get_de_desc,
    .get_de_fch_desc = telemetry_get_de_fch_attr,
    .get_de_line_ts_rate = telemetry_get_de_line_ts_rate,
    .get_de_name = telemetry_get_de_name,
    .get_enabled_de_count = telemetry_get_enabled_de_count,
    .get_enabled_de = telemetry_get_enabled_de,
    .get_de_status = telemetry_get_de_status,
    .enable_de = telemetry_enable_de,
    .disable_de = telemetry_disable_de,
    .disable_all_de = telemetry_disable_all_de,
    /* Update intervals APIs. */
    .get_update_intervals_info = telemetry_get_update_intervals_info,
    .get_update_interval = telemetry_get_update_interval,
    .get_config = telemetry_get_config,
    .set_sampling_rate = set_sampling_rate,
    /* Telemetry configure APIs. */
    .telemetry_disable = telemetry_disable,
    .telemetry_enable = telemetry_enable,
    .telemetry_reset = telemetry_reset
};

static int telemetry_init(
    fwk_id_t module_id,
    unsigned int source_count,
    const void *data)
{
    const struct mod_telemetry_config *config =
        (const struct mod_telemetry_config *)data;
    if (!is_update_interval_config_valid(config) ||
        (config->max_enabled_de_count == 0U)) {
        return FWK_E_PARAM;
    }

    if (source_count != 0U) {
        telemetry_ctx.source_ctx_table = fwk_mm_calloc(
            source_count, sizeof(struct telemetry_source_context));
        if (telemetry_ctx.source_ctx_table == NULL) {
            return FWK_E_NOMEM;
        }
    } else {
        FWK_LOG_WARN(MOD_NAME "No telemetry data sources configured!!");
    }

    /*! Initialise telemetry context. */
    telemetry_ctx.config = config;
    telemetry_ctx.num_sources = source_count;
    telemetry_ctx.total_de_count = 0;
    telemetry_ctx.total_de_enabled_count = 0;
    telemetry_ctx.telemetry_enabled = false;
    telemetry_ctx.is_telemetry_update_ongoing = false;
    telemetry_ctx.is_update_event_pending = false;

    return FWK_SUCCESS;
}

static int telemetry_element_init(
    fwk_id_t source_id,
    unsigned int unused,
    const void *data)
{
    unsigned int source_idx;
    const struct mod_telemetry_source_config *config =
        (const struct mod_telemetry_source_config *)data;

    if (!fwk_module_is_valid_element_id(source_id) || config == NULL) {
        return FWK_E_PARAM;
    }

    if (config->uses_blk_ts) {
        /* BLK_TS is not supported yet.*/
        return FWK_E_SUPPORT;
    }

    source_idx = fwk_id_get_element_idx(source_id);
    if ((telemetry_ctx.source_ctx_table == NULL) ||
        (source_idx >= telemetry_ctx.num_sources)) {
        return FWK_E_PARAM;
    }

    telemetry_ctx.source_ctx_table[source_idx].index = source_idx;
    telemetry_ctx.source_ctx_table[source_idx].config = config;

    return FWK_SUCCESS;
}

static int telemetry_bind(fwk_id_t id, unsigned int round)
{
    struct telemetry_source_context *source_ctx;

    if (round == 0) {
        if (fwk_id_is_type(id, FWK_ID_TYPE_MODULE)) {
            /* Bind to the timer alarm API */
            return fwk_module_bind(
                telemetry_ctx.config->alarm_id,
                MOD_TIMER_API_ID_ALARM,
                &telemetry_ctx.alarm_api);
        }
        return FWK_SUCCESS;
    }

    /* Bind Round 1. */
    if (fwk_id_is_type(id, FWK_ID_TYPE_MODULE)) {
        return FWK_SUCCESS;
    }
    /* Source binding. */
    if (!fwk_module_is_valid_element_id(id) ||
        (fwk_id_get_element_idx(id) >= telemetry_ctx.num_sources) ||
        (telemetry_ctx.source_ctx_table == NULL)) {
        return FWK_E_PARAM;
    }

    source_ctx = &telemetry_ctx.source_ctx_table[fwk_id_get_element_idx(id)];
    return fwk_module_bind(
        FWK_ID_MODULE(fwk_id_get_module_idx(source_ctx->config->drv_api_id)),
        source_ctx->config->drv_api_id,
        &source_ctx->api);
}

static int telemetry_process_bind_request(
    fwk_id_t source_id,
    fwk_id_t target_id,
    fwk_id_t api_id,
    const void **api)
{
    if (api == NULL) {
        return FWK_E_PARAM;
    }

    enum mod_telemetry_api_idx api_idx =
        (enum mod_telemetry_api_idx)fwk_id_get_api_idx(api_id);

    if (api_idx != MOD_TELEMETRY_API_IDX_PROTOCOL_SUPPORT) {
        return FWK_E_PARAM;
    }
    *api = &scmi_protocol_support_api;

    return FWK_SUCCESS;
}

/*
 * Dispatch internal telemetry events.
 */
static int telemetry_process_event(
    const struct fwk_event *event,
    struct fwk_event *resp_event)
{
    enum mod_telemetry_event_idx event_idx;

    if (event == NULL) {
        return FWK_E_PARAM;
    }

    event_idx = (enum mod_telemetry_event_idx)event->id.event.event_idx;
    switch (event_idx) {
    case MOD_TELEMETRY_EVENT_IDX_UPDATE:
        return telemetry_process_update_event(event);
    default:
        return FWK_E_PARAM;
    }
}

static int telemetry_start(fwk_id_t id)
{
    int status;
    struct telemetry_source_context *source_ctx;

    if (fwk_id_is_type(id, FWK_ID_TYPE_MODULE)) {
        return FWK_SUCCESS;
    }

    if (!fwk_module_is_valid_element_id(id) ||
        (fwk_id_get_element_idx(id) >= telemetry_ctx.num_sources) ||
        (telemetry_ctx.source_ctx_table == NULL)) {
        return FWK_E_PARAM;
    }

    source_ctx = &telemetry_ctx.source_ctx_table[fwk_id_get_element_idx(id)];
    status =
        source_ctx->api->get_de_list(&source_ctx->num_de, &source_ctx->de_list);
    if (status != FWK_SUCCESS) {
        return status;
    }

    /* A source may expose no DEs yet; avoid zero-size allocations. */
    if (source_ctx->num_de == 0U) {
        return FWK_SUCCESS;
    }

    source_ctx->de_status_list =
        fwk_mm_calloc(source_ctx->num_de, sizeof(struct telemetry_de_status));
    if (source_ctx->de_status_list == NULL) {
        return FWK_E_NOMEM;
    }
    /* Preserve activation order for each source. */
    source_ctx->de_enabled_index_list =
        fwk_mm_alloc(source_ctx->num_de, sizeof(uint32_t));
    if (source_ctx->de_enabled_index_list == NULL) {
        return FWK_E_NOMEM;
    }
    source_ctx->de_data_list =
        fwk_mm_alloc(source_ctx->num_de, sizeof(struct mod_telemetry_de_data));
    if (source_ctx->de_data_list == NULL) {
        return FWK_E_NOMEM;
    }
    /* Update the total DE count */
    telemetry_ctx.total_de_count += source_ctx->num_de;

    return FWK_SUCCESS;
}

const struct fwk_module module_telemetry = {
    .type = FWK_MODULE_TYPE_HAL,
    .api_count = (unsigned int)MOD_TELEMETRY_API_IDX_COUNT,
    .init = telemetry_init,
    .element_init = telemetry_element_init,
    .bind = telemetry_bind,
    .process_bind_request = telemetry_process_bind_request,
    .start = telemetry_start,
    .process_event = telemetry_process_event,
    .event_count = MOD_TELEMETRY_EVENT_IDX_COUNT,
};
