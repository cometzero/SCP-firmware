/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#include "internal/gic_720ae/gic_720ae_gicr_defs.h"
#include "internal/gic_720ae/gic_720ae_ppi_error_recovery.h"
#include "internal/gic_720ae/gic_720ae_ras_handler.h"
#include "internal/ras_defines.h"

#include <fwk_log.h>
#include <fwk_status.h>

#include <stdbool.h>
#include <stdint.h>

#define GICT_PPI_ERROR_RECORD_ID   0x08
#define GICT_PPI_MISC0_CORE_MASK   0x7FU
#define GICT_PPI_MISC0_SGI_INT_BIT (0x01 << 7)
#define GICT_PPI_MISC0_OFFSET_POS  8U
#define GICT_PPI_MISC0_OFFSET_MASK 0xFU
#define GICT_PPI_MISC0_BLOCK_POS   12U
#define GICR_PPI_INTID_BASE        16U

static int32_t recover_gicr_ppi_errors(
    const struct gic_context *gic_ctx,
    const struct gicr_ppi_clean_config *clean_config);

int32_t handle_gic_720ae_ppi_error_ppi_uer_recovery(
    const struct gic_context *gic_ctx)
{
    const struct gicr_ppi_clean_config *clean_config;
    int32_t status;

    if ((gic_ctx == NULL) || (gic_ctx->gict_regs == NULL)) {
        FWK_LOG_WARN(MOD_NAME "PPI_ERROR recovery NULL parameter");
        return FWK_E_PARAM;
    }

    clean_config = &gic_ctx->clean_config.gicr_ppi;

    status = recover_gicr_ppi_errors(gic_ctx, clean_config);
    if (status != FWK_SUCCESS) {
        FWK_LOG_WARN(MOD_NAME "recover_gicr_ppi_errors failed");
        return status;
    }

    if ((gic_ctx->gict_regs->ERRGSR & (0x01 << GICT_PPI_ERROR_RECORD_ID)) !=
        0x00) {
        FWK_LOG_WARN(MOD_NAME "PPI_ERROR remains pending after PPI recovery.");
        return FWK_E_PARAM;
    }

    return FWK_SUCCESS;
}

static int32_t recover_gicr_ppi_errors(
    const struct gic_context *gic_ctx,
    const struct gicr_ppi_clean_config *clean_config)
{
    const struct gict_err_record_regs *record;
    const struct gicr_ppi_clean_state *clean_state;
    struct gicr_sgi_regs *sgi_regs;
    uint32_t active_err_bits;
    uint32_t active_err_bits_e;
    uint32_t data;
    uint32_t core;
    uint32_t offset;
    uint32_t ppi_block;
    uint32_t priority_idx;
    bool is_sgi_generation_error;

    /*
     * ERR8MISC0 identifies the affected Redistributor and PPI RAM entry.
     * For record 8, SGI/Int == 1 means the error happened during SGI
     * generation and the GIC continues to operate normally.
     */
    record = &gic_ctx->gict_regs_snapshot.err_regs[GICT_PPI_ERROR_RECORD_ID];
    data = (uint32_t)record->ERRXMISC0;
    core = data & GICT_PPI_MISC0_CORE_MASK;
    is_sgi_generation_error = (data & GICT_PPI_MISC0_SGI_INT_BIT) != 0x00;
    offset = (data >> GICT_PPI_MISC0_OFFSET_POS) & GICT_PPI_MISC0_OFFSET_MASK;
    ppi_block = data >> GICT_PPI_MISC0_BLOCK_POS;

    if (is_sgi_generation_error) {
        FWK_LOG_WARN(
            MOD_NAME
            "PPI_ERROR reports SGI generation error; no recovery required.");
        return FWK_SUCCESS;
    }

    if (core >= gic_ctx->gicr_count) {
        FWK_LOG_WARN(MOD_NAME "PPI_ERROR MISC0 reports invalid core %u.", core);
        return FWK_E_DATA;
    }

    clean_state = &clean_config->gicr[core];
    sgi_regs = GICR_SGI_REGS(gic_ctx->gicr_base[core]);

    /*
     * ERR8MISC0 identifies one affected PPI location. Include any additional
     * PPI error bits already reported by the Redistributor so all pending PPI
     * RAM errors for this core are cleared in one recovery pass.
     */
    active_err_bits = gic_ctx->gicr_regs_snapshot.ISERRR0[core];
    active_err_bits_e = gic_ctx->gicr_regs_snapshot.ISERRR1E[core];

    if (ppi_block == 0x00) {
        active_err_bits |= 0x01U << (GICR_PPI_INTID_BASE + offset);
    } else {
        active_err_bits_e |= 0x01U << offset;
    }

    /*
     * The TRM allows clearing PPI RAM errors either by rewriting the affected
     * priority fields or by writing the error bits to GICR_ICERRR. We use the
     * clear register first, then restore the intended priority programming
     * captured during init.
     */
    if (active_err_bits != 0x00) {
        sgi_regs->ICERRR0 = active_err_bits;
        if ((sgi_regs->ISERRR0 & active_err_bits) != 0x00) {
            FWK_LOG_WARN(
                MOD_NAME "Failed to clear GICR%u_ISERRR0 bits 0x%x.",
                core,
                active_err_bits);
            return FWK_E_DEVICE;
        }
    }

    if ((clean_state->extended_ppi_supported) && (active_err_bits_e != 0x00)) {
        sgi_regs->ICERRR1E = active_err_bits_e;
        if ((sgi_regs->ISERRR1E & active_err_bits_e) != 0x00) {
            FWK_LOG_WARN(
                MOD_NAME "Failed to clear GICR%u_ISERRR1E bits 0x%x.",
                core,
                active_err_bits_e);
            return FWK_E_DEVICE;
        }
    }

    for (priority_idx = 0x00; priority_idx < GICR_IPRIORITYR_COUNT;
         ++priority_idx) {
        sgi_regs->IPRIORITYR[priority_idx] =
            clean_state->ipriorityr[priority_idx];
    }

    if (clean_state->extended_ppi_supported) {
        sgi_regs->IPRIORITYR_E = clean_state->ipriorityr_e;
    }

    FWK_LOG_INFO(
        MOD_NAME
        "Recovered PPI RAM errors for GICR%u, ISERRR0=0x%x ISERRR1E=0x%x.",
        core,
        active_err_bits,
        active_err_bits_e);

    return FWK_SUCCESS;
}
