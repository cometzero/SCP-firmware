/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Description:
 *     SMCF-backed telemetry source adapter for SCMI Telemetry.
 */

#include <mod_smcf_service.h>
#include <mod_telemetry.h>
#include <mod_telemetry_client.h>

#include <fwk_id.h>
#include <fwk_log.h>
#include <fwk_macros.h>
#include <fwk_mm.h>
#include <fwk_module.h>
#include <fwk_status.h>
#include <fwk_string.h>

#include <stdint.h>
#include <string.h>

#define MOD_NAME "[TELEMETRY_CLIENT] "

struct telemetry_client_ctx {
    const struct mod_telemetry_client_config *config;
    uint32_t de_count;
    const struct mod_smcf_service_source_api *source_api;
    bool initialized;
    struct mod_telemetry_de_data *de_data_list;
    uint8_t **raw_payloads;
    size_t *raw_payload_size_bytes;
    uint64_t **payload_qwords;
};

/*! Module-wide runtime context for source bindings and DE state. */
static struct telemetry_client_ctx telemetry_client_ctx;

/*!
 * \brief Return the qword count required to store a payload.
 */
static size_t payload_qword_count(size_t payload_size)
{
    return FWK_ALIGN_TO_NEXT_PWR_OF_2(
               FWK_MAX(payload_size, sizeof(uint64_t)), sizeof(uint64_t)) /
        sizeof(uint64_t);
}

/*!
 * \brief Validate the DE configuration and allocate its runtime tables.
 */
static int init_de_tables(void)
{
    uint32_t idx;
    struct telemetry_client_ctx *ctx = &telemetry_client_ctx;
    const struct mod_telemetry_client_config *config = ctx->config;

    /* Allow callers to safely repeat initialization after it has completed. */
    if (ctx->initialized) {
        return FWK_SUCCESS;
    }

    if ((ctx->source_api == NULL) ||
        (ctx->source_api->get_source_desc == NULL) ||
        (ctx->source_api->get_source_sample == NULL)) {
        return FWK_E_STATE;
    }

    if ((config == NULL) || (config->de_desc_table == NULL) ||
        (config->de_config_table == NULL)) {
        return FWK_E_DATA;
    }

    ctx->de_count = config->de_count;
    if (ctx->de_count == 0U) {
        ctx->initialized = true;
        FWK_LOG_INFO(MOD_NAME "configured %u DE(s)", ctx->de_count);
        return FWK_SUCCESS;
    }

    /* Allocate the common runtime tables indexed by configured DE. */
    ctx->de_data_list =
        fwk_mm_calloc(ctx->de_count, sizeof(ctx->de_data_list[0]));
    ctx->raw_payloads =
        fwk_mm_calloc(ctx->de_count, sizeof(ctx->raw_payloads[0]));
    ctx->raw_payload_size_bytes =
        fwk_mm_calloc(ctx->de_count, sizeof(ctx->raw_payload_size_bytes[0]));
    ctx->payload_qwords =
        fwk_mm_calloc(ctx->de_count, sizeof(ctx->payload_qwords[0]));

    if ((ctx->de_data_list == NULL) || (ctx->raw_payloads == NULL) ||
        (ctx->raw_payload_size_bytes == NULL) ||
        (ctx->payload_qwords == NULL)) {
        return FWK_E_NOMEM;
    }

    /* Resolve each source and allocate its raw and processed data buffers. */
    for (idx = 0; idx < ctx->de_count; idx++) {
        const struct mod_telemetry_client_de_config *de_config =
            &config->de_config_table[idx];
        struct mod_smcf_service_source_desc source_desc;
        size_t source_qword_count;
        size_t de_qword_count;
        int status;

        if ((de_config->name == NULL) || (de_config->process_metric == NULL) ||
            (config->de_desc_table[idx].de_data_size == 0U)) {
            return FWK_E_DATA;
        }

        status = ctx->source_api->get_source_desc(
            de_config->plt_source_id, &source_desc);
        if (status != FWK_SUCCESS) {
            return status;
        }

        if (source_desc.payload_size_bytes == 0U) {
            return FWK_E_DATA;
        }

        ctx->raw_payload_size_bytes[idx] = source_desc.payload_size_bytes;
        source_qword_count =
            payload_qword_count(source_desc.payload_size_bytes);
        de_qword_count =
            payload_qword_count(config->de_desc_table[idx].de_data_size);

        ctx->raw_payloads[idx] =
            fwk_mm_calloc(source_qword_count, sizeof(uint64_t));
        ctx->payload_qwords[idx] =
            fwk_mm_calloc(de_qword_count, sizeof(uint64_t));
        if ((ctx->raw_payloads[idx] == NULL) ||
            (ctx->payload_qwords[idx] == NULL)) {
            return FWK_E_NOMEM;
        }
    }

    /* Publish the tables only after every configured DE is ready. */
    ctx->initialized = true;
    FWK_LOG_INFO(MOD_NAME "configured %u DE(s)", ctx->de_count);

    return FWK_SUCCESS;
}

