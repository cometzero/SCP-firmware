/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "internal/fmu_system.h"

#include <mod_fmu.h>

#include <fwk_assert.h>
#include <fwk_macros.h>
#include <fwk_math.h>

#include <stddef.h>
#include <stdint.h>

#define FMU_ERR_STATUS_IERR_MASK  FWK_GEN_MASK(12, 8)
#define FMU_ERR_STATUS_IERR_SHIFT 8

#define FMU_ERRIMPDEF_IC_MASK FWK_GEN_MASK(3, 2)

#define FMU_ERRGSR_NUM_BITS 32

static unsigned int find_active_node(const struct mod_fmu_dev_config *config)
{
    volatile struct system_fmu_reg *registers;
    uint64_t errgsr;
    unsigned int errgsr_idx;

    fwk_assert(config != NULL);

    registers = (volatile struct system_fmu_reg *)config->hardware->base;

    /* Determine fault record idx */
    for (errgsr_idx = 0; errgsr_idx < SYSTEM_FMU_ERRGSR_COUNT; errgsr_idx++) {
        errgsr = registers->errgsr[errgsr_idx].low |
            ((uint64_t)registers->errgsr[errgsr_idx].high
             << FMU_ERRGSR_NUM_BITS);

        if (errgsr != 0) {
            return (errgsr_idx * FMU_ERRGSR_NUM_BITS * 2) +
                fwk_math_log2(errgsr);
        }
    }

    return MOD_FMU_PARENT_NONE;
}

static int32_t fault_peek(
    const struct mod_fmu_dev_config *config,
    unsigned int *node_idx,
    bool *fault_pending)
{
    unsigned int next_node_idx;

    if ((config == NULL) || (node_idx == NULL) || (fault_pending == NULL)) {
        return FWK_E_PARAM;
    }

    *fault_pending = false;

    /* If current FMU has an active fault record */
    next_node_idx = find_active_node(config);
    if (next_node_idx == MOD_FMU_PARENT_NONE) {
        return FWK_SUCCESS;
    }
    *node_idx = next_node_idx;
    *fault_pending = true;

    return FWK_SUCCESS;
}

static int32_t fault_ack(
    const struct mod_fmu_dev_config *config,
    struct mod_fmu_fault *fault,
    unsigned int node_idx)
{
    volatile struct system_fmu_reg *registers;
    uint32_t val;

    if ((config == NULL) || (fault == NULL)) {
        return FWK_E_PARAM;
    }

    registers = (volatile struct system_fmu_reg *)config->hardware->base;

    /* Acknowledge the fault */
    val = registers->impdef.error_record[node_idx].value;
    val |= FMU_ERRIMPDEF_IC_MASK;
    registers->impdef.key = SYSTEM_FMU_KEY_UNLOCK;
    registers->impdef.error_record[node_idx].value = val;

    fault->node_idx = node_idx;
    fault->sm_idx =
        (registers->error_record[node_idx].status & FMU_ERR_STATUS_IERR_MASK) >>
        FMU_ERR_STATUS_IERR_SHIFT;

    return FWK_SUCCESS;
}

static void clear_status(uintptr_t base, unsigned int node_idx)
{
    volatile struct system_fmu_reg *registers =
        (volatile struct system_fmu_reg *)base;
    uint32_t status = registers->error_record[node_idx].status;

    if (status & FWK_BIT(30)) {
        registers->impdef.key = SYSTEM_FMU_KEY_UNLOCK;
        registers->error_record[node_idx].status = status;
    }
}

struct mod_fmu_impl_api mod_fmu_system_api = {
    .clear_status = clear_status,
    .fault_peek = fault_peek,
    .fault_ack = fault_ack,
};
