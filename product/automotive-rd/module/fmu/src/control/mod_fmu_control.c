/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <control/internal/fmu_control_driver.h>
#include <control/mod_fmu_control.h>

#ifndef BUILD_TESTS
#    include "si0_fmu_idx.h"
#endif

#include <fwk_id.h>
#include <fwk_macros.h>
#include <fwk_module.h>
#include <fwk_module_idx.h>
#include <fwk_status.h>

#include <stddef.h>

#ifndef BUILD_TESTS

extern const struct fmu_control_driver fmu_system_control_driver;
extern const struct fmu_control_driver fmu_gic_control_driver;
extern const struct fmu_control_driver fmu_mhu320_control_driver;
extern const struct fmu_control_driver fmu_ni710ae_control_driver;

const struct fmu_control_driver *const fmu_control_drivers[SI0_FMU_COUNT] = {
    [SI0_FMU_ROOT] = &fmu_system_control_driver,
    [SI0_FMU_1] = &fmu_system_control_driver,
    [SI0_FMU_2] = &fmu_system_control_driver,
    [SI0_FMU_3] = &fmu_system_control_driver,
    [SI0_FMU_4] = &fmu_system_control_driver,
    [SI0_GIC_FMU] = &fmu_gic_control_driver,
    [AP_GIC_FMU] = &fmu_gic_control_driver,
    [SI0_RSE_CL0_MHU_FMU] = &fmu_mhu320_control_driver,
    [SI0_CL0_RSE_MHU_FMU] = &fmu_mhu320_control_driver,
    [SI0_PC0_CL0_MHU_FMU] = &fmu_mhu320_control_driver,
    [SI0_CL0_PC0_MHU_FMU] = &fmu_mhu320_control_driver,
    [SI0_PC1_CL0_MHU_FMU] = &fmu_mhu320_control_driver,
    [SI0_CL0_PC1_MHU_FMU] = &fmu_mhu320_control_driver,
    [SI0_PC2_CL0_MHU_FMU] = &fmu_mhu320_control_driver,
    [SI0_CL0_PC2_MHU_FMU] = &fmu_mhu320_control_driver,
    [SI0_PC3_CL0_MHU_FMU] = &fmu_mhu320_control_driver,
    [SI0_CL0_PC3_MHU_FMU] = &fmu_mhu320_control_driver,
    [AP_CL0_NI710AE_FMU] = &fmu_ni710ae_control_driver,
    [AP_CL1_NI710AE_FMU] = &fmu_ni710ae_control_driver,
    [AP_CL2_NI710AE_FMU] = &fmu_ni710ae_control_driver,
    [AP_CL3_NI710AE_FMU] = &fmu_ni710ae_control_driver,
    [INT_SYS_CTL_NI710AE_FMU] = &fmu_ni710ae_control_driver,
    [SMB_NI710AE_FMU] = &fmu_ni710ae_control_driver,
};

const size_t fmu_control_driver_count = FWK_ARRAY_SIZE(fmu_control_drivers);
#else
extern const struct fmu_control_driver *const fmu_control_drivers[];
extern const size_t fmu_control_driver_count;
#endif

static int get_device(
    uint8_t device_idx,
    const struct fmu_control_driver **driver,
    const struct mod_fmu_dev_config **config)
{
    if ((driver == NULL) || (config == NULL)) {
        return FWK_E_PARAM;
    }

    if (device_idx >= fmu_control_driver_count) {
        return FWK_E_PARAM;
    }

    *driver = fmu_control_drivers[device_idx];
    if (*driver == NULL) {
        return FWK_E_SUPPORT;
    }

    *config =
        fwk_module_get_data(FWK_ID_ELEMENT(FWK_MODULE_IDX_FMU, device_idx));
    if (*config == NULL) {
        return FWK_E_DATA;
    }

    return FWK_SUCCESS;
}

int32_t mod_fmu_control_inject(const struct mod_fmu_fault *fault)
{
    const struct fmu_control_driver *driver;
    const struct mod_fmu_dev_config *config;
    int status;

    if (fault == NULL) {
        return FWK_E_PARAM;
    }

    status = get_device(fault->device_idx, &driver, &config);
    if (status != FWK_SUCCESS) {
        return status;
    }

    return (driver->inject == NULL) ? FWK_E_SUPPORT :
                                      driver->inject(config, fault);
}

int32_t mod_fmu_control_get_enabled(
    const struct mod_fmu_fault *fault,
    bool *enabled)
{
    const struct fmu_control_driver *driver;
    const struct mod_fmu_dev_config *config;
    int status;

    if ((fault == NULL) || (enabled == NULL)) {
        return FWK_E_PARAM;
    }

    status = get_device(fault->device_idx, &driver, &config);
    if (status != FWK_SUCCESS) {
        return status;
    }

    return (driver->get_enabled == NULL) ?
        FWK_E_SUPPORT :
        driver->get_enabled(config, fault, enabled);
}

