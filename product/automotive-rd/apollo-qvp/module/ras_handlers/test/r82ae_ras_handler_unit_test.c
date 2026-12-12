/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "scp_unity.h"
#include "unity.h"

#include <fwk_log.h>

#include <arch_reg.h>

static void test_dsync_barrier(void);
static void capture_log(const char *level, const char *format, ...)
    FWK_PRINTF(2, 3);

/* Deliver a simulated interrupt while startup enables reporting. */
#undef BARRIER_DSYNC_FENCE_FULL
#define BARRIER_DSYNC_FENCE_FULL() test_dsync_barrier()
#ifndef BARRIER_ISYNC_FENCE_FULL
#    define BARRIER_ISYNC_FENCE_FULL() __atomic_thread_fence(__ATOMIC_SEQ_CST)
#endif

#define fwk_log_printf capture_log
#include UNIT_TEST_SRC
#undef fwk_log_printf

static struct r82ae_ras_record_regs test_regs[R82AE_RAS_MAX_CORE_COUNT]
                                             [R82AE_RAS_MAX_NODE_COUNT]
                                             [R82AE_RAS_RECORDS_PER_NODE];
static struct r82ae_ras_context *interrupt_ctx;
static unsigned int enable_barrier_count;
static unsigned int snapshot_call_count;
static bool snapshot_busy;
static int snapshot_status;
static unsigned int log_call_count;
static cper_record_t test_cper;

#define TEST_CLEAR_BASE SI0_CL0_CORE0_RAS_BASE

static struct r82ae_ras_record_regs *clearing_regs;

static void capture_log(const char *level, const char *format, ...)
{
    log_call_count++;
}

int32_t sram_handler_init(
    uint64_t base_address,
    size_t sram_size,
    size_t chunk_size)
{
    return FWK_SUCCESS;
}

uint8_t *sram_handler_get_buffer(void)
{
    return (uint8_t *)&test_cper;
}

size_t sram_handler_get_buffer_size(void)
{
    return sizeof(test_cper);
}

int cper_generate(cper_generate_params_t params)
{
    return CPER_SUCCESS;
}

static void test_dsync_barrier(void)
{
    struct r82ae_ras_context *ctx = interrupt_ctx;

    enable_barrier_count++;
    if (ctx == NULL) {
        return;
    }

    interrupt_ctx = NULL;
    snapshot_call_count++;
    snapshot_status = r82ae_take_snapshot_and_clear_status(ctx, &snapshot_busy);
}

static struct r82ae_ras_context *init_test_context(uintptr_t base)
{
    struct mod_ras_desc desc = {
        .type = MOD_RAS_DESC_TYPE_NOTIFICATION,
        .notify_desc = { .base = base },
    };
    struct r82ae_ras_context *ctx = r82ae_ras_init(&desc, NULL);

    TEST_ASSERT_NOT_NULL(ctx);
    for (uint32_t core = 0; core < ctx->core_count; core++) {
        for (uint32_t node = 0; node < R82AE_RAS_MAX_NODE_COUNT; node++) {
            for (uint32_t record = 0; record < R82AE_RAS_RECORDS_PER_NODE;
                 record++) {
                ctx->cores[core].nodes[node].records[record].regs =
                    &test_regs[core][node][record];
            }
        }
    }

    return ctx;
}

static struct r82ae_ras_context *init_fault_context(uint64_t status)
{
    struct r82ae_ras_context *ctx = init_test_context(TEST_CLEAR_BASE);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, r82ae_ras_start(ctx));
    clearing_regs = &test_regs[0][4][0];
    clearing_regs->ERRXSTATUS = status;
    clearing_regs->ERRXMISC0 = UINT64_C(0x050a);
    log_call_count = 0;

    return ctx;
}

void setUp(void)
{
    memset(r82ae_ras_contexts, 0, sizeof(r82ae_ras_contexts));
    memset(test_regs, 0, sizeof(test_regs));
    interrupt_ctx = NULL;
    enable_barrier_count = 0;
    snapshot_call_count = 0;
    snapshot_busy = true;
    snapshot_status = FWK_E_STATE;
    log_call_count = 0;
    clearing_regs = NULL;
}

