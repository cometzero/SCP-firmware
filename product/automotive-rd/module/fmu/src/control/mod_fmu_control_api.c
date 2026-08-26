/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <control/mod_fmu_control_api.h>

#ifndef BUILD_TESTS
#include "si0_fmu_idx.h"
#endif

#include <fwk_id.h>
#include <fwk_macros.h>
#include <fwk_status.h>

#ifndef BUILD_TESTS
extern const struct mod_fmu_control_api fmu_system_control_api;
extern const struct mod_fmu_control_api fmu_gic_control_api;
extern const struct mod_fmu_control_api fmu_mhu320_control_api;
extern const struct mod_fmu_control_api fmu_ni710ae_control_api;

const struct mod_fmu_control_api *const fmu_control_apis[SI0_FMU_COUNT] = {
    [SI0_FMU_ROOT] = &fmu_system_control_api,
    [SI0_FMU_1] = &fmu_system_control_api,
    [SI0_FMU_2] = &fmu_system_control_api,
    [SI0_FMU_3] = &fmu_system_control_api,
    [SI0_FMU_4] = &fmu_system_control_api,
    [SI0_GIC_FMU] = &fmu_gic_control_api,
    [AP_GIC_FMU] = &fmu_gic_control_api,
    [SI0_RSE_CL0_MHU_FMU] = &fmu_mhu320_control_api,
    [SI0_CL0_RSE_MHU_FMU] = &fmu_mhu320_control_api,
    [SI0_PC0_CL0_MHU_FMU] = &fmu_mhu320_control_api,
    [SI0_CL0_PC0_MHU_FMU] = &fmu_mhu320_control_api,
    [SI0_PC1_CL0_MHU_FMU] = &fmu_mhu320_control_api,
    [SI0_CL0_PC1_MHU_FMU] = &fmu_mhu320_control_api,
    [SI0_PC2_CL0_MHU_FMU] = &fmu_mhu320_control_api,
    [SI0_CL0_PC2_MHU_FMU] = &fmu_mhu320_control_api,
    [SI0_PC3_CL0_MHU_FMU] = &fmu_mhu320_control_api,
    [SI0_CL0_PC3_MHU_FMU] = &fmu_mhu320_control_api,
    [AP_CL0_NI710AE_FMU] = &fmu_ni710ae_control_api,
    [AP_CL1_NI710AE_FMU] = &fmu_ni710ae_control_api,
    [AP_CL2_NI710AE_FMU] = &fmu_ni710ae_control_api,
    [AP_CL3_NI710AE_FMU] = &fmu_ni710ae_control_api,
    [INT_SYS_CTL_NI710AE_FMU] = &fmu_ni710ae_control_api,
    [SMB_NI710AE_FMU] = &fmu_ni710ae_control_api,
};

const size_t fmu_control_api_count = FWK_ARRAY_SIZE(fmu_control_apis);
#else
extern const struct mod_fmu_control_api *const fmu_control_apis[];
extern const size_t fmu_control_api_count;
#endif

static int get_device(
    uint8_t device_idx,
    const struct mod_fmu_control_api **api)
{
    if (device_idx >= fmu_control_api_count) {
        return FWK_E_PARAM;
    }

    *api = fmu_control_apis[device_idx];
    if (*api == NULL) {
        return FWK_E_SUPPORT;
    }

    return FWK_SUCCESS;
}

static int inject(
    const struct mod_fmu_fault *fault)
{
    const struct mod_fmu_control_api *api;
    int status;

    if (fault == NULL) {
        return FWK_E_PARAM;
    }

    status = get_device(fault->device_idx, &api);
    if (status != FWK_SUCCESS) {
        return status;
    }

    return (api->inject == NULL) ? FWK_E_SUPPORT : api->inject(fault);
}

static int get_enabled(const struct mod_fmu_fault *fault, bool *enabled)
{
    const struct mod_fmu_control_api *api;
    int status;

    if ((fault == NULL) || (enabled == NULL)) {
        return FWK_E_PARAM;
    }

    status = get_device(fault->device_idx, &api);
    if (status != FWK_SUCCESS) {
        return status;
    }

    return (api->get_enabled == NULL) ?
        FWK_E_SUPPORT :
        api->get_enabled(fault, enabled);
}

