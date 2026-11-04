/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef MOD_FMU_CONTROL_H
#define MOD_FMU_CONTROL_H

#include <mod_fmu.h>

/*!
 * \brief Inject an FMU fault.
 *
 * \param fault Fault descriptor containing the FMU device, node, and safety
 *      mechanism indices.
 *
 * \retval FWK_SUCCESS The fault was injected successfully.
 * \retval FWK_E_PARAM The fault descriptor is invalid.
 * \retval FWK_E_SUPPORT Injection is not supported by the selected FMU.
 */
int32_t mod_fmu_control_inject(const struct mod_fmu_fault *fault);

/*!
 * \brief Get whether reporting is enabled for a fault.
 *
 * \param fault Fault descriptor containing the FMU device, node, and safety
 *      mechanism indices.
 * \param enabled Pointer updated with the current enabled state.
 *
 * \retval FWK_SUCCESS The enabled state was returned successfully.
 * \retval FWK_E_PARAM One or more parameters are invalid.
 * \retval FWK_E_SUPPORT The operation is not supported by the selected FMU.
 */
int32_t mod_fmu_control_get_enabled(
    const struct mod_fmu_fault *fault,
    bool *enabled);

/*!
 * \brief Enable or disable reporting for a fault.
 *
 * On RTL, requests to enable a fault masked by platform policy succeed
 * without changing the hardware. Disabling reporting bypasses this policy.
 *
 * \param fault Fault descriptor containing the FMU device, node, and safety
 *      mechanism indices.
 * \param enabled True to enable fault reporting, or false to disable it.
 *
 * \retval FWK_SUCCESS Fault reporting was configured successfully.
 * \retval FWK_E_PARAM The fault descriptor is invalid.
 * \retval FWK_E_DATA The FMU module configuration is unavailable.
 * \retval FWK_E_SUPPORT The operation is not supported by the selected FMU.
 * \return One of the standard framework error codes if the policy query fails.
 */
int32_t mod_fmu_control_set_enabled(
    const struct mod_fmu_fault *fault,
    bool enabled);

/*!
 * \brief Get the current fault count for an FMU node.
 *
 * \param id Identifier of the FMU device element.
 * \param node_idx Fault-record node index within the FMU device.
 * \param count Pointer updated with the current fault count.
 *
 * \retval FWK_SUCCESS The fault count was returned successfully.
 * \retval FWK_E_PARAM One or more parameters are invalid.
 * \retval FWK_E_SUPPORT The operation is not supported by the selected FMU.
 */
int32_t mod_fmu_control_get_count(
    fwk_id_t id,
    uint16_t node_idx,
    uint8_t *count);

/*!
 * \brief Set the fault count for an FMU node.
 *
 * \param id Identifier of the FMU device element.
 * \param node_idx Fault-record node index within the FMU device.
 * \param count Fault count to program.
 *
 * \retval FWK_SUCCESS The fault count was configured successfully.
 * \retval FWK_E_PARAM One or more parameters are invalid.
 * \retval FWK_E_SUPPORT The operation is not supported by the selected FMU.
 */
int32_t mod_fmu_control_set_count(
    fwk_id_t id,
    uint16_t node_idx,
    uint8_t count);

/*!
 * \brief Get the fault-upgrade threshold for an FMU node.
 *
 * \param id Identifier of the FMU device element.
 * \param node_idx Fault-record node index within the FMU device.
 * \param threshold Pointer updated with the current upgrade threshold.
 *
 * \retval FWK_SUCCESS The threshold was returned successfully.
 * \retval FWK_E_PARAM One or more parameters are invalid.
 * \retval FWK_E_SUPPORT The operation is not supported by the selected FMU.
 */
int32_t mod_fmu_control_get_threshold(
    fwk_id_t id,
    uint16_t node_idx,
    uint8_t *threshold);

/*!
 * \brief Set the fault-upgrade threshold for an FMU node.
 *
 * \param id Identifier of the FMU device element.
 * \param node_idx Fault-record node index within the FMU device.
 * \param threshold Upgrade threshold to program.
 *
 * \retval FWK_SUCCESS The threshold was configured successfully.
 * \retval FWK_E_PARAM One or more parameters are invalid.
 * \retval FWK_E_SUPPORT The operation is not supported by the selected FMU.
 */
int32_t mod_fmu_control_set_threshold(
    fwk_id_t id,
    uint16_t node_idx,
    uint8_t threshold);

/*!
 * \brief Get whether fault upgrading is enabled for an FMU node.
 *
 * \param id Identifier of the FMU device element.
 * \param node_idx Fault-record node index within the FMU device.
 * \param enabled Pointer updated with the current upgrade-enabled state.
 *
 * \retval FWK_SUCCESS The upgrade-enabled state was returned successfully.
 * \retval FWK_E_PARAM One or more parameters are invalid.
 * \retval FWK_E_SUPPORT The operation is not supported by the selected FMU.
 */
int32_t mod_fmu_control_get_upgrade_enabled(
    fwk_id_t id,
    uint16_t node_idx,
    bool *enabled);

/*!
 * \brief Enable or disable fault upgrading for an FMU node.
 *
 * When enabled, the FMU upgrades the fault after its configured threshold is
 * reached.
 *
 * \param id Identifier of the FMU device element.
 * \param node_idx Fault-record node index within the FMU device.
 * \param enabled True to enable fault upgrading, or false to disable it.
 *
 * \retval FWK_SUCCESS Fault upgrading was configured successfully.
 * \retval FWK_E_PARAM One or more parameters are invalid.
 * \retval FWK_E_SUPPORT The operation is not supported by the selected FMU.
 */
int32_t mod_fmu_control_set_upgrade_enabled(
    fwk_id_t id,
    uint16_t node_idx,
    bool enabled);

/*!
 * \brief Configure the criticality of a safety mechanism.
 *
 * \param fault Fault descriptor containing the FMU device, node, and safety
 *      mechanism indices.
 * \param critical True to classify the safety mechanism as critical, or false
 *      to classify it as non-critical.
 *
 * \retval FWK_SUCCESS The criticality was configured successfully.
 * \retval FWK_E_PARAM The fault descriptor is invalid.
 * \retval FWK_E_SUPPORT The operation is not supported by the selected FMU.
 */
int32_t mod_fmu_control_set_critical(
    const struct mod_fmu_fault *fault,
    bool critical);

#endif /* MOD_FMU_CONTROL_H */
