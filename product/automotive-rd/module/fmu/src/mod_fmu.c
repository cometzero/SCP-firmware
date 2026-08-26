/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "mod_ras_handlers.h"

#include <control/mod_fmu_control_api.h>

#include <mod_fmu.h>

#include <fwk_assert.h>
#include <fwk_id.h>
#include <fwk_interrupt.h>
#include <fwk_log.h>
#include <fwk_mm.h>
#include <fwk_module.h>
#include <fwk_module_idx.h>
#include <fwk_notification.h>
#include <fwk_status.h>

#define MOD_NAME           "[FMU] "
#define FMU_ROOT_IDX       0
#define FMU_MAX_TREE_DEPTH 4

extern const struct mod_fmu_control_api fmu_control_api;

static struct {
    const struct mod_fmu_dev_config **device_config;
    unsigned int num_devices;
    const struct mod_ras_api *ras_api;
} ctx;

/*!
 * \brief Structure to store a discovered fault entry
 */
struct fmu_fault_path_entry {
    uint32_t device_idx;
    uint32_t node_idx;
};

struct fmu_fault_path {
    struct fmu_fault_path_entry entries[FMU_MAX_TREE_DEPTH];
    size_t length;
};

struct fmu_fault_report {
    struct mod_fmu_fault fault;
    bool critical;
};

static unsigned int find_next_fmu(
    unsigned int device_idx,
    unsigned int node_idx)
{
    unsigned int idx;
    size_t output_idx;
    const struct mod_fmu_dev_config *device_config;

    if (device_idx == MOD_FMU_PARENT_NONE || node_idx == MOD_FMU_PARENT_NONE) {
        return MOD_FMU_PARENT_NONE;
    }

    for (idx = 0; idx < ctx.num_devices; idx++) {
        device_config = ctx.device_config[idx];
        if (device_config->tree_node->parent != device_idx) {
            continue;
        }

        for (output_idx = 0;
             output_idx < device_config->routing->output_route_count;
             output_idx++) {
            if (device_config->routing->output_routes[output_idx]
                    .parent_node_idx == node_idx) {
                return idx;
            }
        }
    }

    return MOD_FMU_PARENT_NONE;
}

static bool discover_fault_path(struct fmu_fault_path *path)
{
    const struct mod_fmu_dev_config *cfg;
    bool (*peek_funct)(const struct mod_fmu_dev_config *, unsigned int *);
    unsigned int device_idx = FMU_ROOT_IDX;
    unsigned int node_idx;

    fwk_assert(path != NULL);

    /* Traverse through the tree root-first and push fault (device + node) onto
     * the fault path. */
    while (device_idx != MOD_FMU_PARENT_NONE) {
        /* Check if maximum tree depth reached */
        if (path->length >= FMU_MAX_TREE_DEPTH) {
            FWK_LOG_ERR(MOD_NAME "Maximum tree depth reached");
        }

        /* Find fault entry in this device */
        cfg = ctx.device_config[device_idx];
        peek_funct = cfg->hardware->impl_api->fault_peek;
        fwk_assert(peek_funct != NULL);

        /* Check if errors in this FMU and stop if not */
        if (!peek_funct(cfg, &node_idx)) {
            break;
        }

        path->entries[path->length++] = (struct fmu_fault_path_entry){
            .device_idx = device_idx,
            .node_idx = node_idx,
        };

        /* Get next device */
        device_idx = find_next_fmu(device_idx, node_idx);
    }

    return path->length != 0;
}

static void acknowledge_fault_path(
    const struct fmu_fault_path *path,
    struct mod_fmu_fault *fault)
{
    const struct mod_fmu_dev_config *cfg;
    size_t path_idx;
    bool fault_tracked = false;


    /* Set device of fault to last discovered fault */
    fault->device_idx = path->entries[path->length - 1].device_idx;

    /* Acknowledge the fault path from leaf to root. */
    for (path_idx = path->length; path_idx > 0; path_idx--) {
        cfg = ctx.device_config[path->entries[path_idx - 1].device_idx];

        cfg->hardware->impl_api->fault_ack(
            cfg,
            fault,
            path->entries[path_idx - 1].node_idx,
            &fault_tracked);
    }
}

#ifdef BUILD_HAS_NOTIFICATION
static void capture_ras_snapshot(
    struct mod_fmu_fault_notification_params *params)
{
    bool ras_fault_processing_in_progress = false;
    int status;

    fwk_assert(params != NULL);

    if ((ctx.ras_api == NULL) ||
        (ctx.ras_api->take_snapshot_and_clear_status == NULL)) {
        return;
    }

    status = ctx.ras_api->take_snapshot_and_clear_status(
        params, &ras_fault_processing_in_progress);
    if (status != FWK_SUCCESS) {
        FWK_LOG_WARN(MOD_NAME "RAS snapshot/store failed status=%d", status);
    }

    if (ras_fault_processing_in_progress) {
        FWK_LOG_WARN(MOD_NAME "RAS notification handling is in progress");
    }
}

static void send_fault_notification(const struct fmu_fault_report *report)
{
    unsigned int notifications_sent;
    struct mod_fmu_fault_notification_params *params;
    struct fwk_event event = {
        .id = mod_fmu_notification_id_fault,
        .source_id = FWK_ID_MODULE_INIT(FWK_MODULE_IDX_FMU),
    };

    fwk_assert(report != NULL);

    params = (struct mod_fmu_fault_notification_params *)event.params;
    params->critical = report->critical;
    params->fault = report->fault;

    capture_ras_snapshot(params);

    if (fwk_notification_notify(&event, &notifications_sent) != FWK_SUCCESS) {
        FWK_LOG_ERR(MOD_NAME "fwk_notification_notify failed");
        fwk_trap();
    }
}
#endif

