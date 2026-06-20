/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#include "internal/gic_720ae/gic_720ae_context.h"
#include "internal/gic_720ae/gic_720ae_gicr_defs.h"
#include "internal/ras_defines.h"
#include "mod_ras_handlers.h"

#include <fwk_log.h>
#include <fwk_macros.h>
#include <fwk_math.h>
#include <fwk_status.h>

#include <stdatomic.h>
#include <string.h>

#define LSB_GET(value) ((value) & -(value))

#define GIC_720AE_CONTEXT_COUNT        0x02
#define GICD_INTIDS_PER_ERR_STATUS_REG 0x20U
#define GICD_INTIDS_PER_CONFIG_REG     0x10U

#define AP_GICR_BASE_VIEW0_RC(cluster, core) \
    (AP_GICR_BASE_VIEW0_0_0 + \
     ((((cluster)*GIC_720AE_AP_CORES_PER_CLUSTER) + (core)) * AP_GICR_SIZE))

static const uintptr_t si_gicr_base_view0[] = {
    SI0_GICR_BASE_VIEW0_0_0, SI0_GICR_BASE_VIEW0_1_0, SI0_GICR_BASE_VIEW0_1_1,
    SI0_GICR_BASE_VIEW0_1_2, SI0_GICR_BASE_VIEW0_1_3,
};

static uintptr_t get_gict_base(uintptr_t gic_base);

static uintptr_t get_gicd_base(uintptr_t gic_base);

static uint8_t get_gicr_count(uintptr_t gic_base);

static uintptr_t get_gicr_base(uintptr_t gic_base, uint8_t index);

static void save_spi_error_interrupt_state(
    struct gicd_regs *gicd_regs,
    bool is_extended,
    uint32_t err_reg_idx,
    struct gicd_interrupt_clean_state *clean_state);

static void save_spi_interrupts_state(struct gic_context *gic_ctx);

static void save_sgi_interrupts_state(struct gic_context *gic_ctx);
static void save_ppi_interrupts_state(struct gic_context *gic_ctx);

static void clear_gict_err_record_status(
    volatile struct gict_err_record_regs *err_record);

static struct gic_context gic_720ae_context_arr[GIC_720AE_CONTEXT_COUNT] = {
    0
};

struct gic_context *gic_720ae_context_start(uintptr_t gic_base)
{
    struct gic_context *gic_ctx = NULL;
    uint32_t idx;

    /* check if a the context for the specific gic base was already initalized*/
    gic_ctx = gic_720ae_context_get(gic_base);
    if (gic_ctx != NULL)
        return gic_ctx;

    for (idx = 0x00; idx < FWK_ARRAY_SIZE(gic_720ae_context_arr); ++idx) {
        if (gic_720ae_context_arr[idx].initialized == false) {
            gic_ctx = &gic_720ae_context_arr[idx];
            break;
        }
    }

    if (idx == FWK_ARRAY_SIZE(gic_720ae_context_arr)) {
        FWK_LOG_WARN(MOD_NAME "no free GIC context for base 0x%lx", gic_base);
        return NULL;
    }

    memset(gic_ctx, 0, sizeof(*gic_ctx));

    gic_ctx->gict_base = get_gict_base(gic_base);
    gic_ctx->gicd_base = get_gicd_base(gic_base);
    gic_ctx->gicr_count = get_gicr_count(gic_base);

    if ((gic_ctx->gict_base == 0x00) || (gic_ctx->gicd_base == 0x00)) {
        FWK_LOG_WARN(MOD_NAME "invalid GIC base 0x%lx", gic_base);
        return NULL;
    }

    gic_ctx->gict_regs = (struct gict_regs *)gic_ctx->gict_base;
    gic_ctx->gicd_regs = (struct gicd_regs *)gic_ctx->gicd_base;

    for (idx = 0x00; idx < gic_ctx->gicr_count; ++idx) {
        gic_ctx->gicr_base[idx] = get_gicr_base(gic_base, (uint8_t)idx);
    }
    save_spi_interrupts_state(gic_ctx);
    save_sgi_interrupts_state(gic_ctx);
    save_ppi_interrupts_state(gic_ctx);

    /* Initialize error record controls. */
    for (idx = 0; idx < NUM_OF_ERROR_RECORDS_MAX; ++idx) {
        gic_ctx->gict_regs->err_regs[idx].ERRXCTLR =
            (GICT_ERR_CTLR_ED | GICT_ERR_CTLR_UI | GICT_ERR_CTLR_FI |
             GICT_ERR_CTLR_CFI);
    }

    /* No need to set ERRIRQCR0/1*/

    gic_720ae_context_set_state(gic_ctx, GIC_720AE_RAS_STATE_IDLE);
    gic_ctx->initialized = true;

    return gic_ctx;
}

