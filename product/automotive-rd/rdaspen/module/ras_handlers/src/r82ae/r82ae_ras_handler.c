/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "cper/cper.h"
#include "cper/cper_arm_processor_types.h"
#include "internal/r82ae/r82ae_ras_handler.h"
#include "internal/r82ae/r82ae_ras_regs.h"
#include "internal/ras_defines.h"
#include "internal/sram_handler.h"
#include "si0_mmap.h"

#include <fwk_log.h>
#include <fwk_macros.h>
#include <fwk_status.h>

#include <arch_reg.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define R82AE_RAS_CONTEXT_COUNT    0x02 /* CL0 and CL1 */
#define R82AE_RAS_MAX_CORE_COUNT   0x04 /* CL1 has 4 cores */
#define R82AE_MAX_RAS_NODE_COUNT   0x05 /* CL0 has 5 nodes */
#define R82AE_RAS_RECORDS_PER_NODE 0x03 /* Currently MAX 3 records per node */
#define R82AE_RAS_SNAPSHOT_RECORD_COUNT \
    (R82AE_RAS_MAX_CORE_COUNT * R82AE_MAX_RAS_NODE_COUNT * \
     R82AE_RAS_RECORDS_PER_NODE)

#define R82AE_RAS_ERR_CTLR_FMU_NOTIFY_ENABLE \
    (R82AE_RAS_ERR_CTLR_ED | R82AE_RAS_ERR_CTLR_CFI | R82AE_RAS_ERR_CTLR_FI | \
     R82AE_RAS_ERR_CTLR_UI | R82AE_RAS_ERR_CTLR_WCFI)

/* record description */
struct r82ae_ras_record {
    bool valid;
    uint8_t core_id;
    uint32_t id;
    struct r82ae_ras_record_regs *regs;
};

/* node description */
struct r82ae_ras_node {
    uint32_t id;
    struct r82ae_ras_record records[R82AE_RAS_RECORDS_PER_NODE];
};
struct r82ae_ras_record_snapshot {
    bool valid;
    uint8_t core_id;
    uint8_t node_id;
    uint8_t record_id;
    struct r82ae_ras_record_regs regs;
};
struct r82ae_ras_core {
    uint8_t id;
    uintptr_t base;
    struct r82ae_ras_node nodes[R82AE_MAX_RAS_NODE_COUNT];
};
struct r82ae_ras_context {
    bool initialized;
    bool snapshot_ready;
    uintptr_t base;
    uint8_t core_count;
    uint32_t snapshot_count;
    struct r82ae_ras_core cores[R82AE_RAS_MAX_CORE_COUNT];
    struct r82ae_ras_record_snapshot snapshots[R82AE_RAS_SNAPSHOT_RECORD_COUNT];
};

static struct r82ae_ras_context r82ae_ras_contexts[R82AE_RAS_CONTEXT_COUNT];

static struct r82ae_ras_context *r82ae_context_get(uintptr_t base);

static void r82ae_context_init_cl0(struct r82ae_ras_context *ctx);

static int32_t enable_record_reporting(struct r82ae_ras_context *ctx);

static int32_t clear_record_status(
    const struct r82ae_ras_node *node,
    const struct r82ae_ras_record *record,
    uint64_t status);

static int32_t handle_record(const struct r82ae_ras_record_snapshot *snapshot);

