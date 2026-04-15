/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "internal/ap_ras_handler.h"
#include "internal/gic_ras_handler.h"
#include "internal/ras_defines.h"

#include <mod_fmu.h>
#include <mod_ras_handlers.h>

#include <fwk_arch.h>
#include <fwk_id.h>
#include <fwk_log.h>
#include <fwk_math.h>
#include <fwk_mm.h>
#include <fwk_mmio.h>
#include <fwk_module.h>
#include <fwk_module_idx.h>
#include <fwk_notification.h>
#include <fwk_status.h>

typedef int32_t (*intr_handler_func)(const struct mod_ras_isr_desc *desc);

static intr_handler_func handler_array[] = {
    ap_cpu_intr_handler,
    ap_cpu_intr_handler,
    ap_cpu_intr_handler,
    ap_cpu_intr_handler,
};

enum ras_fmu_fault_type {
    RAS_FMU_FAULT_UNKNOWN = 0,
    RAS_FMU_FAULT_GIC,
};

static struct ras_context ras_ctx;

static int32_t ras_set_interrupt_configuration(
    const struct mod_ras_isr_desc *desc);

static enum ras_fmu_fault_type get_fmu_fault_type(
    const struct mod_fmu_fault_notification_params *params);

static bool is_gict_fmu_fault(
    const struct mod_fmu_fault_notification_params *params);

/* Do a linear search to see if the RAS desc matches the arrived interrupt */
static int32_t find_descriptor_idx(uint32_t intr)
{
    uint32_t idx = 0;
    for (; idx < ras_ctx.desc_count; idx++) {
        if (ras_ctx.descriptors[idx].interrupt_no == intr) {
            return idx;
        }
    }
    return FWK_E_PARAM;
}

static int32_t mod_ras_handler_init(
    fwk_id_t module_id,
    uint32_t element_count,
    const void *data)
{
    int32_t status = FWK_E_PARAM;

    (void)module_id;

    if (element_count == 0) {
        FWK_LOG_WARN("%s element_count is 0", MOD_NAME);
        return FWK_E_PARAM;
    }

    if (element_count > FWK_ARRAY_SIZE(handler_array)) {
        FWK_LOG_WARN(
            "%s element_count %u exceeds handler count",
            MOD_NAME,
            element_count);
        return FWK_E_PARAM;
    }

    if (data == NULL) {
        FWK_LOG_WARN("%s data is NULL", MOD_NAME);
        return FWK_E_PARAM;
    }

    FWK_LOG_INFO("%s Initializing", MOD_NAME);

    /* Initialise space for descriptors */
    ras_ctx.descriptors =
        fwk_mm_calloc(element_count, sizeof(struct mod_ras_isr_desc));
    ras_ctx.desc_count = element_count;
    ras_ctx.ras_config = data;

    status = ap_cpu_ras_init(&ras_ctx);
    if (status != FWK_SUCCESS) {
        FWK_LOG_INFO("%s ap_cpu_ras_init failed status = %d", MOD_NAME, status);
        return status;
    }

    status = gic_ras_init(&ras_ctx);
    if (status != FWK_SUCCESS) {
        FWK_LOG_INFO("%s gic_ras_init failed status = %d", MOD_NAME, status);
        return status;
    }

    return status;
}

static int32_t mod_ras_handler_start(fwk_id_t id)
{
    int32_t status = FWK_E_PARAM;
    const struct mod_ras_isr_desc *desc;

    if (ras_ctx.descriptors == NULL) {
        FWK_LOG_WARN("%s ras_ctx.descriptorsis NULL", MOD_NAME);
        return FWK_E_HANDLER;
    }

    /* Iterate all IP interrupt descriptions and set Intr Configuration */
    for (uint32_t idx = 0; idx < ras_ctx.desc_count; idx++) {
        desc = &ras_ctx.descriptors[idx];

        status = ras_set_interrupt_configuration(desc);
        if (status != FWK_SUCCESS) {
            FWK_LOG_WARN(
                "%s ras_set_interrupt_configuration failed error=%d",
                MOD_NAME,
                status);
            return status;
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
                "%s fwk_notification_subscribe failed error=%d",
                MOD_NAME,
                status);
            return status;
        }
    }
#endif

    return status;
}

/* Generic RAS interrupt handler  */
static void ras_intr_handler()
{
    uint32_t intr;
    int32_t desc_idx;
    intr_handler_func intr_handler_ptr;
    const struct mod_ras_isr_desc *desc;

    /* Retrieve  Interrupt Number */
    fwk_interrupt_get_current(&intr);
    /* Find the descriptor from the Interrupt number */
    desc_idx = find_descriptor_idx(intr);

    if (desc_idx < 0) {
        FWK_LOG_WARN("%s interrupt %u has no descriptor", MOD_NAME, intr);
        fwk_interrupt_clear_pending(intr);
        return;
    }

    desc = &ras_ctx.descriptors[desc_idx];

    if ((desc->err_records_base == NULL) || (desc->err_record_count == 0U)) {
        FWK_LOG_WARN("%s interrupt %u missing error records", MOD_NAME, intr);
        fwk_interrupt_clear_pending(intr);
        return;
    }

    intr_handler_ptr = handler_array[desc_idx];

    intr_handler_ptr(desc);

    fwk_interrupt_clear_pending(intr);
}

