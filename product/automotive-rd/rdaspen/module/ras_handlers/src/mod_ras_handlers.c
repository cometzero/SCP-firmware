/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "internal/ap_ras_handler.h"
#include "internal/cmn_s3/cmn_s3_ras_handler.h"
#include "internal/gic_720ae/gic_720ae_context.h"
#include "internal/gic_720ae/gic_720ae_ras_handler.h"
#include "internal/ras_defines.h"

#include <mod_cmn_cyprus.h>
#include <mod_fmu.h>
#ifdef BUILD_HAS_MOD_PFDI_MONITOR
#    include <mod_pfdi_monitor.h>
#endif
#include <mod_ras_handlers.h>
#include <mod_scmi_system_power.h>
#include <mod_ssu.h>

#include <fwk_arch.h>
#include <fwk_core.h>
#include <fwk_id.h>
#include <fwk_list.h>
#include <fwk_log.h>
#include <fwk_math.h>
#include <fwk_mm.h>
#include <fwk_mmio.h>
#include <fwk_module.h>
#include <fwk_module_idx.h>
#include <fwk_notification.h>
#include <fwk_status.h>

#define NOTIFY_COLD_RESET_EVENT_RETRIES (10)

static struct ras_context ras_ctx;
static const struct mod_scmi_system_power_reset_api *system_power_reset_api;
static bool cold_reset_pending;

enum mod_ras_event_idx {
    MOD_RAS_EVENT_IDX_COLD_RESET,
    MOD_RAS_EVENT_IDX_COUNT,
};

static int32_t ras_set_interrupt_configuration(
    const struct mod_ras_isr_desc *desc);

static int32_t find_isr_descriptor_idx(uint32_t intr);

static int32_t ras_process_bind_request(
    fwk_id_t requester_id,
    fwk_id_t target_id,
    fwk_id_t api_id,
    const void **api);

static int32_t ras_process_event(
    const struct fwk_event *event,
    struct fwk_event *resp_event);

static int32_t ras_take_snapshot_and_clear_status(
    struct mod_fmu_fault_notification_params *params,
    bool *proc_in_progress);

static const struct mod_ras_api ras_api = {
    .take_snapshot_and_clear_status = ras_take_snapshot_and_clear_status,
};

int32_t mod_ras_request_cold_reset(void)
{
    int status;
    struct fwk_event event = {
        .id = FWK_ID_EVENT(
            FWK_MODULE_IDX_RAS_HANDLERS, MOD_RAS_EVENT_IDX_COLD_RESET),
        .target_id = FWK_ID_MODULE(FWK_MODULE_IDX_RAS_HANDLERS),
        .source_id = FWK_ID_MODULE(FWK_MODULE_IDX_RAS_HANDLERS),
    };

    if (cold_reset_pending) {
        FWK_LOG_INFO(MOD_NAME "cold reset request already pending");
        return FWK_SUCCESS;
    }

    status = fwk_put_event(&event);
    if (status == FWK_SUCCESS) {
        cold_reset_pending = true;
    }

    return status;
}

#ifdef BUILD_HAS_MOD_PFDI_MONITOR
static const fwk_id_t mod_pfdi_monitor_notification_id_power_on =
    FWK_ID_NOTIFICATION_INIT(
        FWK_MODULE_IDX_PFDI_MONITOR,
        PFDI_MONITOR_NOTIFICATION_IDX_POWER_ON);
#endif