mod_ras_handle r82ae_ras_init(
    const struct mod_ras_desc *desc,
    const struct ras_context *ras_ctx)
{
    struct r82ae_ras_context *ctx = NULL;
    const struct mod_fmu_ras_notification_desc *notify_desc;

    (void)ras_ctx;

    if ((desc == NULL) || (desc->type != MOD_RAS_DESC_TYPE_NOTIFICATION)) {
        FWK_LOG_WARN(MOD_NAME " invalid R82AE RAS descriptor");
        return NULL;
    }

    notify_desc = &desc->notify_desc;

    if (sram_handler_init(
            SRAM_RAS_CPER_BASE, SRAM_RAS_CPER_SIZE, sizeof(cper_record_t)) !=
        FWK_SUCCESS) {
        FWK_LOG_WARN(MOD_NAME " R82AE CPER SRAM initialization failed");
        return NULL;
    }

    ctx = r82ae_context_get(notify_desc->base);
    if (ctx == NULL) {
        for (uint32_t idx = 0; idx < FWK_ARRAY_SIZE(r82ae_ras_contexts);
             idx++) {
            if (r82ae_ras_contexts[idx].initialized == false) {
                ctx = &r82ae_ras_contexts[idx];
                break;
            }
        }

        if (ctx == NULL) {
            FWK_LOG_WARN(MOD_NAME " no free R82AE RAS context");
            return NULL;
        }

        memset(ctx, 0, sizeof(*ctx));

        ctx->base = notify_desc->base;
        if (notify_desc->base == SI0_CL0_CORE0_RAS_BASE) {
            r82ae_context_init_cl0(ctx);
        } else {
            FWK_LOG_WARN(
                MOD_NAME " unsupported R82AE base=0x%lx",
                (unsigned long)notify_desc->base);
            return NULL;
        }
        ctx->initialized = true;
    }

    return ctx;
}

int32_t r82ae_ras_start(const mod_ras_handle handle)
{
    struct r82ae_ras_context *ctx = (struct r82ae_ras_context *)handle;

    if (ctx == NULL) {
        FWK_LOG_WARN(MOD_NAME " R82AE context is invalid");
        return FWK_E_PARAM;
    }

    return enable_record_reporting(ctx);
}

int32_t r82ae_take_snapshot_and_clear_status(
    mod_ras_handle handle,
    bool *proc_in_progress)
{
    struct r82ae_ras_context *ctx = (struct r82ae_ras_context *)handle;
    const struct r82ae_ras_core *core;
    const struct r82ae_ras_node *node;
    const struct r82ae_ras_record *record;
    uint64_t status;
    uint32_t snapshot_count = 0x00;

    if (proc_in_progress == NULL) {
        return FWK_E_PARAM;
    }

    *proc_in_progress = false;

    if ((ctx == NULL) || !ctx->initialized) {
        FWK_LOG_WARN(MOD_NAME " R82AE context is invalid");
        return FWK_E_PARAM;
    }

    memset(ctx->snapshots, 0, sizeof(ctx->snapshots));
    ctx->snapshot_count = 0x00;

    for (uint32_t core_idx = 0x00; core_idx < ctx->core_count; core_idx++) {
        core = &ctx->cores[core_idx];

        for (uint32_t node_idx = 0x00; node_idx < FWK_ARRAY_SIZE(core->nodes);
             node_idx++) {
            node = &core->nodes[node_idx];

            for (uint32_t record_idx = 0x00;
                 record_idx < FWK_ARRAY_SIZE(node->records);
                 record_idx++) {
                record = &node->records[record_idx];
                if (!record->valid || (record->regs == NULL)) {
                    continue;
                }

                status = record->regs->ERRXSTATUS;
                if ((status & R82AE_RAS_ERR_STATUS_V) == 0x00) {
                    continue;
                }

                ctx->snapshots[snapshot_count].valid = true;
                ctx->snapshots[snapshot_count].core_id = record->core_id;
                ctx->snapshots[snapshot_count].node_id = node->id;
                ctx->snapshots[snapshot_count].record_id = record->id;

                memcpy(
                    &ctx->snapshots[snapshot_count].regs,
                    record->regs,
                    (sizeof(struct r82ae_ras_record_regs)));

                snapshot_count++;

                if (clear_record_status(node, record, status) != FWK_SUCCESS) {
                    return FWK_E_STATE;
                }
            }
        }
    }

    ctx->snapshot_count = snapshot_count;
    ctx->snapshot_ready = true;

    return FWK_SUCCESS;
}

