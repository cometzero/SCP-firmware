/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#include "internal/sram_handler.h"

#include <fwk_log.h>
#include <fwk_status.h>

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct cper_sram_ctx {
    bool is_initialized;
    uint8_t *sram_ptr;
    size_t sram_total_size;
    size_t sram_entry_size;
    uint16_t cur_write_index;
    size_t buffer_count;
} cper_sram_ctx_t;

static cper_sram_ctx_t sram_ctx = { 0 };

int32_t sram_handler_init(
    uint64_t base_address,
    size_t sram_size,
    size_t chunk_size)
{
    if (sram_ctx.is_initialized == false) {
        /* initialize  SRAM context */
        sram_ctx.sram_ptr = (uint8_t *)base_address;
        sram_ctx.sram_total_size = sram_size;
        sram_ctx.sram_entry_size = chunk_size;
        sram_ctx.cur_write_index = 0;
        sram_ctx.buffer_count =
            sram_ctx.sram_total_size / sram_ctx.sram_entry_size;

        if (sram_ctx.sram_entry_size == 0) {
            FWK_LOG_WARN("sram_entry_size is 0");
            return FWK_E_PARAM;
        }

        if (sram_ctx.buffer_count == 0) {
            FWK_LOG_WARN("buffer_count is 0");
            return FWK_E_PARAM;
        }

        sram_ctx.is_initialized = true;
    } else {
        FWK_LOG_INFO("SRAM already initialized");
    }

    return FWK_SUCCESS;
}

uint8_t *sram_handler_get_buffer()
{
    uint32_t write_index;
    size_t buffer_index;

    if (sram_ctx.is_initialized == false) {
        FWK_LOG_WARN("sram handler is not initialized");
        return NULL;
    }

    write_index =
        __atomic_fetch_add(&sram_ctx.cur_write_index, 1, __ATOMIC_SEQ_CST);
    buffer_index = write_index % sram_ctx.buffer_count;

    return (sram_ctx.sram_ptr + (buffer_index * sram_ctx.sram_entry_size));
}

size_t sram_handler_get_buffer_size()
{
    if (sram_ctx.is_initialized == false) {
        FWK_LOG_WARN("sram handler is not initialized");
        return 0;
    }

    return sram_ctx.sram_entry_size;
}
