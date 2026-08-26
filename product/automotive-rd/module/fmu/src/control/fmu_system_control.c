/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "internal/fmu_system.h"

#include <control/internal/fmu_control_driver.h>

#include <fwk_assert.h>
#include <fwk_id.h>
#include <fwk_macros.h>
#include <fwk_module.h>
#include <fwk_module_idx.h>
#include <fwk_status.h>

#define FMU_ERR_CTRL_ED_MASK  FWK_BIT(0)
#define FMU_ERR_CTRL_FI_MASK  FWK_BIT(3)
#define FMU_ERR_CTRL_UE_MASK  FWK_BIT(4)
#define FMU_ERR_CTRL_CFI_MASK FWK_BIT(8)
#define FMU_ERR_CTRL_CI_MASK  FWK_BIT(13)
#define FMU_ERR_CTRL_ENABLE_MASK \
    (FMU_ERR_CTRL_ED_MASK | FMU_ERR_CTRL_FI_MASK | FMU_ERR_CTRL_UE_MASK | \
     FMU_ERR_CTRL_CFI_MASK | FMU_ERR_CTRL_CI_MASK)

#define FMU_ERRIMPDEF_UE_MASK   FWK_BIT(0)
#define FMU_ERRIMPDEF_IC_MASK   FWK_GEN_MASK(3, 2)
#define FMU_ERRIMPDEF_IE_MASK   FWK_GEN_MASK(13, 9)
#define FMU_ERRIMPDEF_IE_SHIFT  9
#define FMU_ERRIMPDEF_THR_MASK  FWK_GEN_MASK(31, 24)
#define FMU_ERRIMPDEF_THR_SHIFT 24
#define FMU_ERRIMPDEF_CNT_MASK  FWK_GEN_MASK(23, 16)
#define FMU_ERRIMPDEF_CNT_SHIFT 16

static int system_inject(
    const struct mod_fmu_dev_config *config,
    const struct mod_fmu_fault *fault)
{
    volatile struct system_fmu_reg *registers;
    uint32_t value;

    if ((config == NULL) || (fault == NULL)) {
        return FWK_E_PARAM;
    }

    registers = (volatile struct system_fmu_reg *)config->hardware->base;
    value = registers->impdef.error_record[fault->node_idx].value;
    value |= ((uint32_t)fault->sm_idx << FMU_ERRIMPDEF_IE_SHIFT) &
        FMU_ERRIMPDEF_IE_MASK;
    value &= ~FMU_ERRIMPDEF_IC_MASK;

    registers->impdef.key = SYSTEM_FMU_KEY_UNLOCK;
    registers->impdef.error_record[fault->node_idx].value = value;

    return FWK_SUCCESS;
}

static int system_get_enabled(
    const struct mod_fmu_dev_config *config,
    const struct mod_fmu_fault *fault,
    bool *enabled)
{
    volatile struct system_fmu_reg *registers;
    uint32_t value;

    if ((config == NULL) || (fault == NULL)) {
        return FWK_E_PARAM;
    }

    if (fault->sm_idx != MOD_FMU_SM_ALL) {
        return FWK_E_SUPPORT;
    }

    registers = (volatile struct system_fmu_reg *)config->hardware->base;
    value = registers->error_record[fault->node_idx].control;
    *enabled = (value & FMU_ERR_CTRL_ED_MASK) != 0;

    return FWK_SUCCESS;
}

static int system_get_count(
    const struct mod_fmu_dev_config *config,
    uint16_t node_idx,
    uint8_t *count)
{
    volatile struct system_fmu_reg *registers;
    uint32_t value;

    if ((config == NULL) || (count == NULL)) {
        return FWK_E_PARAM;
    }

    registers = (volatile struct system_fmu_reg *)config->hardware->base;
    value = registers->impdef.error_record[node_idx].value;
    *count =
        (value & FMU_ERRIMPDEF_CNT_MASK) >> FMU_ERRIMPDEF_CNT_SHIFT;

    return FWK_SUCCESS;
}

static int system_get_threshold(
    const struct mod_fmu_dev_config *config,
    uint16_t node_idx,
    uint8_t *threshold)
{
    volatile struct system_fmu_reg *registers;
    uint32_t value;

    if ((config == NULL) || (threshold == NULL)) {
        return FWK_E_PARAM;
    }

    registers = (volatile struct system_fmu_reg *)config->hardware->base;
    value = registers->impdef.error_record[node_idx].value;
    *threshold =
        (value & FMU_ERRIMPDEF_THR_MASK) >> FMU_ERRIMPDEF_THR_SHIFT;

    return FWK_SUCCESS;
}

