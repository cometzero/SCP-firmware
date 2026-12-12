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
#include "si0_cfgd_pfdi_monitor.h"
#include "si0_mmap.h"

#include <mod_pfdi_monitor.h>

#include <fwk_log.h>
#include <fwk_macros.h>
#include <fwk_module.h>
#include <fwk_status.h>

#include <arch_reg.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define R82AE_RAS_CONTEXT_COUNT  0x02 /* CL0 and CL1 */
#define R82AE_RAS_MAX_CORE_COUNT 0x04 /* CL1 has 4 cores */
#define R82AE_RAS_MAX_NODE_COUNT 0x05 /* CL0 has 5 nodes */

#define R82AE_RAS_RECORDS_PER_NODE 0x03 /* Currently MAX 3 records per node */
#define R82AE_RAS_SNAPSHOT_RECORD_COUNT \
    (R82AE_RAS_MAX_CORE_COUNT * R82AE_RAS_MAX_NODE_COUNT * \
     R82AE_RAS_RECORDS_PER_NODE)

#define R82AE_RAS_ERR_CTLR_FMU_NOTIFY_ENABLE \
    (R82AE_RAS_ERR_CTLR_ED | R82AE_RAS_ERR_CTLR_CFI | R82AE_RAS_ERR_CTLR_FI | \
     R82AE_RAS_ERR_CTLR_UI)

enum r82ae_ras_state {
    R82AE_RAS_STATE_UNINITIALIZED = 0,
    R82AE_RAS_STATE_IDLE,
    R82AE_RAS_STATE_SNAPSHOT_READY,
    R82AE_RAS_STATE_PROCESSING,
};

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

struct r82ae_ras_record_snapshot_regs {
    uint64_t ERRXFR;
    uint64_t ERRXCTLR;
    uint64_t ERRXSTATUS;
    uint64_t ERRXADDR;
    uint64_t ERRXMISC0;
    uint64_t ERRXMISC1;
    uint64_t ERRXMISC2;
    uint64_t ERRXMISC3;
};

struct r82ae_ras_record_snapshot {
    bool valid;
    uintptr_t base;
    uint8_t cluster_id;
    uint8_t core_id;
    uint8_t node_id;
    uint8_t record_id;
    struct r82ae_ras_record_snapshot_regs regs;
};

struct r82ae_ras_core {
    uint8_t id;
    uintptr_t base;
    struct r82ae_ras_node nodes[R82AE_RAS_MAX_NODE_COUNT];
};
struct r82ae_ras_context {
    bool initialized;
    bool started;
    enum r82ae_ras_state ras_state;
    uintptr_t base;
    uint8_t cluster_id;
    uint8_t core_count;
    uint32_t snapshot_count;
    struct r82ae_ras_core cores[R82AE_RAS_MAX_CORE_COUNT];
    struct r82ae_ras_record_snapshot snapshots[R82AE_RAS_SNAPSHOT_RECORD_COUNT];
};

static struct r82ae_ras_context r82ae_ras_contexts[R82AE_RAS_CONTEXT_COUNT];

static struct r82ae_ras_context *r82ae_context_get(uintptr_t base);

static uintptr_t r82ae_context_base_from_desc(uintptr_t base);

static void r82ae_context_init_cl0(struct r82ae_ras_context *ctx);

static void r82ae_context_init_cl1(struct r82ae_ras_context *ctx);

static int32_t enable_record_reporting(struct r82ae_ras_context *ctx);

static int32_t enable_core_record_reporting(
    struct r82ae_ras_context *ctx,
    uint32_t core_idx);

static int32_t clear_record_status(
    const struct r82ae_ras_node *node,
    const struct r82ae_ras_record *record,
    uint64_t status);

static int32_t handle_record(const struct r82ae_ras_record_snapshot *snapshot);

enum r82ae_ras_state r82ae_context_get_state(
    const struct r82ae_ras_context *ctx);

void r82ae_context_set_state(
    struct r82ae_ras_context *ctx,
    enum r82ae_ras_state state);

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

    ctx = r82ae_context_get(r82ae_context_base_from_desc(notify_desc->base));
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

        ctx->base = r82ae_context_base_from_desc(notify_desc->base);
        if (ctx->base == SI0_CL0_CORE0_RAS_BASE) {
            r82ae_context_init_cl0(ctx);
        } else if (ctx->base == SI0_CL1_CORE0_RAS_BASE) {
            r82ae_context_init_cl1(ctx);
        } else {
            FWK_LOG_WARN(
                MOD_NAME " unsupported R82AE base=0x%lx",
                (unsigned long)notify_desc->base);
            return NULL;
        }
        ctx->initialized = true;
        ctx->started = false;
    }

    return ctx;
}

static uintptr_t r82ae_context_base_from_desc(uintptr_t base)
{
    if (base == SI0_CL0_CORE0_RAS_BASE) {
        return SI0_CL0_CORE0_RAS_BASE;
    }

    if ((base == SI0_CL1_CORE0_RAS_BASE) || (base == SI0_CL1_CORE1_RAS_BASE) ||
        (base == SI0_CL1_CORE2_RAS_BASE) || (base == SI0_CL1_CORE3_RAS_BASE)) {
        return SI0_CL1_CORE0_RAS_BASE;
    }

    return 0U;
}