void tearDown(void)
{
}

void test_r82ae_init_defers_reporting_until_start(void)
{
    struct r82ae_ras_context *ctx = init_test_context(SI0_CL1_CORE0_RAS_BASE);

    TEST_ASSERT_TRUE(ctx->initialized);
    TEST_ASSERT_FALSE(ctx->started);
    TEST_ASSERT_EQUAL(
        R82AE_RAS_STATE_UNINITIALIZED, r82ae_context_get_state(ctx));
    TEST_ASSERT_EQUAL(0, enable_barrier_count);
}

void test_r82ae_start_keeps_variant_interrupt_order(void)
{
    struct r82ae_ras_context *ctx = init_test_context(SI0_CL0_CORE0_RAS_BASE);

    interrupt_ctx = ctx;
    TEST_ASSERT_EQUAL(FWK_SUCCESS, r82ae_ras_start(ctx));

    TEST_ASSERT_EQUAL(1, snapshot_call_count);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, snapshot_status);
#if (APOLLO_QVP_PLATFORM_VARIANT == APOLLO_QVP_VARIANT_RTL)
    TEST_ASSERT_FALSE(snapshot_busy);
    TEST_ASSERT_EQUAL(
        R82AE_RAS_STATE_SNAPSHOT_READY, r82ae_context_get_state(ctx));
#else
    TEST_ASSERT_TRUE(snapshot_busy);
    TEST_ASSERT_EQUAL(R82AE_RAS_STATE_IDLE, r82ae_context_get_state(ctx));
#endif
    TEST_ASSERT_TRUE(ctx->started);
    TEST_ASSERT_BITS(
        R82AE_RAS_ERR_CTLR_FMU_NOTIFY_ENABLE,
        R82AE_RAS_ERR_CTLR_FMU_NOTIFY_ENABLE,
        test_regs[0][0][0].ERRXCTLR);
}

void test_r82ae_start_keeps_variant_snapshot_state(void)
{
    struct r82ae_ras_context *ctx = init_test_context(SI0_CL0_CORE0_RAS_BASE);

    ctx->snapshot_count = 1;
    ctx->snapshots[0].regs.ERRXADDR = 0x1234;
    r82ae_context_set_state(ctx, R82AE_RAS_STATE_SNAPSHOT_READY);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, r82ae_ras_start(ctx));

#if (APOLLO_QVP_PLATFORM_VARIANT == APOLLO_QVP_VARIANT_RTL)
    TEST_ASSERT_EQUAL(
        R82AE_RAS_STATE_SNAPSHOT_READY, r82ae_context_get_state(ctx));
#else
    TEST_ASSERT_EQUAL(R82AE_RAS_STATE_IDLE, r82ae_context_get_state(ctx));
#endif
    TEST_ASSERT_EQUAL(1, ctx->snapshot_count);
    TEST_ASSERT_EQUAL_HEX64(0x1234, ctx->snapshots[0].regs.ERRXADDR);
    TEST_ASSERT_TRUE(ctx->started);
}

void test_r82ae_shared_init_and_start_preserve_pending_snapshot(void)
{
    struct r82ae_ras_context *ctx = init_test_context(SI0_CL1_CORE0_RAS_BASE);
    struct mod_ras_desc desc = {
        .type = MOD_RAS_DESC_TYPE_NOTIFICATION,
        .notify_desc = { .base = SI0_CL1_CORE1_RAS_BASE },
    };
    unsigned int barrier_count;

    TEST_ASSERT_EQUAL(FWK_SUCCESS, r82ae_ras_start(ctx));
    ctx->snapshot_count = 1;
    ctx->snapshots[0].regs.ERRXADDR = 0x5678;
    r82ae_context_set_state(ctx, R82AE_RAS_STATE_SNAPSHOT_READY);
    barrier_count = enable_barrier_count;

    TEST_ASSERT_EQUAL_PTR(ctx, r82ae_ras_init(&desc, NULL));
    TEST_ASSERT_EQUAL(FWK_SUCCESS, r82ae_ras_start(ctx));

    TEST_ASSERT_EQUAL(barrier_count, enable_barrier_count);
    TEST_ASSERT_EQUAL(
        R82AE_RAS_STATE_SNAPSHOT_READY, r82ae_context_get_state(ctx));
    TEST_ASSERT_EQUAL(1, ctx->snapshot_count);
    TEST_ASSERT_EQUAL_HEX64(0x5678, ctx->snapshots[0].regs.ERRXADDR);
}