int32_t mod_fmu_control_set_enabled(
    const struct mod_fmu_fault *fault,
    bool enabled)
{
    const struct fmu_control_driver *driver;
    const struct mod_fmu_dev_config *config;
#if (PLATFORM_VARIANT == RD_ASPEN_VARIANT_RTL)
    const struct mod_fmu_config *module_config;
    bool masked = false;
#endif
    int status;

    if (fault == NULL) {
        return FWK_E_PARAM;
    }

    status = get_device(fault->device_idx, &driver, &config);
    if (status != FWK_SUCCESS) {
        return status;
    }

    if (driver->set_enabled == NULL) {
        return FWK_E_SUPPORT;
    }

#if (PLATFORM_VARIANT == RD_ASPEN_VARIANT_RTL)
    if (enabled) {
        module_config = fwk_module_get_data(FWK_ID_MODULE(FWK_MODULE_IDX_FMU));
        if (module_config == NULL) {
            return FWK_E_DATA;
        }

        if (module_config->is_fault_masked != NULL) {
            status = module_config->is_fault_masked(fault, &masked);
            if (status != FWK_SUCCESS) {
                return status;
            }
            /* Preserve platform masks during consumer startup. */
            if (masked) {
                return FWK_SUCCESS;
            }
        }
    }

#endif

    return driver->set_enabled(config, fault, enabled);
}

static int get_device_from_id(
    fwk_id_t id,
    const struct fmu_control_driver **driver,
    const struct mod_fmu_dev_config **config)
{
    return get_device(fwk_id_get_element_idx(id), driver, config);
}

int32_t mod_fmu_control_get_count(
    fwk_id_t id,
    uint16_t node_idx,
    uint8_t *count)
{
    const struct fmu_control_driver *driver;
    const struct mod_fmu_dev_config *config;
    int status;

    if (count == NULL) {
        return FWK_E_PARAM;
    }
    status = get_device_from_id(id, &driver, &config);
    if (status != FWK_SUCCESS) {
        return status;
    }
    return (driver->get_count == NULL) ?
        FWK_E_SUPPORT :
        driver->get_count(config, node_idx, count);
}

int32_t mod_fmu_control_set_count(fwk_id_t id, uint16_t node_idx, uint8_t count)
{
    const struct fmu_control_driver *driver;
    const struct mod_fmu_dev_config *config;
    int status = get_device_from_id(id, &driver, &config);

    if (status != FWK_SUCCESS) {
        return status;
    }
    return (driver->set_count == NULL) ?
        FWK_E_SUPPORT :
        driver->set_count(config, node_idx, count);
}

int32_t mod_fmu_control_get_threshold(
    fwk_id_t id,
    uint16_t node_idx,
    uint8_t *threshold)
{
    const struct fmu_control_driver *driver;
    const struct mod_fmu_dev_config *config;
    int status;

    if (threshold == NULL) {
        return FWK_E_PARAM;
    }
    status = get_device_from_id(id, &driver, &config);
    if (status != FWK_SUCCESS) {
        return status;
    }
    return (driver->get_threshold == NULL) ?
        FWK_E_SUPPORT :
        driver->get_threshold(config, node_idx, threshold);
}

int32_t mod_fmu_control_set_threshold(
    fwk_id_t id,
    uint16_t node_idx,
    uint8_t threshold)
{
    const struct fmu_control_driver *driver;
    const struct mod_fmu_dev_config *config;
    int status = get_device_from_id(id, &driver, &config);

    if (status != FWK_SUCCESS) {
        return status;
    }
    return (driver->set_threshold == NULL) ?
        FWK_E_SUPPORT :
        driver->set_threshold(config, node_idx, threshold);
}

int32_t mod_fmu_control_get_upgrade_enabled(
    fwk_id_t id,
    uint16_t node_idx,
    bool *enabled)
{
    const struct fmu_control_driver *driver;
    const struct mod_fmu_dev_config *config;
    int status;

    if (enabled == NULL) {
        return FWK_E_PARAM;
    }
    status = get_device_from_id(id, &driver, &config);
    if (status != FWK_SUCCESS) {
        return status;
    }
    return (driver->get_upgrade_enabled == NULL) ?
        FWK_E_SUPPORT :
        driver->get_upgrade_enabled(config, node_idx, enabled);
}

int32_t mod_fmu_control_set_upgrade_enabled(
    fwk_id_t id,
    uint16_t node_idx,
    bool enabled)
{
    const struct fmu_control_driver *driver;
    const struct mod_fmu_dev_config *config;
    int status = get_device_from_id(id, &driver, &config);

    if (status != FWK_SUCCESS) {
        return status;
    }
    return (driver->set_upgrade_enabled == NULL) ?
        FWK_E_SUPPORT :
        driver->set_upgrade_enabled(config, node_idx, enabled);
}

int32_t mod_fmu_control_set_critical(
    const struct mod_fmu_fault *fault,
    bool critical)
{
    const struct fmu_control_driver *driver;
    const struct mod_fmu_dev_config *config;
    int status;

    if (fault == NULL) {
        return FWK_E_PARAM;
    }
    status = get_device(fault->device_idx, &driver, &config);
    if (status != FWK_SUCCESS) {
        return status;
    }
    return (driver->set_critical == NULL) ?
        FWK_E_SUPPORT :
        driver->set_critical(config, fault, critical);
}
