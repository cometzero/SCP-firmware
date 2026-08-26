/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "internal/fmu_ni710ae.h"

#include <control/mod_fmu_control_api.h>

#include <fwk_assert.h>
#include <fwk_id.h>
#include <fwk_log.h>
#include <fwk_macros.h>
#include <fwk_module.h>
#include <fwk_module_idx.h>
#include <fwk_status.h>

#define MOD_NAME "[FMU] "

#define NI710AE_MAX_DISCOVERY_ENTRIES NI710AE_FMU_ERROR_RECORD_COUNT
#define NI710AE_FMU_NUM_MECHANISMS    18U

#define FMU_ERR_MISCO_NODE_TYPE_MASK  FWK_GEN_MASK(15, 0)
#define FMU_ERR_MISCO_NODE_TYPE_SHIFT 0
#define FMU_ERR_MISCO_NODE_ID_MASK    FWK_GEN_MASK(31, 16)
#define FMU_ERR_MISCO_NODE_ID_SHIFT   16
#define FMU_ERR_MISCO_NODE_CD_ID_MASK FWK_GEN_MASK_64(41, 32)
#define FMU_ERR_MISCO_NODE_CD_ID_SHIFT 32
#define FMU_ERR_MISCO_NODE_PD_ID_MASK FWK_GEN_MASK_64(51, 42)
#define FMU_ERR_MISCO_NODE_PD_ID_SHIFT 42
#define FMU_ERR_MISCO_NODE_VD_ID_MASK FWK_GEN_MASK_64(61, 52)
#define FMU_ERR_MISCO_NODE_VD_ID_SHIFT 52

#define FMU_ENABLE_CRITICAL 0x3BFFF
#define NODE_TYPE_FMU       0x61
#define NI710AE_FMU_DISABLE 0

struct ni710ae_fmu_node_info {
    uint16_t node_type;
    uint16_t node_id;
    uint16_t clock_domain_id;
    uint16_t power_domain_id;
    uint16_t voltage_domain_id;
};

static struct ni710ae_fmu_node_info
    node_info_table[NI710AE_MAX_DISCOVERY_ENTRIES];

static int prepare_error_records(const struct mod_fmu_dev_config *config)
{
    volatile struct ni710ae_fmu_reg *registers;
    uint32_t num_records;
    uint32_t capped;
    uint32_t idx;
    uint64_t read_data;

    registers = (volatile struct ni710ae_fmu_reg *)config->hardware->base;
    num_records = registers->errdevid;
    if (num_records == 0) {
        FWK_LOG_ERR(MOD_NAME "No error records found");
        return FWK_E_DATA;
    }

    capped = (num_records > NI710AE_MAX_DISCOVERY_ENTRIES) ?
        NI710AE_MAX_DISCOVERY_ENTRIES :
        num_records;

    for (idx = 0; idx < capped; idx++) {
        uint32_t low;
        uint32_t high;

        low = registers->error_record[idx].misc0.low;
        high = registers->error_record[idx].misc0.high;
        read_data = ((uint64_t)high << 32) | low;

        node_info_table[idx].node_type =
            (read_data & FMU_ERR_MISCO_NODE_TYPE_MASK) >>
            FMU_ERR_MISCO_NODE_TYPE_SHIFT;
        node_info_table[idx].node_id =
            (read_data & FMU_ERR_MISCO_NODE_ID_MASK) >>
            FMU_ERR_MISCO_NODE_ID_SHIFT;
        node_info_table[idx].clock_domain_id =
            (read_data & FMU_ERR_MISCO_NODE_CD_ID_MASK) >>
            FMU_ERR_MISCO_NODE_CD_ID_SHIFT;
        node_info_table[idx].power_domain_id =
            (read_data & FMU_ERR_MISCO_NODE_PD_ID_MASK) >>
            FMU_ERR_MISCO_NODE_PD_ID_SHIFT;
        node_info_table[idx].voltage_domain_id =
            (read_data & FMU_ERR_MISCO_NODE_VD_ID_MASK) >>
            FMU_ERR_MISCO_NODE_VD_ID_SHIFT;
    }

    return FWK_SUCCESS;
}

