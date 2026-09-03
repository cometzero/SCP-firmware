/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#include <mod_mock_telemetry_source.h>
#include <mod_telemetry.h>

#include <fwk_id.h>
#include <fwk_log.h>
#include <fwk_mm.h>
#include <fwk_module.h>
#include <fwk_module_idx.h>
#include <fwk_string.h>
#include <fwk_time.h>

#include <string.h>

#define MOD_NAME "[telemetry_source]"

#define DE_SIZE_MAX (3)
struct telemetry_source_ctx {
    const struct mod_mock_telemetry_source_config *config;
    uint64_t *mock_values;
    struct mod_telemetry_de_data *de_data_list;
    const mod_mock_telemetry_source_mutator *value_mutators;
    size_t de_count;
};

static struct telemetry_source_ctx telemetry_source_ctx;

static void mock_apply_mutator(
    struct telemetry_source_ctx *ctx,
    uint32_t de_index);

static inline size_t get_de_size_in_qwords(
    struct telemetry_source_ctx *src_ctx,
    size_t de_idx)
{
    return src_ctx->config->de_desc_table[de_idx].de_data_size /
        sizeof(*src_ctx->de_data_list->data);
}

/*
 * Mock telemetry source driver API Implementation
 */

static int telemetry_get_de_list(
    uint32_t *num_de,
    const struct mod_telemetry_de_desc **de_list)
{
    const struct telemetry_source_ctx *ctx = &telemetry_source_ctx;

    if (num_de == NULL || de_list == NULL) {
        return FWK_E_PARAM;
    }

    if (ctx->config == NULL || ctx->config->de_desc_table == NULL) {
        return FWK_E_STATE;
    }

    if (ctx->de_count > UINT32_MAX) {
        return FWK_E_RANGE;
    }

    *num_de = (uint32_t)ctx->de_count;
    *de_list = ctx->config->de_desc_table;

    return FWK_SUCCESS;
}

static int telemetry_source_get_name(
    uint32_t de_index,
    char *name,
    size_t name_size)
{
    const struct telemetry_source_ctx *ctx = &telemetry_source_ctx;
    const char *de_name;

    if ((name == NULL) || (name_size == 0U)) {
        return FWK_E_PARAM;
    }

    if ((ctx->config == NULL) || (ctx->config->de_names == NULL)) {
        return FWK_E_STATE;
    }

    if (de_index >= ctx->de_count) {
        return FWK_E_PARAM;
    }

    de_name = ctx->config->de_names[de_index];
    if (de_name == NULL) {
        return FWK_E_STATE;
    }

    memset(name, 0, name_size);
    fwk_str_strncpy(name, de_name, name_size - 1U);

    return FWK_SUCCESS;
}

static int telemetry_source_get_de_fch_attr(
    uint32_t de_index,
    struct mod_telemetry_de_fch_attr *de_fch_attr)
{
    const struct telemetry_source_ctx *ctx = &telemetry_source_ctx;

    if (de_fch_attr == NULL) {
        return FWK_E_PARAM;
    }

    if (ctx->config == NULL) {
        return FWK_E_STATE;
    }

    if (de_index >= ctx->de_count) {
        return FWK_E_PARAM;
    }

    if (ctx->config->de_fch_attr_table == NULL) {
        memset(de_fch_attr, 0, sizeof(*de_fch_attr));
        return FWK_SUCCESS;
    }

    memcpy(
        de_fch_attr,
        &ctx->config->de_fch_attr_table[de_index],
        sizeof(struct mod_telemetry_de_fch_attr));

    return FWK_SUCCESS;
}

static void mock_apply_mutator(
    struct telemetry_source_ctx *ctx,
    uint32_t de_index)
{
    mod_mock_telemetry_source_mutator mutator;

    if ((ctx == NULL) || (ctx->mock_values == NULL)) {
        return;
    }

    if ((ctx->value_mutators == NULL) || (de_index >= ctx->de_count)) {
        return;
    }

    mutator = ctx->value_mutators[de_index];
    if (mutator != NULL) {
        mutator(&ctx->mock_values[de_index]);
    }
}