struct gic_context *gic_720ae_context_get(uintptr_t gic_base)
{
    for (uint32_t idx = 0x00; idx < FWK_ARRAY_SIZE(gic_720ae_context_arr);
         ++idx) {
        if ((gic_720ae_context_arr[idx].initialized == true) &&
            (gic_720ae_context_arr[idx].gict_base == get_gict_base(gic_base))) {
            return &gic_720ae_context_arr[idx];
        }
    }
    return NULL;
}

enum gic_720ae_ras_state gic_720ae_context_get_state(
    const struct gic_context *gic_ctx)
{
    if (gic_ctx == NULL) {
        return GIC_720AE_RAS_STATE_UNINITIALIZED;
    }

    return __atomic_load_n(&gic_ctx->ras_state, __ATOMIC_SEQ_CST);
}

void gic_720ae_context_set_state(
    struct gic_context *gic_ctx,
    enum gic_720ae_ras_state state)
{
    if (gic_ctx != NULL) {
        __atomic_store_n(&gic_ctx->ras_state, state, __ATOMIC_SEQ_CST);
    }
}

int32_t gic_720ae_context_take_snapshot_and_clear_status(
    struct gic_context *gic_ctx,
    bool *proc_in_progress)
{
    struct gicr_sgi_regs *sgi_regs;
    uint64_t pending;
    uint32_t idx;
    uint32_t record_id;

    if (gic_ctx == NULL) {
        FWK_LOG_WARN(MOD_NAME "gic_ctx is NULL");
        return FWK_E_PARAM;
    }

    if (proc_in_progress == NULL) {
        FWK_LOG_WARN(MOD_NAME "proc_in_progress is NULL");
        return FWK_E_PARAM;
    }

    *proc_in_progress =
        (gic_720ae_context_get_state(gic_ctx) != GIC_720AE_RAS_STATE_IDLE);
    if (*proc_in_progress == true) {
        FWK_LOG_WARN(MOD_NAME "RAS state is not idle");
        return FWK_SUCCESS;
    }

    for (idx = 0x00; idx < FWK_ARRAY_SIZE(gic_ctx->gict_regs_snapshot.err_regs);
         ++idx) {
        gic_ctx->gict_regs_snapshot.err_regs[idx].ERRXCTLR =
            gic_ctx->gict_regs->err_regs[idx].ERRXCTLR;
        gic_ctx->gict_regs_snapshot.err_regs[idx].ERRXSTATUS =
            gic_ctx->gict_regs->err_regs[idx].ERRXSTATUS;
        gic_ctx->gict_regs_snapshot.err_regs[idx].ERRXADDR =
            gic_ctx->gict_regs->err_regs[idx].ERRXADDR;
        gic_ctx->gict_regs_snapshot.err_regs[idx].ERRXMISC0 =
            gic_ctx->gict_regs->err_regs[idx].ERRXMISC0;
        gic_ctx->gict_regs_snapshot.err_regs[idx].ERRXMISC1 =
            gic_ctx->gict_regs->err_regs[idx].ERRXMISC1;
    }

    gic_ctx->gict_regs_snapshot.ERRGSR = gic_ctx->gict_regs->ERRGSR;
    gic_ctx->gicd_regs_snapshot.TYPER = gic_ctx->gicd_regs->TYPER;

    for (idx = 0x00; idx < GICD_NUM_ERR_STATUS; ++idx) {
        gic_ctx->gicd_regs_snapshot.ICERRR[idx] =
            gic_ctx->gicd_regs->ICERRR[idx];
        gic_ctx->gicd_regs_snapshot.ICERRR_E[idx] =
            gic_ctx->gicd_regs->ICERRR_E[idx];
    }

    for (idx = 0x00; idx < gic_ctx->gicr_count; ++idx) {
        sgi_regs = GICR_SGI_REGS(gic_ctx->gicr_base[idx]);
        gic_ctx->gicr_regs_snapshot.ICDERRR[idx] = sgi_regs->ICDERRR;
        gic_ctx->gicr_regs_snapshot.ISERRR0[idx] = sgi_regs->ISERRR0;
        gic_ctx->gicr_regs_snapshot.ISERRR1E[idx] = sgi_regs->ISERRR1E;
    }

    pending = gic_ctx->gict_regs_snapshot.ERRGSR;
    if (pending == 0x00) {
        FWK_LOG_WARN(MOD_NAME
                     "GIC RAS event arrived with no active GICT records");
        return FWK_SUCCESS;
    }

    while (pending != 0x00) {
        record_id = fwk_math_log2(LSB_GET(pending));
        clear_gict_err_record_status(&gic_ctx->gict_regs->err_regs[record_id]);

        pending &= pending - 0x01;
    }

    gic_720ae_context_set_state(gic_ctx, GIC_720AE_RAS_STATE_SNAPSHOT_READY);

    return FWK_SUCCESS;
}

