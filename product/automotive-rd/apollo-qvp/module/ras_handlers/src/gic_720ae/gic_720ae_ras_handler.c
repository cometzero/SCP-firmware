/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#include "cper/cper.h"
#include "cper/cper_types.h"
#include "internal/gic_720ae/gic_720ae_context.h"
#include "internal/gic_720ae/gic_720ae_ppi_error_recovery.h"
#include "internal/gic_720ae/gic_720ae_ras_handler.h"
#include "internal/gic_720ae/gic_720ae_sgi_error_recovery.h"
#include "internal/gic_720ae/gic_720ae_spi_error_recovery.h"
#include "internal/ras_defines.h"
#include "internal/ras_ffh.h"
#include "si0_mmap.h"

#include <fwk_log.h>
#include <fwk_math.h>
#include <fwk_status.h>

#include <stdbool.h>

#define LSB_GET(value) ((value) & -(value))

/*! Static functions declarations */
int32_t process_active_gict_records(struct gic_context *gic_ctx);

static int32_t handle_gict_record(
    const struct gic_context *gic_ctx,
    uint32_t record_id);

static int32_t recover_gict_record(
    const struct gic_context *gic_ctx,
    uint32_t record_id);

mod_ras_handle gic_720ae_ras_init(
    const struct mod_ras_desc *desc,
    const struct ras_context *ras_ctx)
{
    struct gic_context *gic_ctx;
    (void)ras_ctx;

    if (desc == NULL) {
        FWK_LOG_WARN(MOD_NAME "desc is NULL");
        return NULL;
    }

    if (desc->type == MOD_RAS_DESC_TYPE_NOTIFICATION) {
        gic_ctx = gic_720ae_context_init(desc->notify_desc.base);
        if (gic_ctx == NULL) {
            FWK_LOG_WARN(
                MOD_NAME "failed to initialize GIC context for base 0x%lx",
                desc->notify_desc.base);
            return NULL;
        }
    } else {
        gic_ctx = gic_720ae_context_init(desc->isr_desc.gic.base);
        if (gic_ctx == NULL) {
            FWK_LOG_WARN(
                MOD_NAME "failed to initialize GIC context for base 0x%lx",
                desc->isr_desc.gic.base);
            return NULL;
        }
    }

    return gic_ctx;
}

int32_t gic_720ae_ras_start(const mod_ras_handle handle)
{
    struct gic_context *gic_ctx = (struct gic_context *)handle;

    if (gic_ctx == NULL) {
        FWK_LOG_WARN(MOD_NAME "gic_ctx is NULL");
        return FWK_E_PARAM;
    }

    return gic_720ae_context_start(gic_ctx);
}

int32_t gic_720ae_take_snapshot_and_clear_status(
    const mod_ras_handle handle,
    bool *proc_in_progress)
{
    struct gic_context *gic_ctx = (struct gic_context *)handle;

    if (gic_ctx == NULL) {
        FWK_LOG_WARN(MOD_NAME "gic_ctx is NULL");
        return FWK_E_PARAM;
    }

    if (proc_in_progress == NULL) {
        FWK_LOG_WARN(MOD_NAME "proc_in_progress is NULL");
        return FWK_E_PARAM;
    }

    return gic_720ae_context_take_snapshot_and_clear_status(
        gic_ctx, proc_in_progress);
}

int32_t gic_720ae_ras_interrupt_handler(const struct mod_ras_isr_desc *handle)
{
    struct gic_context *gic_ctx;
    bool proc_in_progress;

    if (handle == NULL) {
        FWK_LOG_WARN(MOD_NAME "handle is NULL");
        return FWK_E_PARAM;
    }

    gic_ctx = (struct gic_context *)handle->ras_handle;
    if (gic_ctx == NULL) {
        FWK_LOG_WARN(MOD_NAME "gic_ctx is NULL");
        return FWK_E_PARAM;
    }

    if (gic_720ae_context_take_snapshot_and_clear_status(
            gic_ctx, &proc_in_progress) != FWK_SUCCESS) {
        FWK_LOG_WARN(MOD_NAME
                     "gic_720ae_context_take_snapshot_and_clear_status failed");
        return FWK_E_PARAM;
    }

    if (proc_in_progress == true) {
        FWK_LOG_WARN(MOD_NAME "proc_in_progress true");
        return FWK_E_PARAM;
    }

    return process_active_gict_records(gic_ctx);
}