static int telemetry_source_get_data(
    const uint32_t *de_indices,
    uint32_t de_count,
    struct mod_telemetry_de_data **data_array)
{
    size_t de_index;
    size_t data_qword_index;
    size_t data_qword_count;
    size_t request_index;
    struct telemetry_source_ctx *ctx = &telemetry_source_ctx;

    if ((data_array == NULL) || ((de_count > 0U) && (de_indices == NULL))) {
        return FWK_E_PARAM;
    }

    if ((ctx->de_data_list == NULL) || (ctx->mock_values == NULL)) {
        return FWK_E_STATE;
    }

    if (de_count > ctx->de_count) {
        return FWK_E_RANGE;
    }

    *data_array = ctx->de_data_list;
    for (request_index = 0U; request_index < de_count; request_index++) {
        de_index = de_indices[request_index];

        if (de_index >= ctx->de_count) {
            return FWK_E_RANGE;
        }

        data_qword_count = get_de_size_in_qwords(ctx, de_index);
        /* Populate the compact output array in request order. */
        ctx->de_data_list[request_index].data_qword_count = data_qword_count;
        for (data_qword_index = 0U; data_qword_index < data_qword_count;
             data_qword_index++) {
            ctx->de_data_list[request_index].data[data_qword_index] =
                ctx->mock_values[de_index];
            mock_apply_mutator(ctx, de_index);
        }
        ctx->de_data_list[request_index].timestamp = fwk_time_current();
        ctx->de_data_list[request_index].data_valid = true;
    }
    return FWK_SUCCESS;
}

static const struct mod_telemetry_driver_api telemetry_driver_api = {
    .get_de_list = telemetry_get_de_list,
    .get_de_name = telemetry_source_get_name,
    .get_de_fch_attr = telemetry_source_get_de_fch_attr,
    .get_data = telemetry_source_get_data,
};

/*
 * Framework Module APIs
 */

static int telemetry_source_init(
    fwk_id_t module_id,
    unsigned int unused_data1,
    const void *data)
{
    struct telemetry_source_ctx *ctx = &telemetry_source_ctx;
    const struct mod_mock_telemetry_source_config *config = data;
    uint64_t *mock_values;
    struct mod_telemetry_de_data *de_data_list;

    (void)module_id;
    (void)unused_data1;

    if (config == NULL) {
        return FWK_E_PARAM;
    }

    if ((config->de_count == 0) || (config->de_desc_table == NULL) ||
        (config->de_names == NULL)) {
        return FWK_E_PARAM;
    }

    ctx->de_count = config->de_count;
    ctx->value_mutators = config->value_mutators;

    mock_values = fwk_mm_alloc(ctx->de_count, sizeof(uint64_t));
    if (mock_values == NULL) {
        return FWK_E_NOMEM;
    }

    de_data_list = fwk_mm_alloc(ctx->de_count, sizeof(de_data_list[0]));
    if (de_data_list == NULL) {
        return FWK_E_NOMEM;
    }

    for (size_t i = 0; i < ctx->de_count; ++i) {
        de_data_list[i].data = fwk_mm_alloc(DE_SIZE_MAX, sizeof(uint64_t));
        mock_values[i] =
            (config->initial_values != NULL) ? config->initial_values[i] : 0;
    }

    ctx->mock_values = mock_values;
    ctx->de_data_list = de_data_list;
    ctx->config = config;

    return FWK_SUCCESS;
}

static int telemetry_source_process_bind_request(
    fwk_id_t requester_id,
    fwk_id_t target_id,
    fwk_id_t api_id,
    const void **api)
{
    if (api == NULL) {
        return FWK_E_PARAM;
    }

    *api = &telemetry_driver_api;

    return FWK_SUCCESS;
}

const struct fwk_module module_mock_telemetry_source = {
    .type = FWK_MODULE_TYPE_DRIVER,
    .api_count = 1,
    .init = telemetry_source_init,
    .process_bind_request = telemetry_source_process_bind_request,
};
