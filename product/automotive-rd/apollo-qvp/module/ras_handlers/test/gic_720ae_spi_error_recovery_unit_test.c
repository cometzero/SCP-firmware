/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "scp_unity.h"
#include "unity.h"

#include <stddef.h>
#include <string.h>

#include UNIT_TEST_SRC

static union {
    struct gicd_regs regs;
    uint8_t bytes[sizeof(struct gicd_regs)];
} gicd_frame;
static struct gicd_regs expected_regs;
static struct gict_regs gict_regs;
static struct gic_context test_ctx;

void setUp(void)
{
    const uint32_t typer = GICD_TYPER_ESPI | 30U;

    memset(&gicd_frame, 0, sizeof(gicd_frame));
    memset(&gict_regs, 0, sizeof(gict_regs));
    memset(&test_ctx, 0, sizeof(test_ctx));
    memcpy(
        &gicd_frame.bytes[offsetof(struct gicd_regs, TYPER)],
        &typer,
        sizeof(typer));
    test_ctx.gicd_base = (uintptr_t)gicd_frame.bytes;
    test_ctx.gicd_regs = &gicd_frame.regs;
    test_ctx.gict_regs = &gict_regs;
}

void tearDown(void)
{
}

static void check_recovery(bool is_extended)
{
    const uint32_t active_error = UINT32_C(1) << 2;
    const unsigned int error_bank = is_extended ? 1 : 2;
    unsigned int interrupt_bank = is_extended ? 0 : 1;
    unsigned int clean_bank = 0;
#if (APOLLO_QVP_PLATFORM_VARIANT == APOLLO_QVP_VARIANT_FVP)
    interrupt_bank = error_bank;
    clean_bank = error_bank;
#endif
    const struct gicd_interrupt_clean_state clean = {
        .valid = true,
        .cfg_idx0 = is_extended ? 0 : 2,
        .cfg_idx1 = is_extended ? 1 : 3,
        .nsacr_idx0 = is_extended ? 0 : 2,
        .nsacr_idx1 = is_extended ? 1 : 3,
        .group = UINT32_C(0x12345678),
        .grpmod = UINT32_C(0x89ABCDEF),
        .enable_bits = UINT32_C(0xFFFFFFF7),
        .icfgr0 = UINT32_C(0x55555555),
        .icfgr1 = UINT32_C(0xAAAAAAAA),
        .nsacr0 = UINT32_C(0x11223344),
        .nsacr1 = UINT32_C(0x55667788),
    };
    struct gicd_interrupt_clean_state *clean_states = is_extended ?
        test_ctx.clean_config.gicd.extended :
        test_ctx.clean_config.gicd.normal;

    /* Different valid state at the error-bank index catches index conflation.
     */
    clean_states[error_bank].valid = true;
    clean_states[clean_bank] = clean;
    test_ctx.gict_regs_snapshot.err_regs[2].ERRXMISC0 = is_extended ? 962 : 2;
    memcpy(&expected_regs, gicd_frame.bytes, sizeof(expected_regs));

    if (is_extended) {
        test_ctx.gicd_regs_snapshot.ICERRR_E[error_bank] = active_error;
        expected_regs.ICERRR_E[error_bank] = active_error;
        expected_regs.ICENABLER_E[interrupt_bank] = active_error;
        expected_regs.IGROUPR_E[interrupt_bank] = clean.group;
        expected_regs.IGRPMODR_E[interrupt_bank] = clean.grpmod;
        expected_regs.ICFGR_E[0] = clean.icfgr0;
        expected_regs.ICFGR_E[1] = clean.icfgr1;
        expected_regs.NSACR_E[0] = clean.nsacr0;
        expected_regs.NSACR_E[1] = clean.nsacr1;
        expected_regs.ICPENDR_E[interrupt_bank] = active_error;
        expected_regs.ICACTIVER_E[interrupt_bank] = active_error;
        expected_regs.ISENABLER_E[interrupt_bank] =
            clean.enable_bits & active_error;
    } else {
        test_ctx.gicd_regs_snapshot.ICERRR[error_bank] = active_error;
        expected_regs.ICERRR[error_bank] = active_error;
        expected_regs.ICENABLER[interrupt_bank] = active_error;
        expected_regs.IGROUPR[interrupt_bank] = clean.group;
        expected_regs.IGRPMODR[interrupt_bank] = clean.grpmod;
        expected_regs.ICFGR[2] = clean.icfgr0;
        expected_regs.ICFGR[3] = clean.icfgr1;
        expected_regs.NSACR[2] = clean.nsacr0;
        expected_regs.NSACR[3] = clean.nsacr1;
        expected_regs.ICPENDR[interrupt_bank] = active_error;
        expected_regs.ICACTIVER[interrupt_bank] = active_error;
        expected_regs.ISENABLER[interrupt_bank] =
            clean.enable_bits & active_error;
    }

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, handle_gic_720ae_spi_error_recovery(&test_ctx));
    /* RAM records the writes; this does not emulate hardware W1C behavior. */
    TEST_ASSERT_EQUAL_MEMORY(
        &expected_regs, gicd_frame.bytes, sizeof(expected_regs));
}

void test_standard_spi_recovery_uses_variant_register_banks(void)
{
    check_recovery(false);
}

void test_extended_spi_recovery_uses_variant_register_banks(void)
{
    check_recovery(true);
}

void test_spi_id_boundary_preserves_error_bank_workaround(void)
{
    bool is_extended;
    uint32_t bank;
    uint32_t bit;

    get_gicd_spi_error_location(959, &is_extended, &bank, &bit);
    TEST_ASSERT_FALSE(is_extended);
    TEST_ASSERT_EQUAL_UINT32(31, bank);
    TEST_ASSERT_EQUAL_HEX32(UINT32_C(1) << 31, bit);
    TEST_ASSERT_EQUAL_UINT32(991, gicd_get_spi_intid(959));

    get_gicd_spi_error_location(960, &is_extended, &bank, &bit);
#if (APOLLO_QVP_PLATFORM_VARIANT == APOLLO_QVP_VARIANT_RTL)
    TEST_ASSERT_TRUE(is_extended);
    TEST_ASSERT_EQUAL_UINT32(1, bank);
#else
    TEST_ASSERT_FALSE(is_extended);
    TEST_ASSERT_EQUAL_UINT32(32, bank);
#endif
    TEST_ASSERT_EQUAL_HEX32(1, bit);
#if (APOLLO_QVP_PLATFORM_VARIANT == APOLLO_QVP_VARIANT_RTL)
    TEST_ASSERT_EQUAL_UINT32(4096, gicd_get_spi_intid(960));
    TEST_ASSERT_EQUAL_UINT32(4098, gicd_get_spi_intid(962));
#else
    TEST_ASSERT_EQUAL_UINT32(992, gicd_get_spi_intid(960));
    TEST_ASSERT_EQUAL_UINT32(5058, gicd_get_spi_intid(962));
#endif
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_standard_spi_recovery_uses_variant_register_banks);
    RUN_TEST(test_extended_spi_recovery_uses_variant_register_banks);
    RUN_TEST(test_spi_id_boundary_preserves_error_bank_workaround);

    return UNITY_END();
}