void test_r82ae_power_on_keeps_variant_startup_behavior(void)
{
    struct r82ae_ras_context *ctx = init_test_context(SI0_CL1_CORE0_RAS_BASE);
    struct mod_pfdi_monitor_power_on_notification_params params = {
        .pfdi_monitor_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_TEST_MODULE, 0),
    };

    interrupt_ctx = ctx;
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        r82ae_notify_handler(ctx, MOD_RAS_EVENT_POWER_ON, &params));

#if (APOLLO_QVP_PLATFORM_VARIANT == APOLLO_QVP_VARIANT_FVP)
    TEST_ASSERT_EQUAL(1, snapshot_call_count);
    TEST_ASSERT_TRUE(snapshot_busy);
    TEST_ASSERT_EQUAL(R82AE_RAS_STATE_IDLE, r82ae_context_get_state(ctx));
    TEST_ASSERT_TRUE(ctx->started);
#else
    TEST_ASSERT_EQUAL(0, snapshot_call_count);
    TEST_ASSERT_FALSE(ctx->started);
    TEST_ASSERT_EQUAL(
        R82AE_RAS_STATE_UNINITIALIZED, r82ae_context_get_state(ctx));
#endif
}

void test_r82ae_node8_reporting_without_irq_mask_is_unchanged(void)
{
    struct r82ae_ras_context *ctx = init_test_context(SI0_CL0_CORE0_RAS_BASE);

    test_regs[0][4][0].ERRXSTATUS = UINT64_C(0x6c08000b);
    test_regs[0][4][0].ERRXMISC0 = UINT64_C(0x050a);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, r82ae_ras_start(ctx));

    TEST_ASSERT_EQUAL_HEX64(0x10d, test_regs[0][4][0].ERRXCTLR);
    TEST_ASSERT_EQUAL_HEX64(0x10d, test_regs[0][4][1].ERRXCTLR);
    TEST_ASSERT_EQUAL_HEX64(0x6c08000b, test_regs[0][4][0].ERRXSTATUS);
    TEST_ASSERT_EQUAL_HEX64(0x050a, test_regs[0][4][0].ERRXMISC0);
}

void test_r82ae_unmasked_clear_failure_is_reported(void)
{
    const uint64_t original_status = UINT64_C(0x6c08000b);
    struct r82ae_ras_context *ctx = init_fault_context(original_status);
    bool busy = true;

    TEST_ASSERT_EQUAL(
        FWK_E_STATE, r82ae_take_snapshot_and_clear_status(ctx, &busy));

    TEST_ASSERT_FALSE(busy);
    TEST_ASSERT_EQUAL_HEX64(original_status, clearing_regs->ERRXSTATUS);
    TEST_ASSERT_EQUAL(R82AE_RAS_STATE_IDLE, r82ae_context_get_state(ctx));
    TEST_ASSERT_EQUAL(0, ctx->snapshot_count);
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_r82ae_init_defers_reporting_until_start);
    RUN_TEST(test_r82ae_start_keeps_variant_interrupt_order);
    RUN_TEST(test_r82ae_start_keeps_variant_snapshot_state);
    RUN_TEST(test_r82ae_shared_init_and_start_preserve_pending_snapshot);
    RUN_TEST(test_r82ae_power_on_keeps_variant_startup_behavior);
    RUN_TEST(test_r82ae_node8_reporting_without_irq_mask_is_unchanged);
    RUN_TEST(test_r82ae_unmasked_clear_failure_is_reported);

    return UNITY_END();
}
