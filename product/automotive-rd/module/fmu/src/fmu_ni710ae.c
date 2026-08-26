/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "internal/fmu_ni710ae.h"

#include <mod_fmu.h>

#include <fwk_assert.h>
#include <fwk_math.h>

#include <stddef.h>
#include <stdint.h>

#define FMU_ERR_STATUS_IERR_MASK  FWK_GEN_MASK(12, 8)
#define FMU_ERR_STATUS_IERR_SHIFT 8

#define V_BIT    FWK_BIT(30)
#define UE_BIT   FWK_BIT(29)
#define OF_BIT   FWK_BIT(27)
#define MV_BIT   FWK_BIT(26)
#define CE_BITS  (FWK_BIT(25) | FWK_BIT(24))
#define UET_BITS (FWK_BIT(21) | FWK_BIT(20))

static unsigned int find_active_node(const struct mod_fmu_dev_config *config)
{
    volatile struct ni710ae_fmu_reg *registers;
    uint64_t errgsr;

    fwk_assert(config != NULL);

    registers = (volatile struct ni710ae_fmu_reg *)config->hardware->base;
    errgsr = registers->errgsr.low |
        ((uint64_t)registers->errgsr.high << 32);
    if (errgsr != 0) {
        return fwk_math_log2(errgsr);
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

static void ack_error_status(
    const struct mod_fmu_dev_config *config,
    unsigned int node_idx)
{
    volatile struct ni710ae_fmu_reg *registers;
    uint32_t val;
    uint32_t writeback = 0;

    fwk_assert(config != NULL);

    registers = (volatile struct ni710ae_fmu_reg *)config->hardware->base;
    val = registers->error_record[node_idx].status.low;

    if (val & V_BIT)
        writeback |= (val & V_BIT);
    if (val & UE_BIT)
        writeback |= (val & UE_BIT);
    if (val & OF_BIT)
        writeback |= (val & OF_BIT);
    if (val & MV_BIT)
        writeback |= (val & MV_BIT);

    if (val & CE_BITS)
        writeback |= (val & CE_BITS);
    if (val & UET_BITS)
        writeback |= (val & UET_BITS);

    if (writeback) {
        registers->key = NI710AE_FMU_KEY_UNLOCK;
        registers->error_record[node_idx].status.low = val;
    }
}

static int32_t fault_ack(
    const struct mod_fmu_dev_config *config,
    struct mod_fmu_fault *fault,
    unsigned int node_idx)
{
    volatile struct ni710ae_fmu_reg *registers;

    if ((config == NULL) || (fault == NULL)) {
        return FWK_E_PARAM;
    }

    registers =
        (volatile struct ni710ae_fmu_reg *)config->hardware->base;
    fault->node_idx = node_idx;
    fault->sm_idx =
        (registers->error_record[node_idx].status.low &
         FMU_ERR_STATUS_IERR_MASK) >>
        FMU_ERR_STATUS_IERR_SHIFT;

    /* Acknowledge the fault */
    ack_error_status(config, node_idx);

    return FWK_SUCCESS;
}

struct mod_fmu_impl_api mod_ni710ae_fmu_api = {
    .fault_peek = fault_peek,
    .fault_ack = fault_ack,
};