/*!
 * \brief Return the list of DE descriptors exposed by this source.
 */
static int telemetry_client_get_de_list(
    uint32_t *num_de,
    const struct mod_telemetry_de_desc **de_list)
{
    if ((num_de == NULL) || (de_list == NULL)) {
        return FWK_E_PARAM;
    }

    if (!telemetry_client_ctx.initialized) {
        return FWK_E_STATE;
    }

    *num_de = telemetry_client_ctx.de_count;
    *de_list = telemetry_client_ctx.config->de_desc_table;

    return FWK_SUCCESS;
}

/*!
 * \brief Return FastChannel attributes for an SHMTI-backed DE.
 */
static int telemetry_client_get_de_fch_attr(
    uint32_t de_index,
    struct mod_telemetry_de_fch_attr *de_fch_attr)
{
    if (de_fch_attr == NULL) {
        return FWK_E_PARAM;
    }

    if (de_index >= telemetry_client_ctx.de_count) {
        return FWK_E_RANGE;
    }

    /* SMCF-backed telemetry data events are exposed through SHMTI, not FCH. */
    memset(de_fch_attr, 0, sizeof(*de_fch_attr));

    return FWK_SUCCESS;
}

static int telemetry_client_get_de_line_ts_rate(
    uint32_t de_index,
    uint32_t *line_ts_rate)
{
    if (line_ts_rate == NULL) {
        return FWK_E_PARAM;
    }

    if (de_index >= telemetry_client_ctx.de_count) {
        return FWK_E_RANGE;
    }

    *line_ts_rate =
        telemetry_client_ctx.config->de_config_table[de_index].line_ts_rate_khz;

    return FWK_SUCCESS;
}

/*!
 * \brief Return the configured name for a DE.
 */
static int telemetry_client_get_de_name(
    uint32_t de_index,
    char *name,
    size_t name_size)
{
    const char *source_name;

    if ((name == NULL) || (name_size == 0U)) {
        return FWK_E_PARAM;
    }

    if (de_index >= telemetry_client_ctx.de_count) {
        return FWK_E_RANGE;
    }

    source_name = telemetry_client_ctx.config->de_config_table[de_index].name;
    if (source_name == NULL) {
        return FWK_E_STATE;
    }

    memset(name, 0, name_size);
    /* Truncate the name to fit DE name size. */
    fwk_str_strncpy(name, source_name, name_size - 1U);

    return FWK_SUCCESS;
}

/*!
 * \brief Collect source samples and process the requested DEs.
 */
static int telemetry_client_get_data(
    const uint32_t *de_indices,
    uint32_t de_count,
    struct mod_telemetry_de_data **data_array)
{
    int status;
    uint32_t idx;
    struct telemetry_client_ctx *ctx = &telemetry_client_ctx;

    if ((data_array == NULL) || ((de_count > 0U) && (de_indices == NULL))) {
        return FWK_E_PARAM;
    }

    if (de_count > ctx->de_count) {
        return FWK_E_RANGE;
    }

