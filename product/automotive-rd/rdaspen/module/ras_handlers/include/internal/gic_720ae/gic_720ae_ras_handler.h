/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#ifndef GIC_720AE_RAS_HANDLER_H
#define GIC_720AE_RAS_HANDLER_H

#include "mod_ras_handlers.h"

#include <stdbool.h>
#include <stdint.h>

struct gic_context;

/*!
 * \brief init gic ras module .
 *
 * \param[in] desc GIC FMU notification descriptor.
 * \param[in] ras_ctx RAS module context.
 *
 * \return GIC RAS handle, or NULL on failure.
 */
mod_ras_handle gic_720ae_ras_init(
    const struct mod_ras_desc *desc,
    const struct ras_context *ras_ctx);

/*!
 * \brief start gic ras module .
 *
 * \param[in] handle GIC RAS context handle
 *
 * \retval < 0 on failure
 */
int32_t gic_720ae_ras_start(const mod_ras_handle handle);

/*!
 * \brief the function is responsible for handling the notification received
 * from the FMU for GIC
 *
 * \param[in] desc notification descriptor
 * \param[in] event type
 * \param[in] event params
 * \retval FWK_SUCCESS on success
 * \retval < 0 on failure
 */
int32_t gic_720ae_fmu_notify_handler(
    const mod_ras_handle handle,
    enum mod_ras_event_type event,
    event_params params);

/*!
 * \brief the function is responsible for handling the interrupt received
 * from the FMU for GIC
 *
 * \param[in] desc notification descriptor
 * \retval FWK_SUCCESS on success
 * \retval < 0 on failure
 */
int32_t gic_720ae_ras_interrupt_handler(const struct mod_ras_isr_desc *handle);

/*!
 * \brief the function is responsible for taking a snapshot of the registers
 * and, clear the status register
 *
 * \param[in] handle GIC RAS context handle
 * \param[out] proc_in_progress indicates whether a previous fault is processing
 * \retval FWK_SUCCESS on success
 * \retval < 0 on failure
 */
int32_t gic_720ae_take_snapshot_and_clear_status(
    const mod_ras_handle handle,
    bool *proc_in_progress);

#endif /* GIC_720AE_RAS_HANDLER_H */
