/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "internal/fmu_mhu320.h"

#include <control/mod_fmu_control_api.h>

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

static const struct mod_fmu_dev_config *get_config(
    const struct mod_fmu_fault *fault)
{
    return fwk_module_get_data(
        FWK_ID_ELEMENT(FWK_MODULE_IDX_FMU, fault->device_idx));
}

static int mhu320_inject(const struct mod_fmu_fault *fault)
{
    const struct mod_fmu_dev_config *config;
    volatile struct mhu320_fmu_reg *registers;

    fwk_assert(fault != NULL);
    config = get_config(fault);
    if (config == NULL) {
        return FWK_E_DATA;
    }

    registers = (volatile struct mhu320_fmu_reg *)config->hardware->base;
    registers->key = MHU320_FMU_KEY_UNLOCK;
    registers->smerr = mhu320_protection_id(fault);

    return fmu_wait_for_transaction(&registers->status, "MHU320 FMU");
}

static int mhu320_set_enabled(
    const struct mod_fmu_fault *fault,
    bool enabled)
{
    const struct mod_fmu_dev_config *config = get_config(fault);
    volatile struct mhu320_fmu_reg *registers;
    uint32_t protection_id;

    if (config == NULL) {
        return FWK_E_DATA;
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
    const struct mod_fmu_fault *fault,
    bool critical)
{
    const struct mod_fmu_dev_config *config = get_config(fault);
    volatile struct mhu320_fmu_reg *registers;
    uint32_t protection_id;

    if (config == NULL) {
        return FWK_E_DATA;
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

const struct mod_fmu_control_api fmu_mhu320_control_api = {
    .inject = mhu320_inject,
    .set_enabled = mhu320_set_enabled,
    .set_critical = mhu320_set_critical,
};
