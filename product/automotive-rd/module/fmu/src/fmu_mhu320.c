/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "internal/fmu_mhu320.h"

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
    volatile struct mhu320_fmu_reg *registers;
    uint32_t errupdate;

    fwk_assert(config != NULL);

    registers = (volatile struct mhu320_fmu_reg *)config->hardware->base;
    errupdate = (record_id << FMU_ERRUPDATE_RECORD_PAIR_SHIFT) |
        ((record_id % 2 == 0) ? FMU_ERRUPDATE_CRITICAL_MASK :
                                FMU_ERRUPDATE_NON_CRITICAL_MASK);

    registers->key = MHU320_FMU_KEY_UNLOCK;
    registers->errupdate = errupdate;

    return fmu_wait_for_transaction(&registers->status, "MHU320 FMU");
}

static int32_t fault_peek(
    const struct mod_fmu_dev_config *config,
    unsigned int *node_idx,
    bool *fault_pending)
{
    volatile struct mhu320_fmu_reg *registers;
    uint64_t errgsr;
    uint64_t status;
    uint32_t record_id;

    if ((config == NULL) || (node_idx == NULL) || (fault_pending == NULL)) {
        return FWK_E_PARAM;
    }

    *fault_pending = false;

    registers = (volatile struct mhu320_fmu_reg *)config->hardware->base;
    errgsr = registers->errgsr;
    if (errgsr == 0) {
        return FWK_SUCCESS;
    }

    record_id = fwk_math_log2(LSB_GET(errgsr));
    status = registers->error_record[record_id].status;

    if ((status & FMU_ERRSTATUS_V_MASK) != 0) {
        *node_idx = record_id / 2;
        *fault_pending = true;
    }

    return FWK_SUCCESS;
}

static int32_t fault_ack(
    const struct mod_fmu_dev_config *config,
    struct mod_fmu_fault *fault,
    unsigned int node_idx)
{
    volatile struct mhu320_fmu_reg *registers;
    uint64_t errgsr;
    uint64_t status;
    uint32_t record_id;
    uint32_t block_type;
    uint32_t smid;
    int wait_status;

    if ((config == NULL) || (fault == NULL)) {
        return FWK_E_PARAM;
    }

    registers = (volatile struct mhu320_fmu_reg *)config->hardware->base;
    errgsr = registers->errgsr;
    record_id = fwk_math_log2(LSB_GET(errgsr));
    status = registers->error_record[record_id].status;
    status &= ~FMU_ERRSTATUS_V_MASK;
    registers->key = MHU320_FMU_KEY_UNLOCK;
    registers->error_record[record_id].status = status;
    wait_status = fmu_wait_for_transaction(&registers->status, "MHU320 FMU");
    if (wait_status != FWK_SUCCESS) {
        return wait_status;
    }

    /* Two records per MHU block type: critical and non-critical. */
    block_type = record_id / 2;
    smid = (status & FMU_ERRSTATUS_SMID_MASK) >> FMU_ERRSTATUS_SMID_SHIFT;
    fault->node_idx = block_type;
    fault->sm_idx = smid;

    if (status & FMU_STATUS_OFX_MASK) {
        return fmu_device_update(config, record_id);
    }

    return FWK_SUCCESS;
}

struct mod_fmu_impl_api mod_fmu_mhu320_api = {
    .fault_peek = fault_peek,
    .fault_ack = fault_ack,
};
