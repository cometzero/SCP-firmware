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
static union {
    struct gicd_regs regs;
    uint8_t bytes[sizeof(struct gicd_regs)];
} gicd_frame;
static struct gic_context test_ctx;

void setUp(void)
{
    memset(&gict_frame, 0xA5, sizeof(gict_frame));
    memset(&gicd_frame, 0, sizeof(gicd_frame));
    memset(&test_ctx, 0, sizeof(test_ctx));
    test_ctx.gict_base = (uintptr_t)gict_frame.bytes;
    test_ctx.gict_regs = &gict_frame.regs;
    test_ctx.gicd_regs = &gicd_frame.regs;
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

#if (APOLLO_QVP_PLATFORM_VARIANT == APOLLO_QVP_VARIANT_FVP)
    expected_status = FWK_SUCCESS;
    expected_record_count = NUM_OF_ERROR_RECORDS_MAX;
#endif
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

void test_spi_clean_state_uses_variant_standard_register_bank(void)
{
    /* 31 interrupt banks: one SGI/PPI bank followed by 30 SPI banks. */
    const uint32_t typer = 30;

    memcpy(
        &gicd_frame.bytes[offsetof(struct gicd_regs, TYPER)],
        &typer,
        sizeof(typer));
    for (unsigned int bank = 0; bank < 32; bank++) {
        gicd_frame.regs.IGROUPR[bank] = UINT32_C(0x10000000) + bank;
        gicd_frame.regs.IGRPMODR[bank] = UINT32_C(0x20000000) + bank;
        gicd_frame.regs.ISENABLER[bank] = UINT32_C(0x30000000) + bank;
    }

    save_spi_interrupts_state(&test_ctx);

    for (unsigned int bank = 1; bank <= 30; bank++) {
        const struct gicd_interrupt_clean_state *saved =
            &test_ctx.clean_config.gicd.normal[bank - 1];

        unsigned int source_bank = bank;
#if (APOLLO_QVP_PLATFORM_VARIANT == APOLLO_QVP_VARIANT_FVP)
        source_bank--;
#endif
        TEST_ASSERT_TRUE(saved->valid);
        TEST_ASSERT_EQUAL_HEX32(
            UINT32_C(0x10000000) + source_bank, saved->group);
        TEST_ASSERT_EQUAL_HEX32(
            UINT32_C(0x20000000) + source_bank, saved->grpmod);
        TEST_ASSERT_EQUAL_HEX32(
            UINT32_C(0x30000000) + source_bank, saved->enable_bits);
        TEST_ASSERT_EQUAL_UINT32(bank * 2, saved->cfg_idx0);
        TEST_ASSERT_EQUAL_UINT32(bank * 2 + 1, saved->cfg_idx1);
    }
    TEST_ASSERT_FALSE(test_ctx.clean_config.gicd.normal[30].valid);
    TEST_ASSERT_FALSE(test_ctx.clean_config.gicd.extended[0].valid);
}

void test_spi_clean_state_keeps_extended_register_bank_zero(void)
{
    const uint32_t typer = GICD_TYPER_ESPI;

    memcpy(
        &gicd_frame.bytes[offsetof(struct gicd_regs, TYPER)],
        &typer,
        sizeof(typer));
    for (unsigned int bank = 0; bank < 32; bank++) {
        gicd_frame.regs.IGROUPR_E[bank] = UINT32_C(0x40000000) + bank;
        gicd_frame.regs.IGRPMODR_E[bank] = UINT32_C(0x50000000) + bank;
        gicd_frame.regs.ISENABLER_E[bank] = UINT32_C(0x60000000) + bank;
    }

    save_spi_interrupts_state(&test_ctx);

    for (unsigned int bank = 0; bank < 32; bank++) {
        const struct gicd_interrupt_clean_state *saved =
            &test_ctx.clean_config.gicd.extended[bank];

        TEST_ASSERT_TRUE(saved->valid);
        TEST_ASSERT_EQUAL_HEX32(UINT32_C(0x40000000) + bank, saved->group);
        TEST_ASSERT_EQUAL_HEX32(UINT32_C(0x50000000) + bank, saved->grpmod);
        TEST_ASSERT_EQUAL_HEX32(
            UINT32_C(0x60000000) + bank, saved->enable_bits);
        TEST_ASSERT_EQUAL_UINT32(bank * 2, saved->cfg_idx0);
        TEST_ASSERT_EQUAL_UINT32(bank * 2 + 1, saved->cfg_idx1);
    }
}

void test_spi_snapshot_boundary_preserves_error_bank_workaround(void)
{
    bool is_extended;
    uint32_t bank;

    get_gicd_spi_error_location(959, &is_extended, &bank);
    TEST_ASSERT_FALSE(is_extended);
    TEST_ASSERT_EQUAL_UINT32(31, bank);

    get_gicd_spi_error_location(960, &is_extended, &bank);
#if (APOLLO_QVP_PLATFORM_VARIANT == APOLLO_QVP_VARIANT_RTL)
    TEST_ASSERT_TRUE(is_extended);
    TEST_ASSERT_EQUAL_UINT32(1, bank);
#else
    TEST_ASSERT_FALSE(is_extended);
    TEST_ASSERT_EQUAL_UINT32(32, bank);
#endif
}

void test_fvp_gict_start_keeps_fixed_record_count(void)
{
    check_start(0, FWK_SUCCESS, NUM_OF_ERROR_RECORDS_MAX);
    check_start(9, FWK_SUCCESS, NUM_OF_ERROR_RECORDS_MAX);
    check_start(65, FWK_SUCCESS, NUM_OF_ERROR_RECORDS_MAX);
}

int main(void)
{
    UNITY_BEGIN();

#if (APOLLO_QVP_PLATFORM_VARIANT == APOLLO_QVP_VARIANT_RTL)
    RUN_TEST(test_gict_start_enables_only_nine_implemented_records);
    RUN_TEST(test_gict_start_accepts_sixty_four_records);
    RUN_TEST(test_gict_start_accepts_one_record);
    RUN_TEST(test_gict_start_rejects_zero_records_without_writes);
    RUN_TEST(test_gict_start_rejects_sixty_five_records_without_writes);
    RUN_TEST(test_gict_start_masks_unrelated_devid_bits);
#else
    RUN_TEST(test_fvp_gict_start_keeps_fixed_record_count);
#endif
    RUN_TEST(test_gict_start_rejects_null_context);
    RUN_TEST(test_spi_clean_state_uses_variant_standard_register_bank);
    RUN_TEST(test_spi_clean_state_keeps_extended_register_bank_zero);
    RUN_TEST(test_spi_snapshot_boundary_preserves_error_bank_workaround);

    return UNITY_END();
}