    for (idx = 0; idx < de_count; idx++) {
        uint32_t de_index;
        size_t raw_payload_size_bytes;
        const struct mod_telemetry_client_de_config *de_config;
        struct mod_telemetry_de_data *de_data;
        struct mod_smcf_service_source_sample sample;

        de_index = de_indices[idx];

        /*
         * idx selects the compact request and output position, while de_index
         * selects a DE from this source's complete configuration table.
         */
        if (de_index >= ctx->de_count) {
            return FWK_E_RANGE;
        }

        de_config = &ctx->config->de_config_table[de_index];
        /* Populate the compact output array in request order. */
        de_data = &ctx->de_data_list[idx];
        raw_payload_size_bytes = ctx->raw_payload_size_bytes[de_index];
        sample = (struct mod_smcf_service_source_sample){
            .payload = ctx->raw_payloads[de_index],
            .payload_size_bytes = raw_payload_size_bytes,
        };

        de_data->data_qword_count = payload_qword_count(
            ctx->config->de_desc_table[de_index].de_data_size);
        de_data->data = ctx->payload_qwords[de_index];
        de_data->timestamp = 0U;
        de_data->data_valid = false;

        memset(de_data->data, 0, de_data->data_qword_count * sizeof(uint64_t));
        memset(ctx->raw_payloads[de_index], 0, raw_payload_size_bytes);

        status = ctx->source_api->get_source_sample(
            de_config->plt_source_id, &sample);
        if (status != FWK_SUCCESS) {
            return status;
        }

        /* Invalid samples retain the cleared DE data and timestamp. */
        if (!sample.valid) {
            continue;
        }

        status = de_config->process_metric(&sample, de_data);
        if (status != FWK_SUCCESS) {
            FWK_LOG_ERR(
                "Failed to process telemetry DE (%u), status %d",
                de_index,
                status);
            continue;
        }

        de_data->data_valid = true;
        if (sample.timestamp_enabled) {
            de_data->timestamp = sample.timestamp;
        }
    }

    *data_array = ctx->de_data_list;

    return FWK_SUCCESS;
}

/*! Telemetry source driver API exposed to the generic telemetry module. */
static const struct mod_telemetry_driver_api telemetry_driver_api = {
    .get_de_list = telemetry_client_get_de_list,
    .get_de_fch_attr = telemetry_client_get_de_fch_attr,
    .get_de_line_ts_rate = telemetry_client_get_de_line_ts_rate,
    .get_de_name = telemetry_client_get_de_name,
    .get_data = telemetry_client_get_data,
};

/*!
 * \brief Initialize the telemetry-client module context.
 */
static int telemetry_client_init(
    fwk_id_t module_id,
    unsigned int element_count,
    const void *data)
{
    if (element_count != 0) {
        return FWK_E_PARAM;
    }

    if (data == NULL) {
        return FWK_E_DATA;
    }

    telemetry_client_ctx.config = data;

    return FWK_SUCCESS;
}

/*!
 * \brief Bind source APIs and initialize DE metadata across bind rounds.
 */
static int telemetry_client_bind(fwk_id_t id, unsigned int round)
{
    int status;
    const struct mod_telemetry_client_config *config =
        telemetry_client_ctx.config;

    if (!fwk_id_is_type(id, FWK_ID_TYPE_MODULE)) {
        return FWK_SUCCESS;
    }

    if (round == 0U) {
        if (!fwk_id_is_equal(config->source_api_id, FWK_ID_NONE)) {
            status = fwk_module_bind(
                FWK_ID_MODULE(fwk_id_get_module_idx(config->source_api_id)),
                config->source_api_id,
                &telemetry_client_ctx.source_api);
            if (status != FWK_SUCCESS) {
                return status;
            }
        }

        return FWK_SUCCESS;
    }

    if (round == 1U) {
        /* Build runtime DE metadata after every provider completed round 0. */
        if (fwk_id_is_equal(config->source_api_id, FWK_ID_NONE)) {
            return FWK_SUCCESS;
        }

        return init_de_tables();
    }

    return FWK_SUCCESS;
}

/*!
 * \brief Provide the telemetry source driver API to the telemetry module.
 */
static int telemetry_client_process_bind_request(
    fwk_id_t requester_id,
    fwk_id_t target_id,
    fwk_id_t api_id,
    const void **api)
{
    if (fwk_id_get_module_idx(requester_id) != FWK_MODULE_IDX_TELEMETRY) {
        return FWK_E_ACCESS;
    }

    if (api == NULL) {
        return FWK_E_PARAM;
    }

    if (fwk_id_get_api_idx(api_id) != MOD_TELEMETRY_API_IDX_DRIVER_SUPPORT) {
        return FWK_E_PARAM;
    }

    *api = &telemetry_driver_api;

    return FWK_SUCCESS;
}

const struct fwk_module module_telemetry_client = {
    .type = FWK_MODULE_TYPE_DRIVER,
    .api_count = MOD_TELEMETRY_API_IDX_COUNT,
    .init = telemetry_client_init,
    .bind = telemetry_client_bind,
    .process_bind_request = telemetry_client_process_bind_request,
};