int32_t gic_720ae_fmu_notify_handler(
    mod_ras_handle handle,
    enum mod_ras_event_type event,
    event_params params)
{
    struct gic_context *gic_ctx = (struct gic_context *)handle;

    if (gic_ctx == NULL) {
        FWK_LOG_WARN(MOD_NAME "gic_ctx is NULL");
        return FWK_E_PARAM;
    }

    switch (event) {
    case MOD_RAS_EVENT_POWER_ON:
        return FWK_SUCCESS;
    case MOD_RAS_EVENT_FAULT:
        return process_active_gict_records(gic_ctx);
    default:
        return FWK_E_PARAM;
    }

    return FWK_SUCCESS;
}

int32_t process_active_gict_records(struct gic_context *gic_ctx)
{
    uint64_t pending;
    uint32_t record_id;
    cper_record_t cper_record;
    cper_generate_params_t cper_input = { 0 };
    struct acpi_generic_error_status status_block;
    int32_t status;

    if (gic_ctx == NULL) {
        FWK_LOG_WARN(MOD_NAME "gic_ctx is NULL");
        return FWK_E_PARAM;
    }

    FWK_LOG_INFO(
        MOD_NAME "GIC event processing base address = 0x%lX",
        gic_ctx->gicd_base);

    if (gic_720ae_context_get_state(gic_ctx) !=
        GIC_720AE_RAS_STATE_SNAPSHOT_READY) {
        FWK_LOG_WARN(MOD_NAME
                     "GIC event processing called with no pending snapshot");
        return FWK_E_PARAM;
    }

    gic_720ae_context_set_state(gic_ctx, GIC_720AE_RAS_STATE_PROCESSING);

    pending = gic_ctx->gict_regs_snapshot.ERRGSR;

    while (pending != 0x00) {
        /* fwk_math_log2() is being used to turn a single set bit into its bit
         * index, which is your record id */
        record_id = fwk_math_log2(LSB_GET(pending));

        cper_input.buffer = (uint8_t *)&cper_record;
        cper_input.buffer_size = sizeof(cper_record);
        cper_input.error_records =
            (uint64_t *)&gic_ctx->gict_regs_snapshot.err_regs[record_id];
        cper_input.num_error_records = CPER_RAS_NODE_ERROR_REGISTERS_COUNT;
        cper_input.type = CPER_TYPE_ARM_RAS_NODE;
        cper_input.power_status = 0x00;
        cper_input.component_type = CPER_RAS_COMPONENT_TYPE_GIC_ERROR;
        cper_input.record_id = record_id;

        status = cper_generate(cper_input);
        if (status != CPER_SUCCESS) {
            FWK_LOG_WARN(MOD_NAME "cper_generate failed");
        }

        if (FWK_SUCCESS != handle_gict_record(gic_ctx, record_id)) {
            FWK_LOG_WARN(
                MOD_NAME
                "handle_gict_record failed for base = 0x%lx record id = %u",
                (unsigned long)gic_ctx->gict_base,
                record_id);
            break;
        }

        if (status != CPER_SUCCESS) {
            break;
        }

        status =
            cper_to_estatus(&cper_record, sizeof(cper_record), &status_block);
        if (status != FWK_SUCCESS) {
            FWK_LOG_WARN(
                MOD_NAME "GIC ERR%u status block creation failed: %d",
                record_id,
                status);
            break;
        }

        status = generic_error_store(&status_block);
        if (status != FWK_SUCCESS) {
            FWK_LOG_WARN(
                MOD_NAME "GIC ERR%u status block storage failed: %d",
                record_id,
                status);
            break;
        }

        generic_error_notify_ap();

        pending &= pending - 0x01;
    }

    gic_720ae_context_set_state(gic_ctx, GIC_720AE_RAS_STATE_IDLE);

    if (pending == 0x00) {
        return FWK_SUCCESS;
    } else {
        return FWK_E_PARAM;
    }
}

static int32_t handle_gict_record(
    const struct gic_context *gic_ctx,
    uint32_t record_id)
{
    if (gic_ctx == NULL) {
        FWK_LOG_WARN(MOD_NAME "gic_ctx is NULL");
        return FWK_E_PARAM;
    }

    if (record_id >= NUM_OF_ERROR_RECORDS_MAX) {
        FWK_LOG_WARN(MOD_NAME "invalid record ID = %u", record_id);
        return FWK_E_PARAM;
    }

    if ((gic_ctx->gict_regs_snapshot.err_regs[record_id].ERRXSTATUS &
         GICT_ERR_STATUS_V) == 0x00) {
        FWK_LOG_WARN(
            MOD_NAME
            "handle_gict_record failed for record id = %u status = %llu is "
            "invalid",
            record_id,
            (unsigned long long)gic_ctx->gict_regs_snapshot.err_regs[record_id]
                .ERRXSTATUS);
        return FWK_SUCCESS;
    }

    return recover_gict_record(gic_ctx, record_id);
}