int32_t r82ae_ras_start(const mod_ras_handle handle)
{
    struct r82ae_ras_context *ctx = (struct r82ae_ras_context *)handle;
    int32_t status;

    if (ctx == NULL) {
        FWK_LOG_WARN(MOD_NAME " R82AE context is invalid");
        return FWK_E_PARAM;
    }

    if (ctx->started == true) {
        return FWK_SUCCESS;
    }

#if (APOLLO_FVP_PLATFORM_VARIANT == APOLLO_FVP_VARIANT_RTL)
    /*
     * Enabling reporting can immediately interrupt us with an existing fault.
     * Make the context ready first, and preserve any snapshot captured before
     * enable_record_reporting() returns.
     */
    if (r82ae_context_get_state(ctx) == R82AE_RAS_STATE_UNINITIALIZED) {
        r82ae_context_set_state(ctx, R82AE_RAS_STATE_IDLE);
    }
#endif

    status = enable_record_reporting(ctx);
    if (status != FWK_SUCCESS) {
        return status;
    }

#if (APOLLO_FVP_PLATFORM_VARIANT == APOLLO_FVP_VARIANT_FVP)
    r82ae_context_set_state(ctx, R82AE_RAS_STATE_IDLE);
#endif
    ctx->started = true;

    return FWK_SUCCESS;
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

    *proc_in_progress = (r82ae_context_get_state(ctx) != R82AE_RAS_STATE_IDLE);
    if (*proc_in_progress == true) {
        FWK_LOG_WARN(MOD_NAME "RAS state is not idle");
        return FWK_SUCCESS;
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
                ctx->snapshots[snapshot_count].base = core->base;
                ctx->snapshots[snapshot_count].cluster_id = ctx->cluster_id;
                ctx->snapshots[snapshot_count].core_id = record->core_id;
                ctx->snapshots[snapshot_count].node_id = node->id;
                ctx->snapshots[snapshot_count].record_id = record->id;
                ctx->snapshots[snapshot_count].regs.ERRXFR =
                    record->regs->ERRXFR;
                ctx->snapshots[snapshot_count].regs.ERRXCTLR =
                    record->regs->ERRXCTLR;
                ctx->snapshots[snapshot_count].regs.ERRXSTATUS = status;
                ctx->snapshots[snapshot_count].regs.ERRXADDR =
                    record->regs->ERRXADDR;
                ctx->snapshots[snapshot_count].regs.ERRXMISC0 =
                    record->regs->ERRXMISC0;
                ctx->snapshots[snapshot_count].regs.ERRXMISC1 =
                    record->regs->ERRXMISC1;
                ctx->snapshots[snapshot_count].regs.ERRXMISC2 =
                    record->regs->ERRXMISC2;
                ctx->snapshots[snapshot_count].regs.ERRXMISC3 =
                    record->regs->ERRXMISC3;
                snapshot_count++;

                if (clear_record_status(node, record, status) != FWK_SUCCESS) {
                    return FWK_E_STATE;
                }
            }
        }
    }

    ctx->snapshot_count = snapshot_count;
    r82ae_context_set_state(ctx, R82AE_RAS_STATE_SNAPSHOT_READY);

    return FWK_SUCCESS;
}

