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

#define GICT_SPI_ERROR_RECORD_ID 0x02U
#define GICT_SGI_ERROR_RECORD_ID 0x04U
#define GICT_PPI_ERROR_RECORD_ID 0x08U

#define GICT_SGI_RAM_ROW_CORE_COUNT 16U
#define GICT_SGI_ID_MASK            (GICT_SGI_RAM_ROW_CORE_COUNT - 1U)
#define GICT_SGI_MISC0_ADDRESS_MASK 0xFFFFU

#define GICT_PPI_MISC0_CORE_MASK   0x7FU
#define GICT_PPI_MISC0_SGI_INT_BIT (0x01U << 7)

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

static uint32_t get_gicd_spi_error_bank_count(uint32_t typer, bool is_extended);

static uint32_t get_gicd_spi_id_width(uint32_t typer);

static void get_gicd_spi_error_location(
    uint32_t spi_id,
    bool *is_extended,
    uint32_t *reg_index);

static bool gicr_supports_extended_ppi(uintptr_t gicr_base);

static void snapshot_gict_err_record(
    struct gic_context *gic_ctx,
    uint32_t record_id);

static void snapshot_gicd_spi_error_state(struct gic_context *gic_ctx);

static void snapshot_gicr_sgi_error_state(struct gic_context *gic_ctx);

static void snapshot_gicr_ppi_error_state(struct gic_context *gic_ctx);

static void snapshot_recovery_state_for_record(
    struct gic_context *gic_ctx,
    uint32_t record_id);

static void save_spi_interrupts_state(struct gic_context *gic_ctx);
static void save_sgi_interrupts_state(struct gic_context *gic_ctx);
static void save_ppi_interrupts_state(struct gic_context *gic_ctx);

static void clear_gict_err_record_status(
    volatile struct gict_err_record_regs *err_record);

static struct gic_context gic_720ae_context_arr[GIC_720AE_CONTEXT_COUNT] = {
    0
};

struct gic_context *gic_720ae_context_init(uintptr_t gic_base)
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

    /* No need to set ERRIRQCR0/1*/

    gic_720ae_context_set_state(gic_ctx, GIC_720AE_RAS_STATE_IDLE);
    gic_ctx->initialized = true;

    return gic_ctx;
}

int32_t gic_720ae_context_start(const struct gic_context *gic_ctx)
{
#if (APOLLO_FVP_PLATFORM_VARIANT == APOLLO_FVP_VARIANT_RTL)
    uint32_t devid;
#endif
    uint32_t record_count = NUM_OF_ERROR_RECORDS_MAX;

    if (gic_ctx == NULL) {
        FWK_LOG_WARN(MOD_NAME "gic_ctx is NULL");
        return FWK_E_PARAM;
    }

#if (APOLLO_FVP_PLATFORM_VARIANT == APOLLO_FVP_VARIANT_RTL)
    /* DEVID.NUM is the last implemented record index plus one. */
    devid =
        *(const volatile uint32_t *)(gic_ctx->gict_base + GICT_DEVID_OFFSET);
    record_count = devid & GICT_DEVID_NUM_MASK;
    if ((record_count == 0U) || (record_count > NUM_OF_ERROR_RECORDS_MAX)) {
        FWK_LOG_ERR(
            MOD_NAME " GICT base=0x%lx invalid DEVID=0x%08x",
            (unsigned long)gic_ctx->gict_base,
            devid);
        return FWK_E_DEVICE;
    }

    /* Accessing unimplemented records can itself generate a fault on RTL. */
#endif
    for (uint32_t idx = 0; idx < record_count; ++idx) {
        gic_ctx->gict_regs->err_regs[idx].ERRXCTLR =
            (GICT_ERR_CTLR_ED | GICT_ERR_CTLR_UI | GICT_ERR_CTLR_FI |
             GICT_ERR_CTLR_CFI);
    }

    return FWK_SUCCESS;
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
    uint64_t pending;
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

    gic_ctx->gict_regs_snapshot.ERRGSR = gic_ctx->gict_regs->ERRGSR;
    pending = gic_ctx->gict_regs_snapshot.ERRGSR;
    if (pending == 0x00) {
        FWK_LOG_WARN(MOD_NAME
                     "GIC RAS event arrived with no active GICT records");
        return FWK_SUCCESS;
    }

    while (pending != 0x00) {
        record_id = fwk_math_log2(LSB_GET(pending));

        snapshot_gict_err_record(gic_ctx, record_id);
        snapshot_recovery_state_for_record(gic_ctx, record_id);

        clear_gict_err_record_status(&gic_ctx->gict_regs->err_regs[record_id]);

        pending &= pending - 0x01;
    }

    gic_720ae_context_set_state(gic_ctx, GIC_720AE_RAS_STATE_SNAPSHOT_READY);

    return FWK_SUCCESS;
}

