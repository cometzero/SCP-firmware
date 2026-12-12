/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#include "internal/gic_720ae/gic_720ae_gicd_defs.h"
#include "internal/gic_720ae/gic_720ae_ras_handler.h"
#include "internal/gic_720ae/gic_720ae_spi_error_recovery.h"
#include "internal/ras_defines.h"

#include <fwk_log.h>
#include <fwk_math.h>
#include <fwk_status.h>

#include <stdbool.h>

#define GICD_ESPI_BASE_INTID 4096U

static void get_gicd_spi_error_location(
    uint32_t spi_id,
    bool *is_extended,
    uint32_t *reg_index,
    uint32_t *bit_mask);

static void disable_interrupts(
    struct gicd_regs *gicd_regs,
    bool is_extended,
    uint32_t interrupt_reg_idx,
    uint32_t active_err_bits);

static int32_t clear_error_bits(
    struct gicd_regs *gicd_regs,
    bool is_extended,
    uint32_t err_reg_idx,
    uint32_t active_err_bits);

static int32_t wait_for_gicd_write_completion(struct gicd_regs *gicd_regs);

static void restore_interrupt_state(
    struct gicd_regs *gicd_regs,
    bool is_extended,
    uint32_t interrupt_reg_idx,
    const struct gicd_interrupt_clean_state *clean_state);

static void finalize_interrupt_recovery(
    struct gicd_regs *gicd_regs,
    bool is_extended,
    uint32_t interrupt_reg_idx,
    uint32_t active_err_bits,
    const struct gicd_interrupt_clean_state *clean_state);

static uint32_t gicd_get_spi_id_width(uintptr_t gicd_base);

static uint32_t gicd_get_spi_intid(uint32_t spi_id);

#define GICD_RWP_POLL_LIMIT 1000000