/* Generic RAS notification handler  */
static int32_t ras_notification_handler(
    const struct fwk_event *event,
    struct fwk_event *resp_event)
{
    const struct mod_fmu_fault_notification_params *params;

    (void)resp_event;

    if (event == NULL) {
        FWK_LOG_WARN("%s event is NULL", MOD_NAME);
        return FWK_E_PARAM;
    }

    if (!fwk_id_is_equal(event->id, mod_fmu_notification_id_fault)) {
        return FWK_SUCCESS;
    }

    params = (const struct mod_fmu_fault_notification_params *)event->params;
    switch (get_fmu_fault_type(params)) {
    case RAS_FMU_FAULT_GIC:
        return gic_ras_process_fmu_notification();

    case RAS_FMU_FAULT_UNKNOWN:
    default:
        return FWK_SUCCESS;
    }

    return FWK_SUCCESS;
}

static int32_t ras_set_interrupt_configuration(
    const struct mod_ras_isr_desc *desc)
{
    int32_t status = FWK_E_PARAM;

    if (desc == NULL) {
        FWK_LOG_WARN("%s desc is NULL", MOD_NAME);
        return status;
    }

    /* Set the interrupt trigger type */
    status = fwk_interrupt_configure(
        desc->interrupt_no, desc->interrupt_trigger_type);
    if (status != FWK_SUCCESS) {
        FWK_LOG_WARN(
            "%s fwk_interrupt_configure failed with status %d",
            MOD_NAME,
            status);
        return status;
    }

    status = fwk_interrupt_set_priority(
        desc->interrupt_no, desc->interrupt_priority);
    if (status != FWK_SUCCESS) {
        FWK_LOG_WARN(
            "%s fwk_interrupt_set_priority failed with status %d",
            MOD_NAME,
            status);
        return status;
    }

    switch (desc->ip_type) {
    case TYPE_CPU_IP:
        status = fwk_interrupt_set_isr(desc->interrupt_no, &ras_intr_handler);
        if (status != FWK_SUCCESS) {
            FWK_LOG_WARN(
                "%s fwk_interrupt_set_isr failed with status %d",
                MOD_NAME,
                status);
            return status;
        }
        break;
    default:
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
        FWK_LOG_WARN("%s data is NULL", MOD_NAME);
        return FWK_E_PARAM;
    }

    desc_idx = fwk_id_get_element_idx(element_id);

    if (desc_idx >= ras_ctx.desc_count) {
        FWK_LOG_WARN("%s invalid descriptor index %u", MOD_NAME, desc_idx);
        return FWK_E_PARAM;
    }

    ras_ctx.descriptors[desc_idx] = *(struct mod_ras_isr_desc *)data;

    return FWK_SUCCESS;
}

static bool is_gict_fmu_fault(
    const struct mod_fmu_fault_notification_params *params)
{
    const struct mod_ras_config *config = ras_ctx.ras_config;

    if ((config == NULL) || (params == NULL) || (config->gict.base == 0U)) {
        return false;
    }

    if (params->fault.device_idx != config->gict.fmu_device_idx) {
        return false;
    }

    return (params->fault.node_idx == config->gict.fault_node_idx) ||
        (params->fault.node_idx == config->gict.err_node_idx);
}

static enum ras_fmu_fault_type get_fmu_fault_type(
    const struct mod_fmu_fault_notification_params *params)
{
    if (is_gict_fmu_fault(params)) {
        return RAS_FMU_FAULT_GIC;
    }

    return RAS_FMU_FAULT_UNKNOWN;
}

static int32_t ras_handler_bind(fwk_id_t id, uint32_t round)
{
    int32_t status = FWK_E_PARAM;

    if (round > 0) {
        FWK_LOG_WARN("%s round is larger then 0", MOD_NAME);
        return FWK_SUCCESS;
    }

    if (ras_ctx.ras_config == NULL) {
        FWK_LOG_WARN("%s ras_ctx.ras_config is NULL", MOD_NAME);
        return FWK_E_HANDLER;
    }

    fwk_id_t ssu_api_id =
        FWK_ID_API_INIT(FWK_MODULE_IDX_SSU, MOD_SSU_SYS_API_IDX);

    status = fwk_module_bind(
        ras_ctx.ras_config->ssu_sys_elem_id,
        ssu_api_id,
        &ras_ctx.ssu_sys_reg_api_ctx);
    if (status != FWK_SUCCESS) {
        FWK_LOG_WARN(
            "%s fwk_module_bind failed with status = %d", MOD_NAME, status);
    }

    return status;
}

const struct fwk_module module_ras_handlers = {
    .type = FWK_MODULE_TYPE_SERVICE,
    .init = mod_ras_handler_init,
    .start = mod_ras_handler_start,
    .element_init = mod_ras_handler_elements_init,
    .bind = ras_handler_bind,
#ifdef BUILD_HAS_NOTIFICATION
    .process_notification = ras_notification_handler,
#endif
};