static void report_fault(const struct fmu_fault_report *report)
{
    FWK_LOG_INFO(
        MOD_NAME "%s fault received: Device: 0x%x, Node 0x%x, SM 0x%x",
        report->critical ? "Critical" : "Non-critical",
        report->fault.device_idx,
        report->fault.node_idx,
        report->fault.sm_idx);

#ifdef BUILD_HAS_NOTIFICATION
    send_fault_notification(report);
#endif
}

static bool process_next_fault(bool critical)
{
    struct fmu_fault_path path = { 0 };
    struct fmu_fault_report report = {
        .critical = critical,
    };

    if (!discover_fault_path(&path)) {
        return false;
    }

    acknowledge_fault_path(&path, &report.fault);
    report_fault(&report);

    return true;
}

/*
 * Common interrupt handler
 */
static void fmu_isr(bool critical)
{
    unsigned int i;

    /* Discover all active fault records */
    for (i = 0; process_next_fault(critical); i++) {
        continue;
    }

    if (i == 0) {
        FWK_LOG_ERR(MOD_NAME "No error record found");
    }
}

/*
 * Critical fault ISR
 */
static void fmu_isr_critical(void)
{
    fmu_isr(true);
}

/*
 * Non-critical fault ISR
 */
static void fmu_isr_non_critical(void)
{
    fmu_isr(false);
}

/*
 * Framework Handlers
 */
static int fmu_init(
    fwk_id_t module_id,
    unsigned int element_count,
    const void *data)
{
    fwk_assert(data != NULL);
    fwk_assert(element_count > 0);

    ctx.num_devices = element_count;
    ctx.device_config =
        fwk_mm_calloc(element_count, sizeof(struct mod_fmu_dev_config *));

    return FWK_SUCCESS;
}

static int fmu_device_init(
    fwk_id_t device_id,
    unsigned int unused,
    const void *data)
{
    unsigned int element_idx = fwk_id_get_element_idx(device_id);
    const struct mod_fmu_dev_config *device_config = data;
    int (*configure)(const struct mod_fmu_config *config);
    fwk_id_t module_id;

    ctx.device_config[element_idx] = device_config;

    configure = device_config->hardware->impl_api->configure;
    if (configure == NULL) {
        return FWK_SUCCESS;
    }

    module_id = FWK_ID_MODULE(fwk_id_get_module_idx(device_id));
    return configure(fwk_module_get_data(module_id));
}

static int fmu_start(fwk_id_t id)
{
#if (PLATFORM_VARIANT == RD_ASPEN_VARIANT_FVP)
    int status;
    const struct mod_fmu_config *config = fwk_module_get_data(id);

    if (!fwk_id_is_type(id, FWK_ID_TYPE_MODULE)) {
        return FWK_SUCCESS;
    }

    status = fwk_interrupt_set_isr(config->irq_critical, &fmu_isr_critical);
    if (status != FWK_SUCCESS) {
        return status;
    }

    status =
        fwk_interrupt_set_isr(config->irq_non_critical, &fmu_isr_non_critical);
    if (status != FWK_SUCCESS) {
        return status;
    }

    status = fwk_interrupt_enable(config->irq_critical);
    if (status != FWK_SUCCESS) {
        return status;
    }

    status = fwk_interrupt_enable(config->irq_non_critical);
    if (status != FWK_SUCCESS) {
        return status;
    }
#else
    FWK_LOG_WARN(MOD_NAME
                 "FMU interrupts are disabled due to limitations in the RTL "
                 "implementation!");
#endif

    return FWK_SUCCESS;
}

static int fmu_bind(fwk_id_t id, unsigned int round)
{
    unsigned int element_idx;
    int (*func)(fwk_id_t id);
    int status;

    if (round != 0) {
        return FWK_SUCCESS;
    }

    if (fwk_id_is_type(id, FWK_ID_TYPE_MODULE)) {
        status = fwk_module_bind(
            FWK_ID_MODULE(FWK_MODULE_IDX_RAS_HANDLERS),
            FWK_ID_API(FWK_MODULE_IDX_RAS_HANDLERS, MOD_RAS_API_IDX_SNAPSHOT),
            &ctx.ras_api);
        return status;
    }

    element_idx = fwk_id_get_element_idx(id);
    func = ctx.device_config[element_idx]->hardware->impl_api->bind;

    if (func == NULL) {
        return FWK_SUCCESS;
    }

    return func(id);
}

static int fmu_process_bind_request(
    fwk_id_t requester_id,
    fwk_id_t target_id,
    fwk_id_t api_id,
    const void **api)
{
    switch (fwk_id_get_api_idx(api_id)) {
    case MOD_FMU_DEVICE_API_IDX:
        *api = &fmu_control_api;
        break;
    default:
        return FWK_E_PARAM;
    }
    return FWK_SUCCESS;
}

const struct fwk_module module_fmu = {
    .type = FWK_MODULE_TYPE_DRIVER,
    .init = fmu_init,
    .element_init = fmu_device_init,
    .start = fmu_start,
    .bind = fmu_bind,
    .api_count = MOD_FMU_API_COUNT,
    .process_bind_request = fmu_process_bind_request,
#ifdef BUILD_HAS_NOTIFICATION
    .notification_count = (unsigned int)MOD_FMU_NOTIFICATION_IDX_COUNT,
#endif
};
