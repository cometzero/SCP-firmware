/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "internal/fmu_mhu320.h"

#include <control/internal/fmu_control_driver.h>

#include <fwk_assert.h>
#include <fwk_id.h>
#include <fwk_macros.h>
#include <fwk_module.h>
#include <fwk_module_idx.h>
#include <fwk_status.h>

#define FMU_SMEN_BLKTYPE_MASK  FWK_GEN_MASK(30, 28)
#define FMU_SMEN_BLKTYPE_SHIFT 28
#define FMU_SMEN_SMID_SHIFT    8

#define FMU_SMEN_ENABLED   0x1
#define FMU_SMCR_CRITICAL  0x1

static uint32_t mhu320_protection_id(const struct mod_fmu_fault *fault)
{
    return
        ((fault->node_idx << FMU_SMEN_BLKTYPE_SHIFT) &
         FMU_SMEN_BLKTYPE_MASK) |
        (fault->sm_idx << FMU_SMEN_SMID_SHIFT);
}

static int mhu320_inject(
    const struct mod_fmu_dev_config *config,
    const struct mod_fmu_fault *fault)
{
    volatile struct mhu320_fmu_reg *registers;

    if ((config == NULL) || (fault == NULL)) {
        return FWK_E_PARAM;
    }

    registers = (volatile struct mhu320_fmu_reg *)config->hardware->base;
    registers->key = MHU320_FMU_KEY_UNLOCK;
    registers->smerr = mhu320_protection_id(fault);

    return fmu_wait_for_transaction(&registers->status, "MHU320 FMU");
}

static int mhu320_set_enabled(
    const struct mod_fmu_dev_config *config,
    const struct mod_fmu_fault *fault,
    bool enabled)
{
    volatile struct mhu320_fmu_reg *registers;
    uint32_t protection_id;

    if ((config == NULL) || (fault == NULL)) {
        return FWK_E_PARAM;
    }

    protection_id = mhu320_protection_id(fault);
    if (enabled) {
        protection_id |= FMU_SMEN_ENABLED;
    }

    registers = (volatile struct mhu320_fmu_reg *)config->hardware->base;
    registers->key = MHU320_FMU_KEY_UNLOCK;
    registers->smen = protection_id;
    return fmu_wait_for_transaction(&registers->status, "MHU320 FMU");
}

static int mhu320_set_critical(
    const struct mod_fmu_dev_config *config,
    const struct mod_fmu_fault *fault,
    bool critical)
{
    volatile struct mhu320_fmu_reg *registers;
    uint32_t protection_id;

    if ((config == NULL) || (fault == NULL)) {
        return FWK_E_PARAM;
    }

    protection_id = mhu320_protection_id(fault);
    if (critical) {
        protection_id |= FMU_SMCR_CRITICAL;
    }

    registers = (volatile struct mhu320_fmu_reg *)config->hardware->base;
    registers->key = MHU320_FMU_KEY_UNLOCK;
    registers->smcr = protection_id;

    return fmu_wait_for_transaction(&registers->status, "MHU320 FMU");
}

const struct fmu_control_driver fmu_mhu320_control_driver = {
    .inject = mhu320_inject,
    .set_enabled = mhu320_set_enabled,
    .set_critical = mhu320_set_critical,
};
