/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#ifndef GIC_RAS_HANDLER_H
#define GIC_RAS_HANDLER_H

#include "mod_ras_handlers.h"

#include <stdint.h>

#define GICT_ERR_STATUS_OFFSET(record_id) (0x0010U + (64U * (record_id)))
#define GICT_ERRGSR_OFFSET                0xE000U
#define GICT_ERR_STATUS_CLEAR_ALL         UINT64_MAX

/*!
 * \brief initialize gic ras module .
 *
 * \param[in] ras_ctx provides the gic ras context
 * \retval FWK_SUCCESS on success
 * \retval < 0 on failure
 */
int32_t gic_ras_init(struct ras_context *ras_ctx);

/*!
 * \brief handle gic FMU notification
 *
 * \retval FWK_SUCCESS on success
 * \retval < 0 on failure
 */
int32_t gic_ras_process_fmu_notification();

/*!
 * \brief handle gic interrupt
 *
 * \param[in] desc descriptor of the relevant interrupt
 * \retval FWK_SUCCESS on success
 * \retval < 0 on failure
 */
int32_t gic_intr_handler(const struct mod_ras_isr_desc *desc);

#endif /* GIC_RAS_HANDLER_H */