static int32_t mod_ras_handler_init(
    fwk_id_t module_id,
    uint32_t element_count,
    const void *data)
{
    (void)module_id;

    if (element_count == 0) {
        FWK_LOG_WARN(MOD_NAME "element_count is 0");
        return FWK_E_PARAM;
    }

    if (data == NULL) {
        FWK_LOG_WARN(MOD_NAME "data is NULL");
        return FWK_E_PARAM;
    }

    FWK_LOG_INFO(MOD_NAME "Initializing");

    /* Initialise space for descriptors */
    ras_ctx.descriptors =
        fwk_mm_calloc(element_count, sizeof(struct mod_ras_desc));
    if (ras_ctx.descriptors == NULL) {
        FWK_LOG_WARN(MOD_NAME "failed to allocate descriptors");
        return FWK_E_NOMEM;
    }

#ifdef BUILD_HAS_SCMI_NOTIFICATIONS
    int32_t status = fwk_module_bind(
        FWK_ID_MODULE(FWK_MODULE_IDX_SCMI_SYSTEM_POWER),
        FWK_ID_API(
            FWK_MODULE_IDX_SCMI_SYSTEM_POWER,
            MOD_SCMI_SYSTEM_POWER_API_IDX_RESET),
        &system_power_reset_api);
    if (status != FWK_SUCCESS) {
        FWK_LOG_WARN(
            MOD_NAME "SCMI system power API bind failed with status = %d",
            status);
        return status;
    }
#endif

    ras_ctx.desc_count = element_count;
    ras_ctx.ras_config = data;

    return FWK_SUCCESS;
}
static int32_t mod_ras_handler_start(fwk_id_t id)
{
    int32_t status = FWK_SUCCESS;
    struct mod_ras_desc *desc;

    if (!fwk_id_is_type(id, FWK_ID_TYPE_MODULE)) {
        return FWK_SUCCESS;
    }

    if (ras_ctx.descriptors == NULL) {
        FWK_LOG_WARN(MOD_NAME "ras_ctx.descriptors is NULL");
        return FWK_E_HANDLER;
    }

    /* Iterate all IP interrupt descriptions and set Intr Configuration */
    for (uint32_t idx = 0; idx < ras_ctx.desc_count; idx++) {
        desc = &ras_ctx.descriptors[idx];

        if (desc->type == MOD_RAS_DESC_TYPE_ISR) {
            if (desc->isr_desc.init_func != NULL) {
                desc->isr_desc.ras_handle =
                    desc->isr_desc.init_func(desc, &ras_ctx);
                if (desc->isr_desc.ras_handle == NULL) {
                    FWK_LOG_WARN(MOD_NAME "ISR init func failed");
                    return FWK_E_HANDLER;
                }
            }

            status = ras_set_interrupt_configuration(&desc->isr_desc);
            if (status != FWK_SUCCESS) {
                FWK_LOG_WARN(
                    MOD_NAME "ras_set_interrupt_configuration failed error=%d",
                    status);
                return status;
            }
        } else if (desc->type == MOD_RAS_DESC_TYPE_NOTIFICATION) {
            if (desc->notify_desc.init_func != NULL) {
                desc->notify_desc.ras_handle =
                    desc->notify_desc.init_func(desc, &ras_ctx);
                if (desc->notify_desc.ras_handle == NULL) {
                    FWK_LOG_WARN(MOD_NAME "notification init func failed");
                    return FWK_E_HANDLER;
                }
            }
        } else {
            FWK_LOG_WARN(MOD_NAME "unsupported descriptor type %u", desc->type);
            return FWK_E_PARAM;
        }
    }

#ifdef BUILD_HAS_NOTIFICATION
    if (fwk_id_is_type(id, FWK_ID_TYPE_MODULE)) {
        status = fwk_notification_subscribe(
            mod_fmu_notification_id_fault,
            FWK_ID_MODULE(FWK_MODULE_IDX_FMU),
            id);
        if (status != FWK_SUCCESS) {
            FWK_LOG_WARN(
                MOD_NAME "fwk_notification_subscribe failed error=%d", status);
            return status;
        }

#    ifdef BUILD_HAS_MOD_PFDI_MONITOR
        status = fwk_notification_subscribe(
            mod_pfdi_monitor_notification_id_power_on,
            FWK_ID_MODULE(FWK_MODULE_IDX_PFDI_MONITOR),
            id);
        if (status != FWK_SUCCESS) {
            FWK_LOG_WARN(
                MOD_NAME "PFDI power-on notification subscribe failed error=%d",
                status);
            return status;
        }
#    endif
    }
#endif

    for (uint32_t idx = 0; idx < ras_ctx.desc_count; idx++) {
        desc = &ras_ctx.descriptors[idx];

        if (desc->type == MOD_RAS_DESC_TYPE_ISR) {
            if (desc->isr_desc.start_func != NULL) {
                status = desc->isr_desc.start_func(desc->isr_desc.ras_handle);
                if (status != FWK_SUCCESS) {
                    FWK_LOG_WARN(MOD_NAME "start func failed error=%d", status);
                    return status;
                }
            }
        } else if (desc->type == MOD_RAS_DESC_TYPE_NOTIFICATION) {
            if ((desc->notify_desc.start_func != NULL) &&
                (desc->notify_desc.start_mode ==
                 MOD_RAS_START_MODE_IMMEDIATE)) {
                status =
                    desc->notify_desc.start_func(desc->notify_desc.ras_handle);
                if (status != FWK_SUCCESS) {
                    FWK_LOG_WARN(MOD_NAME "start func failed error=%d", status);
                    return status;
                }
            }
        } else {
            FWK_LOG_WARN(MOD_NAME "unsupported descriptor type %u", desc->type);
            return FWK_E_PARAM;
        }
    }

    return status;
}

