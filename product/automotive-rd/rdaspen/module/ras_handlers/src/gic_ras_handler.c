
/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#include "cper/cper.h"
#include "cper/cper_types.h"
#include "internal/gic_ras_handler.h"
#include "internal/ras_defines.h"
#include "internal/sram_handler.h"

#include <fwk_log.h>
#include <fwk_math.h>
#include <fwk_mm.h>
#include <fwk_mmio.h>
#include <fwk_status.h>

static struct ras_context *ras_ctx;

#define LSB_GET(value) ((value) & -(value))
#define ERX_STATUS_V   (1UL << 30)
#define ERX_STATUS_UC  (1UL << 29)
#define ERX_STATUS_CE  (1UL << 25)
#define ERX_STATUS_DE  (1UL << 23)

/* RAS Error status register IERR value */
#define ERX_STATUS_IERR(err_status) (((err_status) >> 8UL) & 0x1FUL)
/* RAS Error status register SERR value */
#define ERX_STATUS_SERR(err_status) ((err_status)&0x1FUL)

static uint32_t clear_active_gict_records(void);

int32_t gic_ras_init(struct ras_context *ctx_in)
{
    if (ctx_in == NULL) {
        FWK_LOG_WARN("ctx_in is NULL");
        return FWK_E_PARAM;
    }

    ras_ctx = ctx_in;

    return sram_handler_init(SRAM_BASE, SRAM_SIZE, sizeof(cper_record_t));
}

int32_t gic_ras_process_fmu_notification()
{
    uint32_t num_cleared_faults;

    num_cleared_faults = clear_active_gict_records();
    if (num_cleared_faults == 0U) {
        FWK_LOG_WARN(
            MOD_NAME
            "FMU reported GIC RAS fault but no active GICT record was found");
        return FWK_SUCCESS;
    }

    /*TODO handle notification */
    return FWK_SUCCESS;
}

static uint32_t clear_active_gict_records(void)
{
    const struct mod_ras_config *config = ras_ctx->ras_config;
    uint32_t cleared = 0;
    uint64_t pending;

    if ((config == NULL) || (config->gict.base == 0U)) {
        return 0U;
    }

    pending = fwk_mmio_read_64(config->gict.base + GICT_ERRGSR_OFFSET);
    while (pending != 0U) {
        uint64_t status;
        uint32_t record_id;

        record_id = fwk_math_log2(LSB_GET(pending));
        status = fwk_mmio_read_64(
            config->gict.base + GICT_ERR_STATUS_OFFSET(record_id));
        if ((status & ERX_STATUS_V) != 0U) {
            fwk_mmio_write_64(
                config->gict.base + GICT_ERR_STATUS_OFFSET(record_id),
                GICT_ERR_STATUS_CLEAR_ALL);
            ++cleared;
        }

        pending &= pending - 1U;
    }

    return cleared;
}