static void snapshot_gict_err_record(
    struct gic_context *gic_ctx,
    uint32_t record_id)
{
    gic_ctx->gict_regs_snapshot.err_regs[record_id].ERRXCTLR =
        gic_ctx->gict_regs->err_regs[record_id].ERRXCTLR;
    gic_ctx->gict_regs_snapshot.err_regs[record_id].ERRXSTATUS =
        gic_ctx->gict_regs->err_regs[record_id].ERRXSTATUS;
    gic_ctx->gict_regs_snapshot.err_regs[record_id].ERRXADDR =
        gic_ctx->gict_regs->err_regs[record_id].ERRXADDR;
    gic_ctx->gict_regs_snapshot.err_regs[record_id].ERRXMISC0 =
        gic_ctx->gict_regs->err_regs[record_id].ERRXMISC0;
    gic_ctx->gict_regs_snapshot.err_regs[record_id].ERRXMISC1 =
        gic_ctx->gict_regs->err_regs[record_id].ERRXMISC1;
}

static void snapshot_recovery_state_for_record(
    struct gic_context *gic_ctx,
    uint32_t record_id)
{
    switch (record_id) {
    case GICT_SPI_ERROR_RECORD_ID:
        snapshot_gicd_spi_error_state(gic_ctx);
        break;
    case GICT_SGI_ERROR_RECORD_ID:
        snapshot_gicr_sgi_error_state(gic_ctx);
        break;
    case GICT_PPI_ERROR_RECORD_ID:
        snapshot_gicr_ppi_error_state(gic_ctx);
        break;
    default:
        break;
    }
}

static void snapshot_gicd_spi_error_state(struct gic_context *gic_ctx)
{
    bool is_extended;
    uint32_t reg_index;
    uint32_t spi_id;
    uint32_t spi_id_mask;
    uint32_t spi_id_width;
    uint32_t typer;

    typer = gic_ctx->gicd_regs->TYPER;
    gic_ctx->gicd_regs_snapshot.TYPER = typer;

    spi_id_width = get_gicd_spi_id_width(typer);
    spi_id_mask = (0x01U << spi_id_width) - 0x01U;
    spi_id = (uint32_t)(
        gic_ctx->gict_regs_snapshot.err_regs[GICT_SPI_ERROR_RECORD_ID]
            .ERRXMISC0 &
        spi_id_mask);

    get_gicd_spi_error_location(spi_id, &is_extended, &reg_index);
    if (reg_index >= GICD_NUM_ERR_STATUS) {
        FWK_LOG_WARN(
            MOD_NAME "SPI_ERROR snapshot index %u is out of range.", reg_index);
        return;
    }

    if (is_extended) {
        if ((typer & GICD_TYPER_ESPI) == 0x00U) {
            FWK_LOG_WARN(MOD_NAME
                         "SPI_ERROR snapshot requested ESPI without support.");
            return;
        }

        gic_ctx->gicd_regs_snapshot.ICERRR_E[reg_index] =
            gic_ctx->gicd_regs->ICERRR_E[reg_index];
    } else {
        gic_ctx->gicd_regs_snapshot.ICERRR[reg_index] =
            gic_ctx->gicd_regs->ICERRR[reg_index];
    }
}

