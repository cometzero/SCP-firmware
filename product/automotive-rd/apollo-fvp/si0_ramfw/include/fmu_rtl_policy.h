/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef FMU_RTL_POLICY_H
#define FMU_RTL_POLICY_H

#include <stdbool.h>
#include <stdint.h>

struct mod_fmu_fault;

#if (APOLLO_FVP_PLATFORM_VARIANT == APOLLO_FVP_VARIANT_RTL)
/*!
 * \brief Disable and clear FMU records caused by known RTL limitations.
 *
 * \retval FWK_SUCCESS The RTL FMU hardware was prepared successfully.
 * \return One of the standard framework error codes otherwise.
 */
int32_t apollo_fvp_fmu_prepare_rtl(void);

/*!
 * \brief Determine whether an FMU fault record must remain masked on RTL.
 *
 * \param fault Fault record to query.
 * \param masked Set to true when the record must remain disabled.
 *
 * \retval FWK_SUCCESS The policy query completed successfully.
 * \retval FWK_E_PARAM One or more parameters are invalid.
 */
int32_t apollo_fvp_fmu_is_fault_masked(
    const struct mod_fmu_fault *fault,
    bool *masked);
#endif

#endif /* FMU_RTL_POLICY_H */
