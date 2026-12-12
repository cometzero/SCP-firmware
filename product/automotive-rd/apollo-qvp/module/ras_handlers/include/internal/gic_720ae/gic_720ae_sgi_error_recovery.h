/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#ifndef GIC_720AE_SGI_ERROR_RECOVERY_H
#define GIC_720AE_SGI_ERROR_RECOVERY_H

#include "internal/gic_720ae/gic_720ae_context.h"

/*!
 * \brief handle sgi recovery
 *
 * \param gic_ctx GIC context.
 * \return 0 on success, < on failure.
 */
int32_t handle_gic_720ae_sgi_error_recovery(const struct gic_context *gic_ctx);

#endif /* GIC_720AE_SGI_ERROR_RECOVERY_H */