/* Generic RAS interrupt handler  */
static void ras_intr_handler()
{
    uint32_t intr;
    int32_t desc_idx;
    const struct mod_ras_isr_desc *desc;

    /* Retrieve  Interrupt Number */
    fwk_interrupt_get_current(&intr);

    fwk_interrupt_clear_pending(intr);

    /* Find the descriptor from the Interrupt number */
    desc_idx = find_isr_descriptor_idx(intr);

    if (desc_idx < 0) {
        FWK_LOG_WARN(MOD_NAME "interrupt %u has no descriptor", intr);
        return;
    }

    if (ras_ctx.descriptors[desc_idx].type != MOD_RAS_DESC_TYPE_ISR) {
        FWK_LOG_WARN(MOD_NAME "interrupt %u matched non-ISR descriptor", intr);
        return;
    }

    desc = &ras_ctx.descriptors[desc_idx].isr_desc;

    desc->intr_func(desc);
}

static int32_t ras_take_snapshot_and_clear_status(
    struct mod_fmu_fault_notification_params *params,
    bool *proc_in_progress)
{
    if ((params == NULL) || (proc_in_progress == NULL)) {
        return FWK_E_PARAM;
    }

    *proc_in_progress = false;

    for (uint32_t idx = 0; idx < ras_ctx.desc_count; idx++) {
        const struct mod_fmu_ras_notification_desc *desc;

        if (ras_ctx.descriptors[idx].type != MOD_RAS_DESC_TYPE_NOTIFICATION) {
            continue;
        }

        desc = &ras_ctx.descriptors[idx].notify_desc;
        if ((desc->device_idx != params->fault.device_idx) ||
            ((desc->node_ce_idx != params->fault.node_idx) &&
             (desc->node_nce_idx != params->fault.node_idx)) ||
            (desc->sm_idx != params->fault.sm_idx)) {
            continue;
        }

        if (desc->snapshot_func == NULL) {
            return FWK_SUCCESS;
        }

        return desc->snapshot_func(desc->ras_handle, proc_in_progress);
    }

    return FWK_SUCCESS;
}

/* Generic RAS notification handler  */
static int32_t ras_notification_handler(
    const struct fwk_event *event,
    struct fwk_event *resp_event)
{
    const struct mod_fmu_fault_notification_params *params;
    const struct mod_fmu_ras_notification_desc *desc;

    int32_t status;

    (void)resp_event;

    if (event == NULL) {
        FWK_LOG_WARN(MOD_NAME "event is NULL");
        return FWK_E_PARAM;
    }

#ifdef BUILD_HAS_MOD_PFDI_MONITOR
    if (fwk_id_is_equal(event->id, mod_pfdi_monitor_notification_id_power_on)) {
        for (uint32_t idx = 0; idx < ras_ctx.desc_count; idx++) {
            if (ras_ctx.descriptors[idx].type !=
                MOD_RAS_DESC_TYPE_NOTIFICATION) {
                continue;
            }

            desc = &ras_ctx.descriptors[idx].notify_desc;
            if ((desc->start_mode != MOD_RAS_START_MODE_ON_EVENT) ||
                (desc->notify_func == NULL)) {
                continue;
            }

            status = desc->notify_func(
                desc->ras_handle, MOD_RAS_EVENT_POWER_ON, event->params);
            if (status != FWK_SUCCESS) {
                FWK_LOG_WARN(MOD_NAME "notify_func failed error=%d", status);
                return status;
            }
        }

        return FWK_SUCCESS;
    }
#endif