int32_t handle_gic_720ae_spi_error_recovery(const struct gic_context *gic_ctx)
{
    bool is_extended;
    const struct gicd_interrupt_clean_config *clean_config;
    const struct gicd_interrupt_clean_state *clean_state;
    uint32_t active_err_bits;
    uint32_t bit_mask;
    uint32_t error_reg_index;
    uint32_t clean_reg_index;
    uint32_t interrupt_reg_index;
    uint32_t spi_id;
    uint32_t spi_id_num_bits;
    int32_t status;

    if ((gic_ctx == NULL) || (gic_ctx->gicd_regs == NULL) ||
        (gic_ctx->gict_regs == NULL)) {
        FWK_LOG_WARN(MOD_NAME
                     "handle_gic_720ae_spi_error_recovery NULL parameter");
        return FWK_E_PARAM;
    }

    clean_config = &gic_ctx->clean_config.gicd;

    /* step 1:
     * 1. read the error record and determine the affected SPI.
     * 2. ID, bits[log2(SPIs) − 1:0]
     * 3. mask the spi_id_num_bits and extract the spi id */
    spi_id_num_bits = gicd_get_spi_id_width(gic_ctx->gicd_base);
    spi_id =
        (uint32_t)(gic_ctx->gict_regs_snapshot.err_regs[2].ERRXMISC0 & ((0x01 << spi_id_num_bits) - 0x01));

    /* step 2: decode the SPI into the matching ICERRR/ICERRR_E bank and bit. */
    get_gicd_spi_error_location(
        spi_id, &is_extended, &error_reg_index, &bit_mask);

    if (error_reg_index >= GICD_NUM_ERR_STATUS) {
        FWK_LOG_WARN(MOD_NAME
                     "handle_gic_720ae_spi_error_recovery reg_index is larger "
                     "then GICD_NUM_ERR_STATUS");
        return FWK_E_PARAM;
    }
    /* step 3: read the captured interrupt error bits for the decoded bank. */
    active_err_bits = is_extended ?
        gic_ctx->gicd_regs_snapshot.ICERRR_E[error_reg_index] :
        gic_ctx->gicd_regs_snapshot.ICERRR[error_reg_index];

    /* step 4: verify that the decoded SPI is present in the error snapshot. */
    if ((active_err_bits & bit_mask) == 0x00U) {
        FWK_LOG_WARN(
            MOD_NAME
            "SPI_ERROR reported SPI ID %u (INTID %u), but expected %s%u bit "
            "mask "
            "0x%x is not set.",
            spi_id,
            gicd_get_spi_intid(spi_id),
            is_extended ? "ICERRR_E" : "ICERRR",
            error_reg_index,
            bit_mask);
        return FWK_E_DATA;
    }

    /*
     * The error-status bank includes the model workaround below. Keep it
     * separate from the zero-based clean-state index and interrupt bank.
     */
#if (APOLLO_FVP_PLATFORM_VARIANT == APOLLO_FVP_VARIANT_RTL)
    clean_reg_index =
        (is_extended ? spi_id - GICD_NORMAL_SPI_COUNT : spi_id) / 32U;
    interrupt_reg_index = clean_reg_index + (is_extended ? 0U : 1U);
#else
    clean_reg_index = error_reg_index;
    interrupt_reg_index = error_reg_index;
#endif

    /* step 5: select the saved clean state for the affected bank. */
    clean_state = is_extended ? &clean_config->extended[clean_reg_index] :
                                &clean_config->normal[clean_reg_index];
    if (clean_state->valid == false) {
        FWK_LOG_WARN(
            MOD_NAME "SPI_ERROR clean state is invalid for %s%u.",
            is_extended ? "ICERRR_E" : "ICERRR",
            error_reg_index);
        return FWK_E_PARAM;
    }
    /* step 6: disable the affected interrupt bits before clearing the error. */
    disable_interrupts(
        gic_ctx->gicd_regs, is_extended, interrupt_reg_index, active_err_bits);

    /* step 7: clear the interrupt error bits reported by the snapshot. */
    status = clear_error_bits(
        gic_ctx->gicd_regs, is_extended, error_reg_index, active_err_bits);
    if (status != FWK_SUCCESS) {
        FWK_LOG_WARN(MOD_NAME "clear_error_bits failed");
        return FWK_E_DATA;
    }

    /* step 8: restore the interrupt group, config, and access-control state. */
    restore_interrupt_state(
        gic_ctx->gicd_regs, is_extended, interrupt_reg_index, clean_state);

    /* steps 9-11: clear pending/active state and restore interrupt enables. */
    finalize_interrupt_recovery(
        gic_ctx->gicd_regs,
        is_extended,
        interrupt_reg_index,
        active_err_bits,
        clean_state);

    /* step 12: recovery writes are complete; proceed to the final status check.
     */

    /* step 13:
     * recheck the error record after recovery to ensure no new errors remain.
     */
    if ((gic_ctx->gict_regs->ERRGSR & (1ULL << 2U)) != 0x00) {
        FWK_LOG_WARN(
            MOD_NAME "SPI_ERROR remains pending after SPI %u recovery GSR=%lu.",
            gicd_get_spi_intid(spi_id),
            gic_ctx->gict_regs->ERRGSR);
    }

    return FWK_SUCCESS;
}

static uint32_t gicd_get_spi_id_width(uintptr_t gicd_base)
{
    struct gicd_regs *gicd_regs;
    uint32_t spi_count;

    gicd_regs = (struct gicd_regs *)gicd_base;
    if ((gicd_regs->TYPER & GICD_TYPER_ESPI) != 0U) {
        /*
         * Per the GIC-720AE spec, when ESPI==1 the ITLinesNumber field is
         * fixed to 0x1E and no longer reports the full SPI count.
         */
        spi_count = GICD_TOTAL_SPI_COUNT;
    } else {
        spi_count = GICD_TYPER_MAX_SPI_INTID(gicd_regs->TYPER) -
            GICD_SPI_BASE_INTID + 1U;
    }

    /*
     * SPI_ERROR encodes the SPI ID in bits[log2(SPIs)-1:0]. For configurations
     * where the SPI count is not a power of two, use the smallest width that
     * still covers the full SPI range. When ESPI==1, use the full normal +
     * extended SPI count rather than ITLinesNumber.
     */
    return fwk_math_log2(spi_count - 1U) + 1;
}

