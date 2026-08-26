/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "mod_ras_handlers.h"

#include <control/mod_fmu_control_api.h>

#include <mod_fmu.h>
#include <mod_timer.h>

#include <fwk_assert.h>
#include <fwk_id.h>
#include <fwk_interrupt.h>
#include <fwk_log.h>
#include <fwk_mm.h>
#include <fwk_module.h>
#include <fwk_module_idx.h>
#include <fwk_notification.h>
#include <fwk_status.h>
#include <fwk_time.h>

#define MOD_NAME           "[FMU] "
#define FMU_ROOT_IDX       0
#define FMU_MAX_TREE_DEPTH 4
#define FMU_STATUS_BUSY_MASK         FWK_BIT(0)
#define FMU_STATUS_TIMEOUT_MASK      FWK_BIT(1)
#define FMU_STATUS_BLKID_PWROFF_MASK FWK_BIT(2)
#define FMU_STATUS_BLKID_ERR_MASK    FWK_BIT(3)
#define FMU_STATUS_PROTID_ERR_MASK   FWK_BIT(4)

extern const struct mod_fmu_control_api fmu_control_api;

static struct {
    const struct mod_fmu_dev_config **device_config;
    unsigned int num_devices;
    const struct mod_ras_api *ras_api;
    fwk_id_t timer_id;
    const struct mod_timer_api *timer_api;
} ctx;

static bool transaction_complete(void *data)
{
    const volatile uint32_t *const status = data;

    return (*status & FMU_STATUS_BUSY_MASK) == 0;
}

int fmu_wait_for_transaction(
    volatile uint32_t *status,
    const char *device_name)
{
    int wait_status;
    uint32_t value;

    fwk_assert(status != NULL);
    fwk_assert(device_name != NULL);
    fwk_assert(ctx.timer_api != NULL);

    wait_status = ctx.timer_api->wait(
        ctx.timer_id,
        FWK_MS(100),
        transaction_complete,
        (void *)status);
    if (wait_status != FWK_SUCCESS) {
        FWK_LOG_ERR(MOD_NAME "%s transaction timed out", device_name);
        return wait_status;
    }

    value = *status;
    if (value & FMU_STATUS_TIMEOUT_MASK) {
        FWK_LOG_ERR(MOD_NAME "%s transaction timed out", device_name);
        return FWK_E_TIMEOUT;
    }
    if (value & FMU_STATUS_BLKID_PWROFF_MASK) {
        FWK_LOG_ERR(MOD_NAME "%s block powered off", device_name);
        return FWK_E_DEVICE;
    }
    if (value & FMU_STATUS_BLKID_ERR_MASK) {
        FWK_LOG_ERR(MOD_NAME "%s has an invalid block ID", device_name);
        return FWK_E_PARAM;
    }
    if (value & FMU_STATUS_PROTID_ERR_MASK) {
        FWK_LOG_ERR(MOD_NAME "%s has an invalid protection ID", device_name);
        return FWK_E_PARAM;
    }

    return FWK_SUCCESS;
}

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

static int discover_fault_path(
    struct fmu_fault_path *path,
    bool *fault_found)
{
    const struct mod_fmu_dev_config *cfg;
    int32_t (*peek_funct)(
        const struct mod_fmu_dev_config *,
        unsigned int *,
        bool *);
    bool fault_pending;
    int status;
    unsigned int device_idx = FMU_ROOT_IDX;
    unsigned int node_idx;

    fwk_assert(path != NULL);
    fwk_assert(fault_found != NULL);

    *fault_found = false;

    /* Traverse through the tree root-first and push fault (device + node) onto
     * the fault path. */
    while (device_idx != MOD_FMU_PARENT_NONE) {
        /* Check if maximum tree depth reached */
        if (path->length >= FMU_MAX_TREE_DEPTH) {
            FWK_LOG_ERR(MOD_NAME "Maximum tree depth reached");
            return FWK_E_SIZE;
        }

        /* Find fault entry in this device */
        cfg = ctx.device_config[device_idx];
        peek_funct = cfg->hardware->impl_api->fault_peek;
        fwk_assert(peek_funct != NULL);

        /* Check if errors in this FMU and stop if not */
        status = peek_funct(cfg, &node_idx, &fault_pending);
        if (status != FWK_SUCCESS) {
            return status;
        }
        if (!fault_pending) {
            break;
        }

        path->entries[path->length++] = (struct fmu_fault_path_entry){
            .device_idx = device_idx,
            .node_idx = node_idx,
        };

        /* Get next device */
        device_idx = find_next_fmu(device_idx, node_idx);
    }

    *fault_found = path->length != 0;

    return FWK_SUCCESS;
}