static void snapshot_gicr_sgi_error_state(struct gic_context *gic_ctx)
{
    struct gicr_sgi_regs *sgi_regs;
    uint32_t address;
    uint32_t idx;
    uint32_t row_end;
    uint32_t row_start;

    address = (uint32_t)(
        gic_ctx->gict_regs_snapshot.err_regs[GICT_SGI_ERROR_RECORD_ID]
            .ERRXMISC0 &
        GICT_SGI_MISC0_ADDRESS_MASK);
    row_start = (uint32_t)(address & ~GICT_SGI_ID_MASK);
    row_end = row_start + GICT_SGI_RAM_ROW_CORE_COUNT;

    for (idx = row_start; (idx < row_end) && (idx < gic_ctx->gicr_count);
         ++idx) {
        sgi_regs = GICR_SGI_REGS(gic_ctx->gicr_base[idx]);
        gic_ctx->gicr_regs_snapshot.ICDERRR[idx] = sgi_regs->ICDERRR;
    }
}

static void snapshot_gicr_ppi_error_state(struct gic_context *gic_ctx)
{
    struct gicr_sgi_regs *sgi_regs;
    uint32_t core;
    uint32_t data;
    bool is_sgi_generation_error;

    data =
        (uint32_t)gic_ctx->gict_regs_snapshot.err_regs[GICT_PPI_ERROR_RECORD_ID]
            .ERRXMISC0;
    core = data & GICT_PPI_MISC0_CORE_MASK;
    is_sgi_generation_error = (data & GICT_PPI_MISC0_SGI_INT_BIT) != 0x00U;

    if (is_sgi_generation_error) {
        return;
    }

    if (core >= gic_ctx->gicr_count) {
        FWK_LOG_WARN(MOD_NAME "PPI_ERROR snapshot invalid core %u.", core);
        return;
    }

    sgi_regs = GICR_SGI_REGS(gic_ctx->gicr_base[core]);
    gic_ctx->gicr_regs_snapshot.ISERRR0[core] = sgi_regs->ISERRR0;

    if (gicr_supports_extended_ppi(gic_ctx->gicr_base[core])) {
        gic_ctx->gicr_regs_snapshot.ISERRR1E[core] = sgi_regs->ISERRR1E;
    } else {
        gic_ctx->gicr_regs_snapshot.ISERRR1E[core] = 0x00U;
    }
}

static uint32_t get_gicd_spi_id_width(uint32_t typer)
{
    uint32_t spi_count;

    if ((typer & GICD_TYPER_ESPI) != 0x00U) {
        spi_count = GICD_TOTAL_SPI_COUNT;
    } else {
        spi_count =
            GICD_TYPER_MAX_SPI_INTID(typer) - GICD_SPI_BASE_INTID + 0x01U;
    }

    return fwk_math_log2(spi_count - 0x01U) + 0x01U;
}

static void get_gicd_spi_error_location(
    uint32_t spi_id,
    bool *is_extended,
    uint32_t *reg_index)
{
    uint32_t intid;

#if (APOLLO_FVP_PLATFORM_VARIANT == APOLLO_FVP_VARIANT_RTL)
    if (spi_id < GICD_NORMAL_SPI_COUNT) {
#else
    if (spi_id <= GICD_NORMAL_SPI_COUNT) {
#endif
        intid = GICD_SPI_BASE_INTID + spi_id;
        *is_extended = false;
        *reg_index = (intid / GICD_INTIDS_PER_ERR_STATUS_REG) + 0x01U;
    } else {
        *is_extended = true;
        *reg_index = (spi_id / GICD_INTIDS_PER_ERR_STATUS_REG) - 29U;
    }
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
        err_record->ERRXSTATUS = GICT_ERR_STATUS_CE_MASK;
    }

    status &=
        ~(GICT_ERR_STATUS_OF | GICT_ERR_STATUS_UR | GICT_ERR_STATUS_CE_MASK);
    if (status != 0x00) {
        err_record->ERRXSTATUS = status;
    }
}

