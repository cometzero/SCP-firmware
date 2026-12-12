/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef R82AE_RAS_HANDLER_H
#define R82AE_RAS_HANDLER_H

#include <mod_ras_handlers.h>

/*!
 * \brief Initialize an R82AE RAS context.
 *
 * \param[in] desc RAS descriptor that contains the R82AE notification data.
 * \param[in] ras_ctx RAS module context.
 *
 * \return R82AE RAS context handle on success.
 * \retval NULL on failure.
 */
mod_ras_handle r82ae_ras_init(
    const struct mod_ras_desc *desc,
    const struct ras_context *ras_ctx);

/*!
 * \brief Enable R82AE RAS record reporting.
 *
 * Enables reporting for all R82AE records modeled by the context.
 *
 * \param[in] handle R82AE RAS context handle.
 *
 * \retval FWK_SUCCESS on success.
 * \retval FWK_E_PARAM if the handle is invalid.
 */
int32_t r82ae_ras_start(const mod_ras_handle handle);

/*!
 * \brief Snapshot active R82AE RAS records and clear their status.
 *
 * \param[in] handle R82AE RAS context handle.
 * \param[out] proc_in_progress Flag indicating whether processing is in
 * progress.
 *
 * \retval FWK_SUCCESS on success.
 * \retval FWK_E_PARAM if an input parameter is invalid.
 * \retval FWK_E_STATE if an active record cannot be cleared.
 */
int32_t r82ae_take_snapshot_and_clear_status(
    mod_ras_handle handle,
    bool *proc_in_progress);

/*!
 * \brief Process R82AE records captured by the latest snapshot.
 *
 * \param[in] handle R82AE RAS context handle.
 * \param[in] event type
 * \param[in] event params
 * \retval FWK_SUCCESS on success.
 * \retval FWK_E_PARAM if the handle is invalid.
 * \retval FWK_E_STATE if there is no pending snapshot.
 */
int32_t r82ae_notify_handler(
    mod_ras_handle handle,
    enum mod_ras_event_type event,
    event_params params);

#endif /* R82AE_RAS_HANDLER_H */
