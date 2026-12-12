/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef CMN_S3_RAS_HANDLER_H
#define CMN_S3_RAS_HANDLER_H

#include "mod_ras_handlers.h"

#include <stdint.h>

/*!
 * \brief Initialize the CMN S3(AE) RAS handler.
 *
 * \param[in] desc RAS descriptor.
 * \param[in] ras_ctx RAS module context.
 *
 * \return CMN RAS handle, or NULL on failure.
 */
mod_ras_handle cmn_s3_ras_start(
    const struct mod_ras_desc *desc,
    const struct ras_context *ras_ctx);

/*!
 * \brief Handle a direct CMN S3(AE) ERI/FHI interrupt.
 *
 * \param[in] desc RAS interrupt descriptor.
 *
 * \retval FWK_SUCCESS on success.
 * \retval <0 on failure.
 */
int32_t cmn_s3_ras_interrupt_handler(const struct mod_ras_isr_desc *desc);

/*!
 * \brief Snapshot and clear a CMN S3(AE) RAS fault reported through FMU.
 *
 * \param[in] handle CMN RAS context handle.
 * \param[out] proc_in_progress Fault processing state.
 *
 * \retval FWK_SUCCESS on success.
 * \retval <0 on failure.
 */
int32_t cmn_s3_ras_take_snapshot_and_clear_status(
    const mod_ras_handle handle,
    bool *proc_in_progress);

/*!
 * \brief Handle a CMN S3(AE) RAS fault reported through FMU.
 *
 * \param[in] handle CMN RAS context handle.
 * \param[in] event type
 * \param[in] event params
 *
 * \retval FWK_SUCCESS on success.
 * \retval <0 on failure.
 */
int32_t cmn_s3_ras_fmu_notify_handler(
    const mod_ras_handle handle,
    enum mod_ras_event_type event,
    event_params params);

#endif /* CMN_S3_RAS_HANDLER_H */