static int set_enabled(const struct mod_fmu_fault *fault, bool enabled)
{
    const struct mod_fmu_control_api *api;
    int status;

    if (fault == NULL) {
        return FWK_E_PARAM;
    }

    status = get_device(fault->device_idx, &api);
    if (status != FWK_SUCCESS) {
        return status;
    }

    return (api->set_enabled == NULL) ?
        FWK_E_SUPPORT :
        api->set_enabled(fault, enabled);
}

static int get_device_from_id(
    fwk_id_t id,
    const struct mod_fmu_control_api **api)
{
    return get_device(fwk_id_get_element_idx(id), api);
}

static int get_count(fwk_id_t id, uint16_t node_idx, uint8_t *count)
{
    const struct mod_fmu_control_api *api;
    int status;

    if (count == NULL) {
        return FWK_E_PARAM;
    }
    status = get_device_from_id(id, &api);
    if (status != FWK_SUCCESS) {
        return status;
    }
    return (api->get_count == NULL) ?
        FWK_E_SUPPORT : api->get_count(id, node_idx, count);
}

static int set_count(fwk_id_t id, uint16_t node_idx, uint8_t count)
{
    const struct mod_fmu_control_api *api;
    int status = get_device_from_id(id, &api);

    if (status != FWK_SUCCESS) {
        return status;
    }
    return (api->set_count == NULL) ?
        FWK_E_SUPPORT : api->set_count(id, node_idx, count);
}

static int get_threshold(
    fwk_id_t id,
    uint16_t node_idx,
    uint8_t *threshold)
{
    const struct mod_fmu_control_api *api;
    int status;

    if (threshold == NULL) {
        return FWK_E_PARAM;
    }
    status = get_device_from_id(id, &api);
    if (status != FWK_SUCCESS) {
        return status;
    }
    return (api->get_threshold == NULL) ?
        FWK_E_SUPPORT : api->get_threshold(id, node_idx, threshold);
}

static int set_threshold(
    fwk_id_t id,
    uint16_t node_idx,
    uint8_t threshold)
{
    const struct mod_fmu_control_api *api;
    int status = get_device_from_id(id, &api);

    if (status != FWK_SUCCESS) {
        return status;
    }
    return (api->set_threshold == NULL) ?
        FWK_E_SUPPORT : api->set_threshold(id, node_idx, threshold);
}

static int get_upgrade_enabled(
    fwk_id_t id,
    uint16_t node_idx,
    bool *enabled)
{
    const struct mod_fmu_control_api *api;
    int status;

    if (enabled == NULL) {
        return FWK_E_PARAM;
    }
    status = get_device_from_id(id, &api);
    if (status != FWK_SUCCESS) {
        return status;
    }
    return (api->get_upgrade_enabled == NULL) ?
        FWK_E_SUPPORT :
        api->get_upgrade_enabled(id, node_idx, enabled);
}

static int set_upgrade_enabled(
    fwk_id_t id,
    uint16_t node_idx,
    bool enabled)
{
    const struct mod_fmu_control_api *api;
    int status = get_device_from_id(id, &api);

    if (status != FWK_SUCCESS) {
        return status;
    }
    return (api->set_upgrade_enabled == NULL) ?
        FWK_E_SUPPORT :
        api->set_upgrade_enabled(id, node_idx, enabled);
}

static int set_critical(const struct mod_fmu_fault *fault, bool critical)
{
    const struct mod_fmu_control_api *api;
    int status;

    if (fault == NULL) {
        return FWK_E_PARAM;
    }
    status = get_device(fault->device_idx, &api);
    if (status != FWK_SUCCESS) {
        return status;
    }
    return (api->set_critical == NULL) ?
        FWK_E_SUPPORT : api->set_critical(fault, critical);
}

const struct mod_fmu_control_api fmu_control_api = {
    .inject = inject,
    .get_enabled = get_enabled,
    .set_enabled = set_enabled,
    .get_count = get_count,
    .set_count = set_count,
    .get_threshold = get_threshold,
    .set_threshold = set_threshold,
    .get_upgrade_enabled = get_upgrade_enabled,
    .set_upgrade_enabled = set_upgrade_enabled,
    .set_critical = set_critical,
};
