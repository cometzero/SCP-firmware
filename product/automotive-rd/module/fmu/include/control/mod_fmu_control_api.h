/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef MOD_FMU_CONTROL_API_H
#define MOD_FMU_CONTROL_API_H

#include <mod_fmu.h>

/*!
 * \brief FMU control API definition.
 */
struct mod_fmu_control_api {
    /*! Inject a fault */
    int (*inject)(const struct mod_fmu_fault *fault);

    /*! Get the enabled status for the given fault */
    int (*get_enabled)(const struct mod_fmu_fault *fault, bool *enabled);

    /*! Enable or disable fault reporting for the given fault */
    int (*set_enabled)(const struct mod_fmu_fault *fault, bool enabled);

    /*! Get the current fault count for the given node */
    int (*get_count)(fwk_id_t id, uint16_t node_id, uint8_t *count);

    /*! Set the current fault count for the given node */
    int (*set_count)(fwk_id_t id, uint16_t node_id, uint8_t count);

    /*! Get the fault upgrade threshold for the given node */
    int (*get_threshold)(fwk_id_t id, uint16_t node_id, uint8_t *threshold);

    /*! Set the fault upgrade threshold for the given node */
    int (*set_threshold)(fwk_id_t id, uint16_t node_id, uint8_t threshold);

    /*! Get the status of the fault upgrade feature */
    int (*get_upgrade_enabled)(fwk_id_t id, uint16_t node_id, bool *enabled);

    /*! Enable or disable fault upgrading for the given node */
    int (*set_upgrade_enabled)(fwk_id_t id, uint16_t node_id, bool enabled);

    /*! Configure the criticality of a safety mechanism */
    int (*set_critical)(const struct mod_fmu_fault *fault, bool critical);
};

#endif /* MOD_FMU_CONTROL_API_H */