static const struct mod_fmu_dev_config *get_config(
    const struct mod_fmu_fault *fault)
{
    return fwk_module_get_data(
        FWK_ID_ELEMENT(FWK_MODULE_IDX_FMU, fault->device_idx));
}

static int ni710ae_inject(const struct mod_fmu_fault *fault)
{
    const struct mod_fmu_dev_config *config;
    volatile struct ni710ae_fmu_reg *registers;
    uint32_t num_records;
    uint32_t capped;
    uint32_t idx;

    fwk_assert(fault != NULL);
    config = get_config(fault);
    if (config == NULL) {
        return FWK_E_DATA;
    }

    registers = (volatile struct ni710ae_fmu_reg *)config->hardware->base;
    num_records = registers->errdevid;
    if (num_records == 0) {
        FWK_LOG_ERR(MOD_NAME "No error records found");
        return FWK_E_DATA;
    }

    capped = (num_records > NI710AE_MAX_DISCOVERY_ENTRIES) ?
        NI710AE_MAX_DISCOVERY_ENTRIES :
        num_records;

    for (idx = 0; idx < capped; idx++) {
        uint32_t sminfo_low;
        uint32_t sminfo_high;

        sminfo_low = node_info_table[idx].node_type |
            (node_info_table[idx].node_id << 16);
        sminfo_high = node_info_table[idx].clock_domain_id |
            (node_info_table[idx].power_domain_id << 10) |
            (node_info_table[idx].voltage_domain_id << 20);

        if (sminfo_low == NODE_TYPE_FMU) {
            registers->key = NI710AE_FMU_KEY_UNLOCK;
            registers->sminfo.low = sminfo_low;
            registers->key = NI710AE_FMU_KEY_UNLOCK;
            registers->sminfo.high = sminfo_high;
            registers->key = NI710AE_FMU_KEY_UNLOCK;
            registers->sminjerr = fault->sm_idx;
            break;
        }
    }

    return FWK_SUCCESS;
}

static int ni710ae_set_enabled(
    const struct mod_fmu_fault *fault,
    bool enabled)
{
    const struct mod_fmu_dev_config *config = get_config(fault);
    volatile struct ni710ae_fmu_reg *registers;
    int status;

    if (config == NULL) {
        return FWK_E_DATA;
    }

    status = prepare_error_records(config);
    if (status != FWK_SUCCESS) {
        return status;
    }

    registers = (volatile struct ni710ae_fmu_reg *)config->hardware->base;
    registers->key = NI710AE_FMU_KEY_UNLOCK;
    registers->smen = enabled ?
        (1U << NI710AE_FMU_NUM_MECHANISMS) - 1U :
        NI710AE_FMU_DISABLE;

    return FWK_SUCCESS;
}

static int ni710ae_set_critical(
    const struct mod_fmu_fault *fault,
    bool critical)
{
    const struct mod_fmu_dev_config *config = get_config(fault);
    volatile struct ni710ae_fmu_reg *registers;

    if (config == NULL) {
        return FWK_E_DATA;
    }

    registers = (volatile struct ni710ae_fmu_reg *)config->hardware->base;
    registers->key = NI710AE_FMU_KEY_UNLOCK;
    registers->smen = critical ?
        FMU_ENABLE_CRITICAL :
        (1U << NI710AE_FMU_NUM_MECHANISMS) - 1U;

    return FWK_SUCCESS;
}

const struct mod_fmu_control_api fmu_ni710ae_control_api = {
    .inject = ni710ae_inject,
    .set_enabled = ni710ae_set_enabled,
    .set_critical = ni710ae_set_critical,
};