int32_t r82ae_notify_handler(
    mod_ras_handle handle,
    enum mod_ras_event_type event,
    event_params params)
{
    struct r82ae_ras_context *ctx = (struct r82ae_ras_context *)handle;
    int32_t status = FWK_SUCCESS;
    cper_generate_params_t cper_input = { 0 };

    if ((ctx == NULL) || (ctx->initialized == false)) {
        FWK_LOG_WARN(MOD_NAME " R82AE context is invalid");
        return FWK_E_PARAM;
    }

    switch (event) {
    case MOD_RAS_EVENT_POWER_ON:
        if (params == NULL) {
            return FWK_E_PARAM;
        }
#if (APOLLO_FVP_PLATFORM_VARIANT == APOLLO_FVP_VARIANT_FVP) && (!APOLLO_FVP_VARIANT_CFG1)
        const struct mod_pfdi_monitor_power_on_notification_params
            *power_notification_params =
                (const struct mod_pfdi_monitor_power_on_notification_params *)
                    params;
        uint32_t pfdi_idx =
            fwk_id_get_element_idx(power_notification_params->pfdi_monitor_id);

        if (pfdi_idx <= SI0_CFGD_MOD_PFDI_MONITOR_EIDX_SI_CLUSTER1_CORE_3) {
            if (ctx->started == false) {
                status = enable_record_reporting(ctx);
                if (status == FWK_SUCCESS) {
                    r82ae_context_set_state(ctx, R82AE_RAS_STATE_IDLE);
                    ctx->started = true;
                }
                return status;
            }
        }
#endif
        break;
    case MOD_RAS_EVENT_FAULT:
        if (r82ae_context_get_state(ctx) != R82AE_RAS_STATE_SNAPSHOT_READY) {
            FWK_LOG_WARN(
                MOD_NAME
                "r8ae event processing called with no pending snapshot");
            return FWK_E_PARAM;
        }
        r82ae_context_set_state(ctx, R82AE_RAS_STATE_PROCESSING);

        /* the snapshot contains only records with active faults */
        for (uint32_t idx = 0x00; idx < ctx->snapshot_count; idx++) {
            cper_input.buffer = sram_handler_get_buffer();
            cper_input.buffer_size = sram_handler_get_buffer_size();
            cper_input.error_records = (uint64_t *)&ctx->snapshots[idx].regs;
            cper_input.num_error_records =
                (sizeof(struct r82ae_ras_record_snapshot_regs) /
                 sizeof(uint64_t));
            cper_input.type = CPER_TYPE_ARM_PROCESSOR;
            cper_input.power_status = PROC_PPU_POWER_STATUS_ON;

            if ((cper_input.buffer == NULL) ||
                (cper_input.buffer_size != sizeof(cper_record_t))) {
                FWK_LOG_WARN(MOD_NAME " invalid R82AE CPER SRAM buffer");
                status = FWK_E_PARAM;
                break;
            }

            if (cper_generate(cper_input) != CPER_SUCCESS) {
                FWK_LOG_WARN(
                    MOD_NAME " R82AE node %u record %u CPER generation failed",
                    ctx->snapshots[idx].node_id,
                    ctx->snapshots[idx].record_id);
                status = FWK_E_DATA;
                break;
            }

            handle_record(&ctx->snapshots[idx]);
        }

        ctx->snapshot_count = 0x00;
        r82ae_context_set_state(ctx, R82AE_RAS_STATE_IDLE);
        break;

    default:
        FWK_LOG_WARN(MOD_NAME " unsupported event received");
        return FWK_E_PARAM;
    }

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
    ctx->cluster_id = 0x00;
    ctx->core_count = 0x01;

    r82ae_core_init(ctx, 0x00, ctx->base);
    r82ae_core_init_nodes(&ctx->cores[0x00]);
}

static void r82ae_context_init_cl1(struct r82ae_ras_context *ctx)
{
    static const uintptr_t cl1_core_bases[] = {
        SI0_CL1_CORE0_RAS_BASE,
        SI0_CL1_CORE1_RAS_BASE,
        SI0_CL1_CORE2_RAS_BASE,
        SI0_CL1_CORE3_RAS_BASE,
    };

    if (ctx == NULL) {
        return;
    }

    memset(ctx->cores, 0, sizeof(ctx->cores));
    ctx->cluster_id = 0x01;
    ctx->core_count = FWK_ARRAY_SIZE(cl1_core_bases);

    for (uint32_t core_idx = 0x00; core_idx < FWK_ARRAY_SIZE(cl1_core_bases);
         core_idx++) {
        r82ae_core_init(ctx, core_idx, cl1_core_bases[core_idx]);
        r82ae_core_init_nodes(&ctx->cores[core_idx]);
    }
}

static int32_t enable_record_reporting(struct r82ae_ras_context *ctx)
{
    int32_t status;

    if (ctx == NULL) {
        return FWK_E_PARAM;
    }

    for (uint32_t core_idx = 0x00; core_idx < ctx->core_count; core_idx++) {
        status = enable_core_record_reporting(ctx, core_idx);
        if (status != FWK_SUCCESS) {
            return status;
        }
    }

    return FWK_SUCCESS;
}

static int32_t enable_core_record_reporting(
    struct r82ae_ras_context *ctx,
    uint32_t core_idx)
{
    const struct r82ae_ras_core *core;
    const struct r82ae_ras_node *node;
    const struct r82ae_ras_record *record;

    if ((ctx == NULL) || (core_idx >= ctx->core_count)) {
        return FWK_E_PARAM;
    }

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

            record->regs->ERRXCTLR =
                record->regs->ERRXCTLR | R82AE_RAS_ERR_CTLR_FMU_NOTIFY_ENABLE;
        }
    }

    BARRIER_DSYNC_FENCE_FULL();
    BARRIER_ISYNC_FENCE_FULL();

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
        MOD_NAME " R82AE fault: cluster_id=%u core_id=%u base=0x%lx complex=%d",
        snapshot->cluster_id,
        snapshot->core_id,
        (unsigned long)snapshot->base,
        is_complex);

    FWK_LOG_WARN(
        MOD_NAME " R82AE fault: node_id=%u record_id=%u status=0x%llx",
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

enum r82ae_ras_state r82ae_context_get_state(
    const struct r82ae_ras_context *ctx)
{
    if (ctx == NULL) {
        return R82AE_RAS_STATE_UNINITIALIZED;
    }

    return __atomic_load_n(&ctx->ras_state, __ATOMIC_SEQ_CST);
}

void r82ae_context_set_state(
    struct r82ae_ras_context *ctx,
    enum r82ae_ras_state state)
{
    if (ctx != NULL) {
        __atomic_store_n(&ctx->ras_state, state, __ATOMIC_SEQ_CST);
    }
}
