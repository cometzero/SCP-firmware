/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#ifndef GIC_A720AE_PPI_ERROR_RECOVERY_H
#define GIC_A720AE_PPI_ERROR_RECOVERY_H

#include "internal/gic_720ae/gic_720ae_context.h"

#include <fwk_status.h>

/*!
 * \brief Handle record 8 PPI RAM uncorrectable error recovery.
 *
 * \param gic_ctx GIC context.
 *
 * \retval FWK_SUCCESS on success.
 * \retval < 0 on failure.
 */
int32_t handle_gic_720ae_ppi_error_ppi_uer_recovery(
    const struct gic_context *gic_ctx);

#endif /* GIC_A720AE_PPI_ERROR_RECOVERY_H */
