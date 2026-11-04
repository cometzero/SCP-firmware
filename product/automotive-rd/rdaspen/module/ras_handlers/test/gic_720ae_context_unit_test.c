/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "scp_unity.h"
#include "unity.h"

#include UNIT_TEST_SRC

#define TEST_GICT_FRAME_SIZE    0x10000U
#define TEST_GICT_DEVID_OFFSET  0xFFC8U
#define TEST_GICT_RECORD_STRIDE 0x40U
#define TEST_GICT_CTLR_OFFSET   0x08U

static union {
    struct gict_regs regs;
    uint8_t bytes[TEST_GICT_FRAME_SIZE];
} gict_frame;
static uint8_t expected_frame[TEST_GICT_FRAME_SIZE];
static struct gic_context test_ctx;

void setUp(void)
{
    memset(&gict_frame, 0xA5, sizeof(gict_frame));
    memset(&test_ctx, 0, sizeof(test_ctx));
    test_ctx.gict_base = (uintptr_t)gict_frame.bytes;
    test_ctx.gict_regs = &gict_frame.regs;
}

void tearDown(void)
{
}

static void check_start(
    uint32_t devid,
    int expected_status,
    unsigned int expected_record_count)
{
    /* ED, UI, FI and CFI are the existing startup control value. */
    const uint64_t enabled_control = UINT64_C(0x10D);

    memcpy(&gict_frame.bytes[TEST_GICT_DEVID_OFFSET], &devid, sizeof(devid));
    memcpy(expected_frame, gict_frame.bytes, sizeof(expected_frame));
    for (unsigned int idx = 0; idx < expected_record_count; idx++) {
        memcpy(
            &expected_frame
                [idx * TEST_GICT_RECORD_STRIDE + TEST_GICT_CTLR_OFFSET],
            &enabled_control,
            sizeof(enabled_control));
    }

    TEST_ASSERT_EQUAL(expected_status, gic_720ae_context_start(&test_ctx));
    /* Every byte outside the implemented CTLR slots must stay untouched. */
    TEST_ASSERT_EQUAL_MEMORY(
        expected_frame, gict_frame.bytes, sizeof(expected_frame));
}

void test_gict_start_enables_only_nine_implemented_records(void)
{
    check_start(9, FWK_SUCCESS, 9);
}

void test_gict_start_accepts_sixty_four_records(void)
{
    check_start(64, FWK_SUCCESS, 64);
}

void test_gict_start_accepts_one_record(void)
{
    check_start(1, FWK_SUCCESS, 1);
}

void test_gict_start_rejects_zero_records_without_writes(void)
{
    check_start(0, FWK_E_DEVICE, 0);
}

void test_gict_start_rejects_sixty_five_records_without_writes(void)
{
    check_start(65, FWK_E_DEVICE, 0);
}

void test_gict_start_masks_unrelated_devid_bits(void)
{
    check_start(UINT32_C(0xA5A50009), FWK_SUCCESS, 9);
}

void test_gict_start_rejects_null_context(void)
{
    TEST_ASSERT_EQUAL(FWK_E_PARAM, gic_720ae_context_start(NULL));
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_gict_start_enables_only_nine_implemented_records);
    RUN_TEST(test_gict_start_accepts_sixty_four_records);
    RUN_TEST(test_gict_start_accepts_one_record);
    RUN_TEST(test_gict_start_rejects_zero_records_without_writes);
    RUN_TEST(test_gict_start_rejects_sixty_five_records_without_writes);
    RUN_TEST(test_gict_start_masks_unrelated_devid_bits);
    RUN_TEST(test_gict_start_rejects_null_context);

    return UNITY_END();
}