    if (fwk_id_is_equal(event->id, mod_fmu_notification_id_fault)) {
        params =
            (const struct mod_fmu_fault_notification_params *)event->params;
        if (params == NULL) {
            FWK_LOG_WARN(MOD_NAME "notification params are NULL");
            return FWK_E_PARAM;
        }

        for (uint32_t idx = 0; idx < ras_ctx.desc_count; idx++) {
            if (ras_ctx.descriptors[idx].type !=
                MOD_RAS_DESC_TYPE_NOTIFICATION) {
                continue;
            }

            desc = &ras_ctx.descriptors[idx].notify_desc;
            if ((desc->device_idx != params->fault.device_idx) ||
                ((desc->node_ce_idx != params->fault.node_idx) &&
                 (desc->node_nce_idx != params->fault.node_idx)) ||
                (desc->sm_idx != params->fault.sm_idx)) {
                continue;
            }

            if (desc->notify_func == NULL) {
                continue;
            }

            status = desc->notify_func(
                desc->ras_handle, MOD_RAS_EVENT_FAULT, event->params);
            if (status != FWK_SUCCESS) {
                return status;
            }
        }
    }

    return FWK_SUCCESS;
}

static int32_t ras_set_interrupt_configuration(
    const struct mod_ras_isr_desc *desc)
{
    int32_t status = FWK_E_PARAM;

    if (desc == NULL) {
        FWK_LOG_WARN(MOD_NAME "desc is NULL");
        return status;
    }

    /* Set the interrupt trigger type */
    status = fwk_interrupt_configure(
        desc->interrupt_no, desc->interrupt_trigger_type);
    if (status != FWK_SUCCESS) {
        FWK_LOG_WARN(
            MOD_NAME "fwk_interrupt_configure failed with status %d", status);
        return status;
    }

    status = fwk_interrupt_set_priority(
        desc->interrupt_no, desc->interrupt_priority);
    if (status != FWK_SUCCESS) {
        FWK_LOG_WARN(
            MOD_NAME "fwk_interrupt_set_priority failed with status %d",
            status);
        return status;
    }

    status = fwk_interrupt_set_isr(desc->interrupt_no, &ras_intr_handler);
    if (status != FWK_SUCCESS) {
        FWK_LOG_WARN(
            MOD_NAME "fwk_interrupt_set_isr failed with status %d", status);
        return status;
    }

    return fwk_interrupt_enable(desc->interrupt_no);
}

static int32_t mod_ras_handler_elements_init(
    fwk_id_t element_id,
    uint32_t sub_element_count,
    const void *data)
{
    uint32_t desc_idx;

    (void)sub_element_count;

    if (data == NULL) {
        FWK_LOG_WARN(MOD_NAME "data is NULL");
        return FWK_E_PARAM;
    }

    desc_idx = fwk_id_get_element_idx(element_id);

    if (desc_idx >= ras_ctx.desc_count) {
        FWK_LOG_WARN(MOD_NAME "invalid descriptor index %u", desc_idx);
        return FWK_E_PARAM;
    }

    ras_ctx.descriptors[desc_idx] = *(struct mod_ras_desc *)data;

    return FWK_SUCCESS;
}

