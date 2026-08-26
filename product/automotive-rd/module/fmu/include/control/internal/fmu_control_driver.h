/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef FMU_CONTROL_DRIVER_H
#define FMU_CONTROL_DRIVER_H

#include <mod_fmu.h>

struct fmu_control_driver {
    int32_t (*inject)(
        const struct mod_fmu_dev_config *config,
        const struct mod_fmu_fault *fault);

    int32_t (*get_enabled)(
        const struct mod_fmu_dev_config *config,
        const struct mod_fmu_fault *fault,
        bool *enabled);

    int32_t (*set_enabled)(
        const struct mod_fmu_dev_config *config,
        const struct mod_fmu_fault *fault,
        bool enabled);

    int32_t (*get_count)(
        const struct mod_fmu_dev_config *config,
        uint16_t node_idx,
        uint8_t *count);

    int32_t (*set_count)(
        const struct mod_fmu_dev_config *config,
        uint16_t node_idx,
        uint8_t count);

    int32_t (*get_threshold)(
        const struct mod_fmu_dev_config *config,
        uint16_t node_idx,
        uint8_t *threshold);

    int32_t (*set_threshold)(
        const struct mod_fmu_dev_config *config,
        uint16_t node_idx,
        uint8_t threshold);

    int32_t (*get_upgrade_enabled)(
        const struct mod_fmu_dev_config *config,
        uint16_t node_idx,
        bool *enabled);

    int32_t (*set_upgrade_enabled)(
        const struct mod_fmu_dev_config *config,
        uint16_t node_idx,
        bool enabled);

    int32_t (*set_critical)(
        const struct mod_fmu_dev_config *config,
        const struct mod_fmu_fault *fault,
        bool critical);
};

#endif /* FMU_CONTROL_DRIVER_H */