static uintptr_t get_gict_base(uintptr_t gic_base)
{
    if (gic_base == SI0_GIC_BASE) {
        return SI0_GICT_BASE;
    }

    if (gic_base == SI0_ATW6_AP_GIC_BASE) {
        return SI0_ATW6_AP_GICT_BASE;
    }

    return 0x00;
}

static uintptr_t get_gicd_base(uintptr_t gic_base)
{
    if (gic_base == SI0_GIC_BASE) {
        return SI0_GICD_BASE;
    }

    if (gic_base == SI0_ATW6_AP_GIC_BASE) {
        return SI0_ATW6_AP_GICD_BASE;
    }

    return 0x00;
}

static uint8_t get_gicr_count(uintptr_t gic_base)
{
    struct gicd_regs *gicd_regs;

    if (gic_base == SI0_GIC_BASE) {
        gicd_regs = (struct gicd_regs *)get_gicd_base(gic_base);
        /* get the number of the views and according to that return the correct
         * value */
        if ((gicd_regs != NULL) &&
            ((gicd_regs->CFGID & GICD_CFGID_VIEW) != 0U)) {
            return GIC_720AE_SI_GICR_COUNT_MULTI_VIEW;
        }

        return GIC_720AE_SI_GICR_COUNT_SINGLE_VIEW;
    }

    if (gic_base == SI0_ATW6_AP_GIC_BASE) {
        return GIC_720AE_AP_GICR_COUNT;
    }

    return 0x00;
}

static uintptr_t get_gicr_base(uintptr_t gic_base, uint8_t index)
{
    if (gic_base == SI0_GIC_BASE) {
        if (index < FWK_ARRAY_SIZE(si_gicr_base_view0)) {
            return si_gicr_base_view0[index];
        }

        return 0x00;
    }

    return AP_GICR_BASE_VIEW0_RC(
        index / GIC_720AE_AP_CORES_PER_CLUSTER,
        index % GIC_720AE_AP_CORES_PER_CLUSTER);
}

static void clear_gict_err_record_status(
    volatile struct gict_err_record_regs *err_record)
{
    uint64_t status;

    if (err_record == NULL) {
        return;
    }

    status = err_record->ERRXSTATUS;
    if (status == 0x00) {
        return;
    }

    /*
     * GICT ERRXSTATUS must be cleared in order: overflow first, then the
     * uncorrected or corrected error status, then the remaining status bits.
     */
    if ((status & GICT_ERR_STATUS_OF) != 0x00) {
        err_record->ERRXSTATUS = GICT_ERR_STATUS_OF;
    }

    if ((status & GICT_ERR_STATUS_UR) != 0x00) {
        err_record->ERRXSTATUS = GICT_ERR_STATUS_UR;
    } else if ((status & GICT_ERR_STATUS_CE_MASK) != 0x00) {
        err_record->ERRXSTATUS = status & GICT_ERR_STATUS_CE_MASK;
    }

    status &=
        ~(GICT_ERR_STATUS_OF | GICT_ERR_STATUS_UR | GICT_ERR_STATUS_CE_MASK);
    if (status != 0x00) {
        err_record->ERRXSTATUS = status;
    }
}

static void save_spi_interrupts_state(struct gic_context *gic_ctx)
{
    if (gic_ctx == NULL) {
        FWK_LOG_WARN(MOD_NAME "gic_ctx is NULL");
        return;
    }

    for (uint32_t idx = 0x00; idx < GICD_NUM_ERR_STATUS; ++idx) {
        save_spi_error_interrupt_state(
            gic_ctx->gicd_regs,
            false,
            idx,
            &gic_ctx->clean_config.gicd.normal[idx]);

        save_spi_error_interrupt_state(
            gic_ctx->gicd_regs,
            true,
            idx,
            &gic_ctx->clean_config.gicd.extended[idx]);
    }
}

static void save_spi_error_interrupt_state(
    struct gicd_regs *gicd_regs,
    bool is_extended,
    uint32_t err_reg_idx,
    struct gicd_interrupt_clean_state *clean_state)
{
    uint32_t cfg_idx0;
    uint32_t cfg_idx1;
    uint32_t nsacr_idx0;
    uint32_t nsacr_idx1;
    uint32_t start_id;

    clean_state->valid = false;