static int system_get_upgrade_enabled(
    const struct mod_fmu_dev_config *config,
    uint16_t node_idx,
    bool *enabled)
{
    volatile struct system_fmu_reg *registers;
    uint32_t value;

    if ((config == NULL) || (enabled == NULL)) {
        return FWK_E_PARAM;
    }

    registers = (volatile struct system_fmu_reg *)config->hardware->base;
    value = registers->impdef.error_record[node_idx].value;
    *enabled = (value & FMU_ERRIMPDEF_UE_MASK) != 0;

    return FWK_SUCCESS;
}

static int system_set_enabled(
    const struct mod_fmu_dev_config *config,
    const struct mod_fmu_fault *fault,
    bool enabled)
{
    volatile struct system_fmu_reg *registers;
    uint32_t value;

    if ((config == NULL) || (fault == NULL)) {
        return FWK_E_PARAM;
    }

    if (fault->sm_idx != MOD_FMU_SM_ALL) {
        return FWK_E_SUPPORT;
    }

    registers = (volatile struct system_fmu_reg *)config->hardware->base;
    value = registers->error_record[fault->node_idx].control;
    if (enabled) {
        value |= FMU_ERR_CTRL_ENABLE_MASK;
    } else {
        value &= ~FMU_ERR_CTRL_ENABLE_MASK;
    }
    registers->impdef.key = SYSTEM_FMU_KEY_UNLOCK;
    registers->error_record[fault->node_idx].control = value;

    return FWK_SUCCESS;
}

static int system_set_count(
    const struct mod_fmu_dev_config *config,
    uint16_t node_idx,
    uint8_t count)
{
    volatile struct system_fmu_reg *registers;
    uint32_t value;

    if (config == NULL) {
        return FWK_E_DATA;
    }

    registers = (volatile struct system_fmu_reg *)config->hardware->base;
    value = registers->impdef.error_record[node_idx].value;
    value &= ~FMU_ERRIMPDEF_CNT_MASK;
    value |= (uint32_t)count << FMU_ERRIMPDEF_CNT_SHIFT;
    registers->impdef.key = SYSTEM_FMU_KEY_UNLOCK;
    registers->impdef.error_record[node_idx].value = value;

    return FWK_SUCCESS;
}

static int system_set_threshold(
    const struct mod_fmu_dev_config *config,
    uint16_t node_idx,
    uint8_t threshold)
{
    volatile struct system_fmu_reg *registers;
    uint32_t value;

    if (config == NULL) {
        return FWK_E_DATA;
    }

    registers = (volatile struct system_fmu_reg *)config->hardware->base;
    value = registers->impdef.error_record[node_idx].value;
    value &= ~FMU_ERRIMPDEF_THR_MASK;
    value |= (uint32_t)threshold << FMU_ERRIMPDEF_THR_SHIFT;
    registers->impdef.key = SYSTEM_FMU_KEY_UNLOCK;
    registers->impdef.error_record[node_idx].value = value;

    return FWK_SUCCESS;
}

static int system_set_upgrade_enabled(
    const struct mod_fmu_dev_config *config,
    uint16_t node_idx,
    bool enabled)
{
    volatile struct system_fmu_reg *registers;
    uint32_t value;

    if (config == NULL) {
        return FWK_E_DATA;
    }

    registers = (volatile struct system_fmu_reg *)config->hardware->base;
    value = registers->impdef.error_record[node_idx].value;
    if (enabled) {
        value |= FMU_ERRIMPDEF_UE_MASK;
    } else {
        value &= ~FMU_ERRIMPDEF_UE_MASK;
    }
    registers->impdef.key = SYSTEM_FMU_KEY_UNLOCK;
    registers->impdef.error_record[node_idx].value = value;

    return FWK_SUCCESS;
}

const struct fmu_control_driver fmu_system_control_driver = {
    .inject = system_inject,
    .get_enabled = system_get_enabled,
    .set_enabled = system_set_enabled,
    .get_count = system_get_count,
    .set_count = system_set_count,
    .get_threshold = system_get_threshold,
    .set_threshold = system_set_threshold,
    .get_upgrade_enabled = system_get_upgrade_enabled,
    .set_upgrade_enabled = system_set_upgrade_enabled,
};