int32_t r82ae_notify_handler(mod_ras_handle handle)
{
    struct r82ae_ras_context *ctx = (struct r82ae_ras_context *)handle;
    int32_t status = FWK_SUCCESS;
    cper_generate_params_t cper_input = { 0 };

    if ((ctx == NULL) || (ctx->initialized == false)) {
        FWK_LOG_WARN(MOD_NAME " R82AE context is invalid");
        return FWK_E_PARAM;
    }

    if (ctx->snapshot_ready == false) {
        FWK_LOG_WARN(MOD_NAME " R82AE notification without snapshot");
        return FWK_E_STATE;
    }

    /* the snapshot contains only records with active faults */
    for (uint32_t idx = 0x00; idx < ctx->snapshot_count; idx++) {
        cper_input.buffer = sram_handler_get_buffer();
        cper_input.buffer_size = sram_handler_get_buffer_size();
        cper_input.error_records = (uint64_t *)&ctx->snapshots[idx].regs;
        cper_input.num_error_records =
            (sizeof(struct r82ae_ras_record_regs) / sizeof(uint64_t));
        cper_input.type = CPER_TYPE_ARM_PROCESSOR;
        cper_input.power_status = PROC_PPU_POWER_STATUS_ON;

        if ((cper_input.buffer == NULL) ||
            (cper_input.buffer_size != sizeof(cper_record_t))) {
            FWK_LOG_WARN(MOD_NAME " invalid R82AE CPER SRAM buffer");
            return FWK_E_NOMEM;
        }

        if (cper_generate(cper_input) != CPER_SUCCESS) {
            FWK_LOG_WARN(
                MOD_NAME " R82AE node %u record %u CPER generation failed",
                ctx->snapshots[idx].node_id,
                ctx->snapshots[idx].record_id);
            return FWK_E_DATA;
        }

        handle_record(&ctx->snapshots[idx]);
    }

    ctx->snapshot_count = 0x00;
    ctx->snapshot_ready = false;

    return status;
}

static void r82ae_record_init(
    const struct r82ae_ras_core *core,
    struct r82ae_ras_node *node,
    uint32_t slot,
    uint32_t record_id)
{
    struct r82ae_ras_record *record;

    if ((core == NULL) || (node == NULL) ||
        (slot >= FWK_ARRAY_SIZE(node->records))) {
        return;
    }

    record = &node->records[slot];
    record->valid = true;
    record->core_id = core->id;
    record->id = record_id;
    record->regs = R82AE_RAS_RECORD_REGS(core->base, record_id);
}

static struct r82ae_ras_node *r82ae_node_init(
    struct r82ae_ras_core *core,
    uint32_t slot,
    uint32_t node_id)
{
    struct r82ae_ras_node *node;

    if ((core == NULL) || (slot >= FWK_ARRAY_SIZE(core->nodes))) {
        return NULL;
    }

    node = &core->nodes[slot];
    memset(node, 0, sizeof(*node));
    node->id = node_id;

    return node;
}

static void r82ae_core_init(
    struct r82ae_ras_context *ctx,
    uint32_t core_idx,
    uintptr_t core_base)
{
    struct r82ae_ras_core *core;

    if ((ctx == NULL) || (core_idx >= FWK_ARRAY_SIZE(ctx->cores))) {
        return;
    }

    core = &ctx->cores[core_idx];
    memset(core, 0, sizeof(*core));
    core->id = core_idx;
    core->base = core_base;
}