static int32_t recover_gict_record(
    const struct gic_context *gic_ctx,
    uint32_t record_id)
{
    if (gic_ctx == NULL) {
        FWK_LOG_WARN(MOD_NAME "gic_ctx is NULL");
        return FWK_E_PARAM;
    }

    /* AP GIC recovery is currently not supported - instead a cold reset should
     * be triggered*/
    if ((gic_ctx->gicd_base != SI0_GICD_BASE) &&
        ((record_id == 2) || (record_id == 4) || (record_id == 8))) {
        int32_t reset_status = mod_ras_request_cold_reset();
        if (reset_status != FWK_SUCCESS) {
            FWK_LOG_ERR(
                MOD_NAME "cold reset request failed status=%d", reset_status);
        } else {
            FWK_LOG_WARN(
                MOD_NAME
                "ERR%u recovery skipped for AP GIC base - Cold reset triggered",
                record_id);
        }

        return reset_status;
    }

    switch (record_id) {
    case 0:
        FWK_LOG_INFO(MOD_NAME
                     "ERR0 record received; no SCP recovery is required.");
        return FWK_SUCCESS;
    case 1:
        FWK_LOG_INFO(MOD_NAME
                     "ERR1 SPI RAM CE: No GIC recovery action is required.");
        return FWK_SUCCESS;
    case 2:
        FWK_LOG_INFO(MOD_NAME "SPI_ERROR record received; handling recovery.");
        return handle_gic_720ae_spi_error_recovery(gic_ctx);
    case 3:
        FWK_LOG_INFO(MOD_NAME
                     "ERR3 SGI RAM CE: No GIC recovery action is required.");
        return FWK_SUCCESS;
    case 4:
        FWK_LOG_INFO(MOD_NAME "SGI_ERROR record received; handling recovery.");
        return handle_gic_720ae_sgi_error_recovery(gic_ctx);
    case 5:
    case 6:
        FWK_LOG_WARN(
            MOD_NAME
            "ERR%u TGT_SPI RAM error reported; no SCP recovery action "
            "required.",
            record_id);
        return FWK_SUCCESS;
    case 7:
        FWK_LOG_WARN(
            MOD_NAME
            "ERR%u PPI RAM error reported; no SCP recovery action required.",
            record_id);
        return FWK_SUCCESS;
    case 8:
        FWK_LOG_WARN(MOD_NAME
                     "PPI_ERROR PPI RAM error received; handling recovery.");
        return handle_gic_720ae_ppi_error_ppi_uer_recovery(gic_ctx);
    case 9:
    case 10:
        FWK_LOG_WARN(
            MOD_NAME
            "ERR%u LPI RAM error reported; no SCP recovery action required.",
            record_id);
        return FWK_SUCCESS;
    case 11:
    case 12:
        FWK_LOG_WARN(
            MOD_NAME
            "ERR%u PTS RAM error reported; no SCP recovery action required.",
            record_id);
        return FWK_SUCCESS;
    case 13:
    case 14:
        FWK_LOG_WARN(
            MOD_NAME
            "ERR%u TGT-LPI RAM error reported; no SCP recovery action "
            "required.",
            record_id);
        return FWK_SUCCESS;
    case 15:
    case 16:
        FWK_LOG_WARN(
            MOD_NAME
            "ERR%u VICM RAM correctable error reported; no SCP recovery action "
            "required.",
            record_id);
        return FWK_SUCCESS;
    case 17:
    case 18:
        FWK_LOG_WARN(
            MOD_NAME
            "ERR%u VSPA RAM correctable error reported; no SCP recovery action "
            "required.",
            record_id);
        return FWK_SUCCESS;
    case 19:
    case 20:
        FWK_LOG_WARN(
            MOD_NAME
            "ERR%u  VTGT_VSTR RAM correctable error reported; no SCP recovery "
            "action required",
            record_id);
        return FWK_SUCCESS;
    case 21 ... 61:
        FWK_LOG_WARN(
            MOD_NAME
            "ERR%u requires software correction; no automatic recovery is "
            "attempted.",
            record_id);
        return FWK_SUCCESS;

    default:
        return FWK_SUCCESS;
    }
}