    if (!is_extended) {
        start_id = GICD_SPI_BASE_INTID +
            (err_reg_idx * GICD_INTIDS_PER_ERR_STATUS_REG);
        cfg_idx0 = start_id / GICD_INTIDS_PER_CONFIG_REG;
        cfg_idx1 = cfg_idx0 + 0x01;
        nsacr_idx0 = start_id / GICD_INTIDS_PER_CONFIG_REG;
        nsacr_idx1 = nsacr_idx0 + 0x01;
        if ((cfg_idx1 >= GICD_NUM_ICFGR) || (nsacr_idx1 >= GICD_NUM_NSACR)) {
            return;
        }

        clean_state->cfg_idx0 = cfg_idx0;
        clean_state->cfg_idx1 = cfg_idx1;
        clean_state->nsacr_idx0 = nsacr_idx0;
        clean_state->nsacr_idx1 = nsacr_idx1;
        clean_state->group = gicd_regs->IGROUPR[err_reg_idx];
        clean_state->grpmod = gicd_regs->IGRPMODR[err_reg_idx];
        clean_state->enable_bits = gicd_regs->ISENABLER[err_reg_idx];
        clean_state->icfgr0 = gicd_regs->ICFGR[clean_state->cfg_idx0];
        clean_state->icfgr1 = gicd_regs->ICFGR[clean_state->cfg_idx1];
        clean_state->nsacr0 = gicd_regs->NSACR[clean_state->nsacr_idx0];
        clean_state->nsacr1 = gicd_regs->NSACR[clean_state->nsacr_idx1];
        clean_state->valid = true;
    } else {
        start_id = err_reg_idx * GICD_INTIDS_PER_ERR_STATUS_REG;
        cfg_idx0 = start_id / GICD_INTIDS_PER_CONFIG_REG;
        cfg_idx1 = cfg_idx0 + 0x01;
        nsacr_idx0 = start_id / GICD_INTIDS_PER_CONFIG_REG;
        nsacr_idx1 = nsacr_idx0 + 0x01;
        if ((cfg_idx1 >= GICD_NUM_ICFGR) || (nsacr_idx1 >= GICD_NUM_NSACR)) {
            return;
        }

        clean_state->cfg_idx0 = cfg_idx0;
        clean_state->cfg_idx1 = cfg_idx1;
        clean_state->nsacr_idx0 = nsacr_idx0;
        clean_state->nsacr_idx1 = nsacr_idx1;
        clean_state->group = gicd_regs->IGROUPR_E[err_reg_idx];
        clean_state->grpmod = gicd_regs->IGRPMODR_E[err_reg_idx];
        clean_state->enable_bits = gicd_regs->ISENABLER_E[err_reg_idx];
        clean_state->icfgr0 = gicd_regs->ICFGR_E[clean_state->cfg_idx0];
        clean_state->icfgr1 = gicd_regs->ICFGR_E[clean_state->cfg_idx1];
        clean_state->nsacr0 = gicd_regs->NSACR_E[clean_state->nsacr_idx0];
        clean_state->nsacr1 = gicd_regs->NSACR_E[clean_state->nsacr_idx1];
        clean_state->valid = true;
    }
}
static void save_sgi_interrupts_state(struct gic_context *gic_ctx)
{
    struct gicr_sgi_clean_config *clean_config;
    struct gicr_sgi_regs *sgi_regs;
    uintptr_t gicr_base;

    clean_config = &gic_ctx->clean_config.gicr_sgi;

    for (uint8_t idx = 0x00; idx < gic_ctx->gicr_count; ++idx) {
        gicr_base = gic_ctx->gicr_base[idx];
        if (gicr_base == 0x00) {
            FWK_LOG_WARN(MOD_NAME "Invalid GICR base for index %u", idx);
            continue;
        }

        sgi_regs = GICR_SGI_REGS(gicr_base);
        clean_config->gicr[idx].group = sgi_regs->IGROUPR0;
        clean_config->gicr[idx].grpmod = sgi_regs->IGRPMODR0;
        clean_config->gicr[idx].enable_bits = sgi_regs->ISENABLER0;
        clean_config->gicr[idx].nsacr = sgi_regs->NSACR;
    }
}

static void save_ppi_interrupts_state(struct gic_context *gic_ctx)
{
    struct gicr_ppi_clean_config *clean_config;
    struct gicr_sgi_regs *sgi_regs;
    uintptr_t gicr_base;
    uint32_t priority_idx;

    clean_config = &gic_ctx->clean_config.gicr_ppi;

    for (uint8_t idx = 0x00; idx < gic_ctx->gicr_count; ++idx) {
        gicr_base = gic_ctx->gicr_base[idx];
        if (gicr_base == 0x00) {
            FWK_LOG_WARN(MOD_NAME "Invalid GICR base for index %u", idx);
            continue;
        }

        sgi_regs = GICR_SGI_REGS(gicr_base);
        for (priority_idx = 0x00; priority_idx < GICR_IPRIORITYR_COUNT;
             ++priority_idx) {
            clean_config->gicr[idx].ipriorityr[priority_idx] =
                sgi_regs->IPRIORITYR[priority_idx];
        }
        clean_config->gicr[idx].ipriorityr_e = sgi_regs->IPRIORITYR_E;
    }
}