static void r82ae_core_init_nodes(struct r82ae_ras_core *core)
{
    struct r82ae_ras_node *node;

    if (core == NULL) {
        return;
    }

    node = r82ae_node_init(core, 0x00, 0x00);
    r82ae_record_init(core, node, 0x00, 0x00);

    node = r82ae_node_init(core, 0x01, 0x01);
    r82ae_record_init(core, node, 0x00, 0x01);
    r82ae_record_init(core, node, 0x01, 0x02);
    r82ae_record_init(core, node, 0x02, 0x03);

    node = r82ae_node_init(core, 0x02, 0x04);
    r82ae_record_init(core, node, 0x00, 0x04);
    r82ae_record_init(core, node, 0x01, 0x05);
    r82ae_record_init(core, node, 0x02, 0x06);

    node = r82ae_node_init(core, 0x03, 0x07);
    r82ae_record_init(core, node, 0x00, 0x07);

    node = r82ae_node_init(core, 0x04, 0x08);
    r82ae_record_init(core, node, 0x00, 0x08);
    r82ae_record_init(core, node, 0x01, 0x09);
}

static void r82ae_context_init_cl0(struct r82ae_ras_context *ctx)
{
    if (ctx == NULL) {
        return;
    }

    memset(ctx->cores, 0, sizeof(ctx->cores));
    ctx->core_count = 0x01;

    r82ae_core_init(ctx, 0x00, ctx->base);
    r82ae_core_init_nodes(&ctx->cores[0x00]);
}

static int32_t enable_record_reporting(struct r82ae_ras_context *ctx)
{
    const struct r82ae_ras_core *core;
    const struct r82ae_ras_node *node;
    const struct r82ae_ras_record *record;

    if (ctx == NULL) {
        return FWK_E_PARAM;
    }

    for (uint32_t core_idx = 0x00; core_idx < ctx->core_count; core_idx++) {
        core = &ctx->cores[core_idx];

        for (uint32_t node_idx = 0x00; node_idx < FWK_ARRAY_SIZE(core->nodes);
             node_idx++) {
            node = &core->nodes[node_idx];

            for (uint32_t record_idx = 0x00;
                 record_idx < FWK_ARRAY_SIZE(node->records);
                 record_idx++) {
                record = &node->records[record_idx];
                if (!record->valid || (record->regs == NULL)) {
                    continue;
                }

                record->regs->ERRXCTLR = record->regs->ERRXCTLR |
                    R82AE_RAS_ERR_CTLR_FMU_NOTIFY_ENABLE;
            }
        }
    }

    return FWK_SUCCESS;
}

static int32_t clear_record_status(
    const struct r82ae_ras_node *node,
    const struct r82ae_ras_record *record,
    uint64_t status)
{
    uint64_t status_after;

    if ((node == NULL) || (record == NULL) || (record->regs == NULL)) {
        return FWK_E_PARAM;
    }

    record->regs->ERRXSTATUS = status;

    status_after = record->regs->ERRXSTATUS;
    if ((status_after & R82AE_RAS_ERR_STATUS_V) != 0x00) {
        FWK_LOG_WARN(
            MOD_NAME " R82AE core %u node %u record %u did not clear: 0x%llx",
            record->core_id,
            node->id,
            record->id,
            (unsigned long long)status_after);
        return FWK_E_STATE;
    }

    return FWK_SUCCESS;
}

static int32_t handle_record(const struct r82ae_ras_record_snapshot *snapshot)
{
    bool is_complex = (snapshot->node_id == 0x00) ||
        (snapshot->node_id == 0x04) || (snapshot->node_id == 0x08);

    FWK_LOG_WARN(
        MOD_NAME
        " R82AE fault: core_id=%u complex=%d node_id=%u record_id=%u "
        "status=0x%llx",
        snapshot->core_id,
        is_complex,
        snapshot->node_id,
        snapshot->record_id,
        (unsigned long long)snapshot->regs.ERRXSTATUS);

    return FWK_SUCCESS;
}

static struct r82ae_ras_context *r82ae_context_get(uintptr_t base)
{
    for (uint32_t idx = 0; idx < FWK_ARRAY_SIZE(r82ae_ras_contexts); idx++) {
        if (r82ae_ras_contexts[idx].initialized &&
            (r82ae_ras_contexts[idx].base == base)) {
            return &r82ae_ras_contexts[idx];
        }
    }

    return NULL;
}
