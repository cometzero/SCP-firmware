/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "internal/fmu_gic.h"

#include <mod_fmu.h>

#include <fwk_assert.h>
#include <fwk_math.h>

#include <stddef.h>
#include <stdint.h>

#define LSB_GET(value) ((value) & -(value))

#define FMU_ERRSTATUS_V_MASK            FWK_BIT(30)
#define FMU_ERRSTATUS_SMID_MASK         FWK_GEN_MASK(15, 8)
#define FMU_ERRSTATUS_SMID_SHIFT        8
#define FMU_STATUS_OFX_MASK             FWK_BIT_64(47)
#define FMU_ERRUPDATE_RECORD_PAIR_SHIFT 28
#define FMU_ERRUPDATE_CRITICAL_MASK     FWK_BIT(2)
#define FMU_ERRUPDATE_NON_CRITICAL_MASK FWK_BIT(1)

static int fmu_device_update(
    const struct mod_fmu_dev_config *config,
    uint32_t record_id)
{
    volatile struct gic_fmu_reg *registers;
    uint32_t errupdate;

    fwk_assert(config != NULL);

    registers = (volatile struct gic_fmu_reg *)config->hardware->base;

    errupdate = (record_id << FMU_ERRUPDATE_RECORD_PAIR_SHIFT) |
        ((record_id % 2 == 0) ? FMU_ERRUPDATE_CRITICAL_MASK :
                                FMU_ERRUPDATE_NON_CRITICAL_MASK);

    registers->key = GIC_FMU_KEY_UNLOCK;
    registers->errupdate = errupdate;

    return fmu_wait_for_transaction(&registers->status, "GIC FMU");
}

static int32_t fault_peek(
    const struct mod_fmu_dev_config *config,
    unsigned int *node_idx,
    bool *fault_pending)
{
    volatile struct gic_fmu_reg *registers;
    uint64_t errgsr, status;
    uint32_t record_id;

    if ((config == NULL) || (node_idx == NULL) || (fault_pending == NULL)) {
        return FWK_E_PARAM;
    }

    *fault_pending = false;

    registers = (volatile struct gic_fmu_reg *)config->hardware->base;

    errgsr = registers->errgsr;
    /* Check if there is a record */
    if (errgsr == 0) {
        return FWK_SUCCESS;
    }

    record_id = fwk_math_log2(LSB_GET(errgsr));
    status = registers->error_record[record_id].status;
    /* Check for spurious fault */
    if ((status & FMU_ERRSTATUS_V_MASK) == 0) {
        return FWK_SUCCESS;
    }
    *node_idx = record_id / 2;
    *fault_pending = true;

    return FWK_SUCCESS;
}

static int32_t fault_ack(
    const struct mod_fmu_dev_config *config,
    struct mod_fmu_fault *fault,
    unsigned int node_idx)
{
    volatile struct gic_fmu_reg *registers;
    uint64_t errgsr, status;
    uint32_t record_id, blktype, smid;
    int wait_status;

    if ((config == NULL) || (fault == NULL)) {
        return FWK_E_PARAM;
    }

    registers = (volatile struct gic_fmu_reg *)config->hardware->base;
    errgsr = registers->errgsr;
    record_id = fwk_math_log2(LSB_GET(errgsr));
    status = registers->error_record[record_id].status;
    if (!config->hardware->status_w1c) {
        status &= ~FMU_ERRSTATUS_V_MASK;
    }
    registers->key = GIC_FMU_KEY_UNLOCK;
    registers->error_record[record_id].status = status;

    wait_status = fmu_wait_for_transaction(&registers->status, "GIC FMU");
    if (wait_status != FWK_SUCCESS) {
        return wait_status;
    }

    /* 2 error records per BLKTYPE, one critical and one non-critical */
    blktype = record_id / 2;
    smid = (status & FMU_ERRSTATUS_SMID_MASK) >> FMU_ERRSTATUS_SMID_SHIFT;
    fault->node_idx = blktype;
    fault->sm_idx = smid;

    /* Check if error buffer has overflowed and should be updated */
    if (status & FMU_STATUS_OFX_MASK) {
        return fmu_device_update(config, record_id);
    }

    return FWK_SUCCESS;
}

struct mod_fmu_impl_api mod_fmu_gic_api = {
    .fault_peek = fault_peek,
    .fault_ack = fault_ack,
};