static int acknowledge_fault_path(
    const struct fmu_fault_path *path,
    struct mod_fmu_fault *fault)
{
    const struct mod_fmu_dev_config *cfg;
    struct mod_fmu_fault ignored_fault;
    size_t path_idx;
    int status;

    /* Set device of fault to last discovered fault */
    fault->device_idx = path->entries[path->length - 1].device_idx;

    /* Acknowledge the fault path from leaf to root. */
    for (path_idx = path->length; path_idx > 0; path_idx--) {
        cfg = ctx.device_config[path->entries[path_idx - 1].device_idx];

        status = cfg->hardware->impl_api->fault_ack(
            cfg,
            (path_idx == path->length) ? fault : &ignored_fault,
            path->entries[path_idx - 1].node_idx);
        if (status != FWK_SUCCESS) {
            return status;
        }
    }

    return FWK_SUCCESS;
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

static int process_next_fault(bool critical, bool *fault_processed)
{
    struct fmu_fault_path path = { 0 };
    struct fmu_fault_report report = {
        .critical = critical,
    };
    bool fault_found;
    int status;

    fwk_assert(fault_processed != NULL);
    *fault_processed = false;

    status = discover_fault_path(&path, &fault_found);
    if (status != FWK_SUCCESS) {
        return status;
    }
    if (!fault_found) {
        return FWK_SUCCESS;
    }

    status = acknowledge_fault_path(&path, &report.fault);
    if (status != FWK_SUCCESS) {
        return status;
    }
    report_fault(&report);
    *fault_processed = true;

    return FWK_SUCCESS;
}

/*
 * Common interrupt handler
 */
static void fmu_isr(bool critical)
{
    bool fault_processed;
    int status;
    unsigned int i;

    /* Discover all active fault records */
    for (i = 0;; i++) {
        status = process_next_fault(critical, &fault_processed);
        if (status != FWK_SUCCESS) {
            FWK_LOG_ERR(MOD_NAME "Fault processing failed: %d", status);
            return;
        }
        if (!fault_processed) {
            break;
        }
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
    const struct mod_fmu_config *config = data;

    fwk_assert(data != NULL);
    fwk_assert(element_count > 0);

    ctx.num_devices = element_count;
    ctx.timer_id = config->timer_id;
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

    ctx.device_config[element_idx] = device_config;

    return FWK_SUCCESS;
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
    int status;

    if ((round != 0) || !fwk_id_is_type(id, FWK_ID_TYPE_MODULE)) {
        return FWK_SUCCESS;
    }

    status = fwk_module_bind(
        ctx.timer_id,
        FWK_ID_API(FWK_MODULE_IDX_TIMER, MOD_TIMER_API_IDX_TIMER),
        &ctx.timer_api);
    if (status != FWK_SUCCESS) {
        return status;
    }

    return fwk_module_bind(
        FWK_ID_MODULE(FWK_MODULE_IDX_RAS_HANDLERS),
        FWK_ID_API(FWK_MODULE_IDX_RAS_HANDLERS, MOD_RAS_API_IDX_SNAPSHOT),
        &ctx.ras_api);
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
