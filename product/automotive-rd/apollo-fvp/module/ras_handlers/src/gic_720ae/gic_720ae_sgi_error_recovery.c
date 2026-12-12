/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#include "internal/gic_720ae/gic_720ae_gicr_defs.h"
#include "internal/gic_720ae/gic_720ae_ras_handler.h"
#include "internal/gic_720ae/gic_720ae_sgi_error_recovery.h"
#include "internal/ras_defines.h"

#include <fwk_log.h>
#include <fwk_status.h>

#include <stdbool.h>
#include <stdint.h>

#define GICT_SGI_RECORD_ID          0x04
#define GICT_SGI_RAM_ROW_CORE_COUNT 16U
#define GICT_SGI_ID_MASK            (GICT_SGI_RAM_ROW_CORE_COUNT - 1U)
#define GICT_SGI_MISC0_ADDRESS_MASK 0xFFFFU

static int32_t recover_gicr_sgi_errors(
    const struct gic_context *gic_ctx,
    const struct gicr_sgi_clean_config *clean_config,
    uint32_t gicr_idx,
    uint32_t active_err_bits);

int32_t handle_gic_720ae_sgi_error_recovery(const struct gic_context *gic_ctx)
{
    const struct gicr_sgi_clean_config *clean_config;
    uint32_t active_err_bits;
    uint32_t address;
    uint32_t row_end;
    uint32_t row_start;
    uint32_t sgi_id;
    int32_t status;
    uint32_t idx;

    if ((gic_ctx == NULL) || (gic_ctx->gict_regs == NULL)) {
        FWK_LOG_WARN(MOD_NAME "SGI recovery NULL parameter");
        return FWK_E_PARAM;
    }

    clean_config = &gic_ctx->clean_config.gicr_sgi;

    /* Read GICT_ERR4MISC0.Data as the SGI RAM address.
     * Derives sgi_id = address % 16.
     * Derives the affected 16-core row from the aligned address.
     */
    address =
        (uint32_t)(gic_ctx->gict_regs_snapshot.err_regs[GICT_SGI_RECORD_ID].ERRXMISC0 & GICT_SGI_MISC0_ADDRESS_MASK);
    sgi_id = (uint32_t)(address & GICT_SGI_ID_MASK);
    active_err_bits = 1U << sgi_id;
    row_start = (uint32_t)(address & ~GICT_SGI_ID_MASK);
    row_end = row_start + GICT_SGI_RAM_ROW_CORE_COUNT;

    for (idx = row_start; (idx < row_end) && (idx < gic_ctx->gicr_count);
         ++idx) {
        status = recover_gicr_sgi_errors(
            gic_ctx, clean_config, idx, active_err_bits);
        if (status != FWK_SUCCESS) {
            FWK_LOG_WARN(MOD_NAME "recover_gicr_sgi_errors failed");
            return status;
        }
    }

    if (idx == row_start) {
        FWK_LOG_WARN(
            MOD_NAME
            "SGI RAM UER reported SGI %u outside the available GICR range.",
            sgi_id);
        return FWK_E_PARAM;
    }

    if ((gic_ctx->gict_regs->ERRGSR & (1ULL << GICT_SGI_RECORD_ID)) != 0x00) {
        FWK_LOG_WARN(MOD_NAME "SGI remains pending after SGI recovery.");
        return FWK_E_PARAM;
    }

    return FWK_SUCCESS;
}

static int32_t recover_gicr_sgi_errors(
    const struct gic_context *gic_ctx,
    const struct gicr_sgi_clean_config *clean_config,
    uint32_t gicr_idx,
    uint32_t active_err_bits)
{
    const struct gicr_sgi_clean_state *clean_state;
    struct gicr_sgi_regs *sgi_regs;

    clean_state = &clean_config->gicr[gicr_idx];
    sgi_regs = GICR_SGI_REGS(gic_ctx->gicr_base[gicr_idx]);

    /* Disable all SGIs that have errors. */
    sgi_regs->ICENABLER0 = active_err_bits;

    /*
     * Write 1 to GICR_ICDERRR bits found in the snapshot. This clears the
     * SGI error and reverts IGROUPR0, IGRPMODR0, and NSACR to SGIDR defaults.
     */
    sgi_regs->ICDERRR = active_err_bits;

    if ((sgi_regs->ICDERRR & active_err_bits) != 0x00) {
        FWK_LOG_WARN(
            MOD_NAME "Failed to clear GICR%u_ICDERRR bits 0x%x.",
            gicr_idx,
            active_err_bits);
        return FWK_E_DEVICE;
    }

    /* Restore the intended SGI programming captured during init. */
    sgi_regs->IGROUPR0 = (sgi_regs->IGROUPR0 & ~active_err_bits) |
        (clean_state->group & active_err_bits);
    sgi_regs->IGRPMODR0 = (sgi_regs->IGRPMODR0 & ~active_err_bits) |
        (clean_state->grpmod & active_err_bits);
    sgi_regs->NSACR = clean_state->nsacr;

    /* Re-enable only the SGIs that were enabled before the error. */
    sgi_regs->ISENABLER0 = clean_state->enable_bits & active_err_bits;

    return FWK_SUCCESS;
}
