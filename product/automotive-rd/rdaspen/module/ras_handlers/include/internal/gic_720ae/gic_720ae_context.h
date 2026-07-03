/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#ifndef GIC_720AE_CONTEXT_H
#define GIC_720AE_CONTEXT_H

#include "internal/gic_720ae/gic_720ae_gicd_defs.h"
#include "internal/gic_720ae/gic_720ae_gicr_defs.h"
#include "internal/gic_720ae/gic_720ae_gict_defs.h"
#include "si0_mmap.h"

#include <stdbool.h>
#include <stdint.h>

#define GIC_720AE_SI_GICR_COUNT_SINGLE_VIEW 1U
#define GIC_720AE_SI_GICR_COUNT_MULTI_VIEW  5U

#define GIC_720AE_AP_CORES_PER_CLUSTER \
    ((AP_GICR_BASE_VIEW0_1_0 - AP_GICR_BASE_VIEW0_0_0) / AP_GICR_SIZE)

#define GIC_720AE_AP_GICR_COUNT \
    (((AP_GICR_BASE_VIEW0_3_3 - AP_GICR_BASE_VIEW0_0_0) / AP_GICR_SIZE) + 1U)

#if (GIC_720AE_SI_GICR_COUNT_MULTI_VIEW > GIC_720AE_AP_GICR_COUNT)
#    define GIC_720AE_MAX_GICR_COUNT GIC_720AE_SI_GICR_COUNT_MULTI_VIEW
#else
#    define GIC_720AE_MAX_GICR_COUNT GIC_720AE_AP_GICR_COUNT
#endif

struct gict_snapshot {
    struct gict_err_record_regs err_regs[NUM_OF_ERROR_RECORDS_MAX];
    /* stores the active-record bitmap */
    uint64_t ERRGSR;
};

struct gicd_snapshot {
    /* SPI_ERROR recovery needs GICD configuration info, especially SPI/ESPI
     * capability */
    uint32_t TYPER;
    /* SPI error bitmap snapshot Normal*/
    uint32_t ICERRR[GICD_NUM_ERR_STATUS];
    /* SPI error bitmap snapshot Extended*/
    uint32_t ICERRR_E[GICD_NUM_ERR_STATUS];
};

struct gicr_snapshot {
    /* stores one SGI error bitmap per Redistributor */
    uint32_t ICDERRR[GIC_720AE_MAX_GICR_COUNT];
    /* stores one PPI error bitmap per Redistributor */
    uint32_t ISERRR0[GIC_720AE_MAX_GICR_COUNT];
    uint32_t ISERRR1E[GIC_720AE_MAX_GICR_COUNT];
};

/* stores the clean/default GICD programming for one 32-SPI error block. */
struct gicd_interrupt_clean_state {
    bool valid;
    uint32_t cfg_idx0;
    uint32_t cfg_idx1;
    uint32_t nsacr_idx0;
    uint32_t nsacr_idx1;
    uint32_t icfgr0;
    uint32_t icfgr1;
    uint32_t enable_bits;
    uint32_t group;
    uint32_t grpmod;
    uint32_t nsacr0;
    uint32_t nsacr1;
};

/* stores the clean GICD interrupt state for all SPI error blocks. */
struct gicd_interrupt_clean_config {
    struct gicd_interrupt_clean_state normal[GICD_NUM_ERR_STATUS];
    struct gicd_interrupt_clean_state extended[GICD_NUM_ERR_STATUS];
};

struct gicr_sgi_clean_state {
    uint32_t enable_bits;
    uint32_t group;
    uint32_t grpmod;
    uint32_t nsacr;
};
struct gicr_sgi_clean_config {
    struct gicr_sgi_clean_state gicr[GIC_720AE_MAX_GICR_COUNT];
};

struct gicr_ppi_clean_state {
    bool extended_ppi_supported;
    uint32_t ipriorityr[GICR_IPRIORITYR_COUNT];
    uint32_t ipriorityr_e;
};

struct gicr_ppi_clean_config {
    struct gicr_ppi_clean_state gicr[GIC_720AE_MAX_GICR_COUNT];
};

struct gic_context_clean_config {
    struct gicd_interrupt_clean_config gicd;
    struct gicr_sgi_clean_config gicr_sgi;
    struct gicr_ppi_clean_config gicr_ppi;
};

enum gic_720ae_ras_state {
    GIC_720AE_RAS_STATE_UNINITIALIZED = 0,
    GIC_720AE_RAS_STATE_IDLE,
    GIC_720AE_RAS_STATE_SNAPSHOT_READY,
    GIC_720AE_RAS_STATE_PROCESSING,
};

struct gic_context {
    bool initialized;
    enum gic_720ae_ras_state ras_state;
    uintptr_t gict_base;
    uintptr_t gicd_base;
    uintptr_t gicr_base[GIC_720AE_MAX_GICR_COUNT];
    struct gict_regs *gict_regs;
    struct gicd_regs *gicd_regs;
    uint8_t gicr_count;
    struct gict_snapshot gict_regs_snapshot;
    struct gicd_snapshot gicd_regs_snapshot;
    struct gicr_snapshot gicr_regs_snapshot;
    struct gic_context_clean_config clean_config;
};

/*!
 * \brief Initialize the GIC context for a GIC base address.
 *
 * \param gic_base GIC base address.
 *
 * \return Pointer to the matching GIC context, or NULL on failure.
 */
struct gic_context *gic_720ae_context_init(uintptr_t gic_base);

/*!
 * \brief start gic context  .
 *
 * \param gic_ctx GIC context.
 *
 * \retval < 0 on failure
 */
int32_t gic_720ae_context_start(const struct gic_context *gic_ctx);

/*!
 * \brief Get the GIC context matching a GIC base address.
 *
 * \param gic_base GIC base address.
 *
 * \return Pointer to the matching GIC context, or NULL if not found.
 */
struct gic_context *gic_720ae_context_get(uintptr_t gic_base);

/*!
 * \brief Get the current GIC RAS state.
 *
 * \param gic_ctx GIC context.
 *
 * \return Current RAS state, or UNINITIALIZED if the context is NULL.
 */
enum gic_720ae_ras_state gic_720ae_context_get_state(
    const struct gic_context *gic_ctx);

/*!
 * \brief Set the GIC RAS state.
 *
 * \param gic_ctx GIC context.
 * \param state New RAS state.
 */
void gic_720ae_context_set_state(
    struct gic_context *gic_ctx,
    enum gic_720ae_ras_state state);

/*!
 * \brief Snapshot active GIC RAS state and clear latched GICT status.
 *
 * \param gic_ctx GIC context to snapshot.
 * \param proc_in_progress Updated with the processing state observed on entry.
 *
 * \retval FWK_SUCCESS on success
 * \retval < 0 on failure
 */
int32_t gic_720ae_context_take_snapshot_and_clear_status(
    struct gic_context *gic_ctx,
    bool *proc_in_progress);

#endif /* GIC_720AE_CONTEXT_H */