static void save_spi_interrupts_state(struct gic_context *gic_ctx)
{
    uint32_t typer;
    uint32_t normal_spi_bank_count;
    uint32_t extended_spi_bank_count;

    if (gic_ctx == NULL) {
        FWK_LOG_WARN(MOD_NAME "gic_ctx is NULL");
        return;
    }

    typer = gic_ctx->gicd_regs->TYPER;
    normal_spi_bank_count = get_gicd_spi_error_bank_count(typer, false);
    extended_spi_bank_count = get_gicd_spi_error_bank_count(typer, true);

    for (uint32_t idx = 0x00; idx < normal_spi_bank_count; ++idx) {
        save_spi_error_interrupt_state(
            gic_ctx->gicd_regs,
            false,
            idx,
            &gic_ctx->clean_config.gicd.normal[idx]);
    }

    for (uint32_t idx = 0x00; idx < extended_spi_bank_count; ++idx) {
        save_spi_error_interrupt_state(
            gic_ctx->gicd_regs,
            true,
            idx,
            &gic_ctx->clean_config.gicd.extended[idx]);
    }
}

static uint32_t get_gicd_spi_error_bank_count(uint32_t typer, bool is_extended)
{
    uint32_t spi_count;
    uint32_t bank_count;

    if (is_extended) {
        if ((typer & GICD_TYPER_ESPI) == 0x00) {
            return 0x00;
        }

        return GICD_EXTENDED_SPI_COUNT / GICD_INTIDS_PER_ERR_STATUS_REG;
    }

    if ((typer & GICD_TYPER_ESPI) != 0x00) {
        spi_count = GICD_NORMAL_SPI_COUNT;
    } else {
        if (GICD_TYPER_MAX_SPI_INTID(typer) < GICD_SPI_BASE_INTID) {
            return 0x00;
        }

        spi_count =
            GICD_TYPER_MAX_SPI_INTID(typer) - GICD_SPI_BASE_INTID + 0x01;
    }

    bank_count = FWK_ALIGN_NEXT(spi_count, GICD_INTIDS_PER_ERR_STATUS_REG) /
        GICD_INTIDS_PER_ERR_STATUS_REG;

    return (bank_count > GICD_NUM_ERR_STATUS) ? GICD_NUM_ERR_STATUS :
                                                bank_count;
}

static bool gicr_supports_extended_ppi(uintptr_t gicr_base)
{
    struct gicr_rd_regs *rd_regs;
    uint64_t ppi_num;

    if (gicr_base == 0x00) {
        return false;
    }

    rd_regs = GICR_RD_REGS(gicr_base);
    ppi_num =
        (rd_regs->TYPER >> GICR_TYPER_PPI_NUM_SHIFT) & GICR_TYPER_PPI_NUM_MASK;

    return ppi_num != 0x00;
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
    uint32_t int_reg_idx;

    clean_state->valid = false;

    if (!is_extended) {
        start_id = GICD_SPI_BASE_INTID +
            (err_reg_idx * GICD_INTIDS_PER_ERR_STATUS_REG);
        /* Standard SPI banks follow the SGI/PPI register bank. */
#if (APOLLO_FVP_PLATFORM_VARIANT == APOLLO_FVP_VARIANT_RTL)
        int_reg_idx = start_id / GICD_INTIDS_PER_ERR_STATUS_REG;
#else
        int_reg_idx = err_reg_idx;
#endif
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
        clean_state->group = gicd_regs->IGROUPR[int_reg_idx];
        clean_state->grpmod = gicd_regs->IGRPMODR[int_reg_idx];
        clean_state->enable_bits = gicd_regs->ISENABLER[int_reg_idx];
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

        clean_config->gicr[idx].extended_ppi_supported =
            gicr_supports_extended_ppi(gicr_base);
        clean_config->gicr[idx].ipriorityr_e =
            clean_config->gicr[idx].extended_ppi_supported ?
            sgi_regs->IPRIORITYR_E :
            0x00;
    }
}