static uint32_t gicd_get_spi_intid(uint32_t spi_id)
{
#if (APOLLO_FVP_PLATFORM_VARIANT == APOLLO_FVP_VARIANT_RTL)
    if (spi_id < GICD_NORMAL_SPI_COUNT) {
#else
    if (spi_id <= GICD_NORMAL_SPI_COUNT) {
#endif
        return GICD_SPI_BASE_INTID + spi_id;
    }

#if (APOLLO_FVP_PLATFORM_VARIANT == APOLLO_FVP_VARIANT_RTL)
    return GICD_ESPI_BASE_INTID + (spi_id - GICD_NORMAL_SPI_COUNT);
#else
    return GICD_ESPI_BASE_INTID + spi_id;
#endif
}

static void get_gicd_spi_error_location(
    uint32_t spi_id,
    bool *is_extended,
    uint32_t *reg_index,
    uint32_t *bit_mask)
{
    uint32_t intid;

#if (APOLLO_FVP_PLATFORM_VARIANT == APOLLO_FVP_VARIANT_RTL)
    if (spi_id < GICD_NORMAL_SPI_COUNT) {
#else
    if (spi_id <= GICD_NORMAL_SPI_COUNT) {
#endif
        intid = gicd_get_spi_intid(spi_id);
        *is_extended = false;
        *reg_index = intid / 0x20;
        *bit_mask = (1U << (intid % 0x20));
        /*
         * Temporary FVP workaround:
         * The architectural decode maps SPI_ERRORMISC0 ID 2 to INTID 34, which
         * is GICD_ICERRR1 bit 2. Current FVP runs report the active status in
         * GICD_ICERRR2 bit 2 instead. Apply the observed +1 block shift for
         * normal SPI ICERRR matching until the model behavior is resolved.
         */
        *reg_index += 1U;
    } else {
        *is_extended = true;
        /*
         * Temporary FVP workaround:
         * Extended SPI errors are reported in the ICERRR_E bank using the
         * raw SPI ID bit position. For example, SPI_ERRORMISC0 ID 962 is
         * reported as GICD_ICERRR1E bit 2.
         */
        *reg_index = (spi_id / 0x20) - 29U;
        *bit_mask = (1U << (spi_id % 0x20));
    }
}

static void disable_interrupts(
    struct gicd_regs *gicd_regs,
    bool is_extended,
    uint32_t interrupt_reg_idx,
    uint32_t active_err_bits)
{
    if (!is_extended) {
        gicd_regs->ICENABLER[interrupt_reg_idx] = active_err_bits;
    } else {
        gicd_regs->ICENABLER_E[interrupt_reg_idx] = active_err_bits;
    }
}

static int32_t clear_error_bits(
    struct gicd_regs *gicd_regs,
    bool is_extended,
    uint32_t err_reg_idx,
    uint32_t active_err_bits)
{
    uint32_t ctlr;
    volatile uint32_t *icerr_reg;

    icerr_reg = (is_extended == false) ? &gicd_regs->ICERRR[err_reg_idx] :
                                         &gicd_regs->ICERRR_E[err_reg_idx];

    /*
     * Write 1 to the GICD_ICERRRn bits found in the snapshot. This clears the
     * interrupt error and reverts the corresponding GICD_IGROUPRn,
     * GICD_IGRPMODRn, GICD_ICFGRn, and GICD_NSACRn bits to defaults.
     */
    *icerr_reg = active_err_bits;

    if (wait_for_gicd_write_completion(gicd_regs) == FWK_SUCCESS) {
        /* Read GICD_ICERRRn, to check that the error has cleared. */
        if ((*icerr_reg & active_err_bits) == 0x00) {
            return FWK_SUCCESS;
        }
    }

    /*
     * If the error remains, clear all GICD_CTLR group enables to force SPIs
     * back to their owner chips, then retry the clear.
     */
    ctlr = gicd_regs->CTLR;
    gicd_regs->CTLR = ctlr &
        ~(GICD_CTLR_ENABLE_GROUP_0 | GICD_CTLR_ENABLE_GROUP_1NS |
          GICD_CTLR_ENABLE_GROUP_1S);

    /* If CTLR did not drain, restore the original state before returning. */
    if (wait_for_gicd_write_completion(gicd_regs) == FWK_E_TIMEOUT) {
        gicd_regs->CTLR = ctlr;
        return wait_for_gicd_write_completion(gicd_regs);
    }

    *icerr_reg = active_err_bits;

    (void)wait_for_gicd_write_completion(gicd_regs);

    /* Read GICD_ICERRRn, to check that the error has cleared. */
    if ((*icerr_reg & active_err_bits) != 0x00) {
        gicd_regs->CTLR = ctlr;
        return wait_for_gicd_write_completion(gicd_regs);
    }

    gicd_regs->CTLR = ctlr;
    if (wait_for_gicd_write_completion(gicd_regs) != FWK_SUCCESS) {
        return FWK_E_TIMEOUT;
    }

    FWK_LOG_INFO(
        MOD_NAME "GICD_ICERRR%u%s cleared successfully",
        err_reg_idx,
        is_extended ? "E" : "");

    return FWK_SUCCESS;
}

static int32_t wait_for_gicd_write_completion(struct gicd_regs *gicd_regs)
{
    for (uint32_t poll_count = 0x00; poll_count < GICD_RWP_POLL_LIMIT;
         ++poll_count) {
        if ((gicd_regs->CTLR & GICD_CTLR_RWP) == 0x00) {
            return FWK_SUCCESS;
        }
    }
    FWK_LOG_WARN(MOD_NAME "wait_for_gicd_write_completion failed with timeout");

    return FWK_E_TIMEOUT;
}

static void restore_interrupt_state(
    struct gicd_regs *gicd_regs,
    bool is_extended,
    uint32_t interrupt_reg_idx,
    const struct gicd_interrupt_clean_state *clean_state)
{
    if (is_extended == false) {
        gicd_regs->IGROUPR[interrupt_reg_idx] = clean_state->group;
        gicd_regs->IGRPMODR[interrupt_reg_idx] = clean_state->grpmod;
        gicd_regs->ICFGR[clean_state->cfg_idx0] = clean_state->icfgr0;
        gicd_regs->ICFGR[clean_state->cfg_idx1] = clean_state->icfgr1;
        gicd_regs->NSACR[clean_state->nsacr_idx0] = clean_state->nsacr0;
        gicd_regs->NSACR[clean_state->nsacr_idx1] = clean_state->nsacr1;
    } else {
        gicd_regs->IGROUPR_E[interrupt_reg_idx] = clean_state->group;
        gicd_regs->IGRPMODR_E[interrupt_reg_idx] = clean_state->grpmod;
        gicd_regs->ICFGR_E[clean_state->cfg_idx0] = clean_state->icfgr0;
        gicd_regs->ICFGR_E[clean_state->cfg_idx1] = clean_state->icfgr1;
        gicd_regs->NSACR_E[clean_state->nsacr_idx0] = clean_state->nsacr0;
        gicd_regs->NSACR_E[clean_state->nsacr_idx1] = clean_state->nsacr1;
    }
}

static void finalize_interrupt_recovery(
    struct gicd_regs *gicd_regs,
    bool is_extended,
    uint32_t interrupt_reg_idx,
    uint32_t active_err_bits,
    const struct gicd_interrupt_clean_state *clean_state)
{
    if (!is_extended) {
        gicd_regs->ICPENDR[interrupt_reg_idx] = active_err_bits;
        gicd_regs->ICACTIVER[interrupt_reg_idx] = active_err_bits;
        gicd_regs->ISENABLER[interrupt_reg_idx] =
            clean_state->enable_bits & active_err_bits;
    } else {
        gicd_regs->ICPENDR_E[interrupt_reg_idx] = active_err_bits;
        gicd_regs->ICACTIVER_E[interrupt_reg_idx] = active_err_bits;
        gicd_regs->ISENABLER_E[interrupt_reg_idx] =
            clean_state->enable_bits & active_err_bits;
    }
}