static int32_t ras_handler_bind(fwk_id_t id, uint32_t round)
{
    int32_t status = FWK_E_PARAM;

    if (round > 0) {
        FWK_LOG_WARN(MOD_NAME "round is larger then 0");
        return FWK_SUCCESS;
    }

    if (ras_ctx.ras_config == NULL) {
        FWK_LOG_WARN(MOD_NAME "ras_ctx.ras_config is NULL");
        return FWK_E_HANDLER;
    }

    fwk_id_t ssu_api_id =
        FWK_ID_API_INIT(FWK_MODULE_IDX_SSU, MOD_SSU_SYS_API_IDX);
    fwk_id_t cmn_ras_api_id =
        FWK_ID_API_INIT(FWK_MODULE_IDX_CMN_CYPRUS, MOD_CMN_CYPRUS_API_IDX_RAS);

    status = fwk_module_bind(
        ras_ctx.ras_config->ssu_sys_elem_id,
        ssu_api_id,
        &ras_ctx.ssu_sys_reg_api_ctx);
    if (status != FWK_SUCCESS) {
        FWK_LOG_WARN(
            MOD_NAME "fwk_module_bind failed with status = %d", status);
        return status;
    }

    status = fwk_module_bind(
        FWK_ID_MODULE(FWK_MODULE_IDX_CMN_CYPRUS),
        cmn_ras_api_id,
        &ras_ctx.cmn_ras_api);
    if (status != FWK_SUCCESS) {
        FWK_LOG_WARN(
            MOD_NAME "CMN RAS API bind failed with status = %d", status);
        return status;
    }

    status = fwk_module_bind(
        FWK_ID_MODULE(FWK_MODULE_IDX_SCMI_SYSTEM_POWER),
        FWK_ID_API(
            FWK_MODULE_IDX_SCMI_SYSTEM_POWER,
            MOD_SCMI_SYSTEM_POWER_API_IDX_RESET),
        &system_power_reset_api);
    if (status != FWK_SUCCESS) {
        FWK_LOG_WARN(
            MOD_NAME "SCMI system power API bind failed with status = %d",
            status);
        return status;
    }

    return FWK_SUCCESS;
}

static int32_t ras_process_event(
    const struct fwk_event *event,
    struct fwk_event *resp_event)
{
    int32_t status;
    int32_t i;

    (void)resp_event;

    cold_reset_pending = false;

    if ((event == NULL) ||
        (fwk_id_get_event_idx(event->id) != MOD_RAS_EVENT_IDX_COLD_RESET)) {
        return FWK_E_PARAM;
    }

    if (system_power_reset_api == NULL) {
        return FWK_E_STATE;
    }

    for (i = 0; i < NOTIFY_COLD_RESET_EVENT_RETRIES; i++) {
        status = system_power_reset_api->notify_cold_reset();
        if (status == FWK_SUCCESS) {
            break;
        }
    }

    if (i == NOTIFY_COLD_RESET_EVENT_RETRIES) {
        FWK_LOG_WARN(MOD_NAME "Notify cold reset failed");
    }

    return status;
}

/* Do a linear search to see if the RAS desc matches the arrived interrupt */
static int32_t find_isr_descriptor_idx(uint32_t intr)
{
    uint32_t idx = 0;

    for (; idx < ras_ctx.desc_count; idx++) {
        if (ras_ctx.descriptors[idx].type != MOD_RAS_DESC_TYPE_ISR) {
            continue;
        }

        if (ras_ctx.descriptors[idx].isr_desc.interrupt_no == intr) {
            return idx;
        }
    }

    return FWK_E_PARAM;
}

static int32_t ras_process_bind_request(
    fwk_id_t requester_id,
    fwk_id_t target_id,
    fwk_id_t api_id,
    const void **api)
{
    (void)requester_id;
    (void)target_id;

    if (api == NULL) {
        return FWK_E_PARAM;
    }

    switch (fwk_id_get_api_idx(api_id)) {
    case MOD_RAS_API_IDX_SNAPSHOT:
        *api = &ras_api;
        return FWK_SUCCESS;
    default:
        return FWK_E_PARAM;
    }
}

const struct fwk_module module_ras_handlers = {
    .type = FWK_MODULE_TYPE_SERVICE,
    .api_count = MOD_RAS_API_IDX_COUNT,
    .event_count = MOD_RAS_EVENT_IDX_COUNT,
    .init = mod_ras_handler_init,
    .start = mod_ras_handler_start,
    .element_init = mod_ras_handler_elements_init,
    .bind = ras_handler_bind,
    .process_event = ras_process_event,
    .process_bind_request = ras_process_bind_request,
#ifdef BUILD_HAS_NOTIFICATION
    .process_notification = ras_notification_handler,
#endif
};
