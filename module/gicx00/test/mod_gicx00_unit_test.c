/*
 * Arm SCP/MCP Software
 * Copyright (c) 2024-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "internal/gicx00_reg.h"
#include "scp_unity.h"
#include "unity.h"

#include <Mockfwk_id.h>
#include <Mockgicx00_reg.h>
#include <config_gicx00.h>

#include <string.h>

#include UNIT_TEST_SRC

#define FWK_MODULE_IDX_GICX00 0

static unsigned int igrpen0_write_count;

void setUp(void)
{
    memset(gicd_reg, 0, GICD_SIZE);
    memset(gicr_reg, 0, GICR_SIZE);
    igrpen0_write_count = 0;
}

void tearDown(void)
{
}

/* Verify that Group 0 is accessed only after the redistributor is awake. */
static void check_redistributor_awake(uint64_t value, int cmock_num_calls)
{
    uint32_t reg;

    (void)value;
    (void)cmock_num_calls;

    if (igrpen0_write_count++ != 0) {
        return;
    }

    reg = fwk_mmio_read_32((uintptr_t)(gicr_reg + GICR_WAKER));
    TEST_ASSERT_EQUAL_UINT32(
        0, reg & (GICR_WAKER_PROCESSOR_SLEEP | GICR_WAKER_CHILDREN_ASLEEP));
}

/* Verify that interrupt registers are initialized while Group 0 is disabled. */
static void check_interrupt_initialization_sequence(
    uint64_t value,
    int cmock_num_calls)
{
    uint32_t reg;

    (void)value;
    (void)cmock_num_calls;

    reg =
        fwk_mmio_read_32((uintptr_t)(gicr_reg + GICR_SGI_BASE + GICR_IGROUPR0));

    if (igrpen0_write_count++ == 0) {
        TEST_ASSERT_EQUAL_UINT32(UINT32_MAX, reg);
    } else {
        TEST_ASSERT_EQUAL_UINT32(0, reg);
    }
}

void test_mod_gicx00_init_gic720ae(void)
{
    fwk_id_t id;
    int status;
    uint32_t reg;

    id = FWK_ID_MODULE(FWK_MODULE_IDX_GICX00);

    write_icc_sre_Expect(0xF);
    write_igrpen0_el1_Expect(ICC_IGRPEN0_DISABLE);
    write_icc_pmr_Expect(0xFF);
    write_igrpen0_el1_Expect(ICC_IGRPEN0_ENABLE);
    read_mpidr_el1_ExpectAndReturn(0x7);

    /* Configure as a GIC720AE and initialize the GICR_PWRR register */
    fwk_mmio_write_32((uintptr_t)(gicr_reg + GICR_IIDR), GICR_IIDR_GIC720AE);
    fwk_mmio_write_32(
        (uintptr_t)(gicr_reg + GICR_PWRR),
        GICR_PWRR_RDPD | GICR_PWRR_RDAG | GICR_PWRR_RDGPD | GICR_PWRR_RDGPO);

    status = gicx00_init(id, 0, config_gicx00_ut.data);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    /* Verify that PWRR was cleared */
    reg = fwk_mmio_read_32((uintptr_t)(gicr_reg + GICR_PWRR));
    TEST_ASSERT_EQUAL(GICR_PWRR_RDGPD | GICR_PWRR_RDGPO, reg);
}

void test_mod_gicx00_init(void)
{
    fwk_id_t id;
    int status;
    uint32_t reg;
    uint64_t irouter;

    id = FWK_ID_MODULE(FWK_MODULE_IDX_GICX00);

    write_icc_sre_Expect(0xF);
    write_igrpen0_el1_Expect(ICC_IGRPEN0_DISABLE);
    write_icc_pmr_Expect(0xFF);
    write_igrpen0_el1_Expect(ICC_IGRPEN0_ENABLE);
    read_mpidr_el1_ExpectAndReturn(0x7);

    /* Initialize GICR_WAKER */
    fwk_mmio_write_32(
        (uintptr_t)(gicr_reg + GICR_WAKER), GICR_WAKER_PROCESSOR_SLEEP);

    /* Initialize GICR_TYPER with 1020 interrupts */
    fwk_mmio_write_32((uintptr_t)(gicd_reg + GICD_TYPER), 0x1E);

    status = gicx00_init(id, 0, config_gicx00_ut.data);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    /* Verify GIC registers */
    reg = fwk_mmio_read_32((uintptr_t)(gicd_reg + GICD_CTLR));
    TEST_ASSERT_EQUAL(0x51, reg);
    reg = fwk_mmio_read_32((uintptr_t)(gicr_reg + GICR_WAKER));
    TEST_ASSERT_EQUAL(0, reg);

    /* Verify GICD_IROUTER<n> */
    irouter = fwk_mmio_read_64(
        (uintptr_t)(gicd_reg + GICD_IROUTER(INTERRUPT_ID_PPI_LIMIT)));
    TEST_ASSERT_EQUAL(irouter, 0x7);
}

/* Test that the redistributor is awake before disabling Group 0 interrupts. */
void test_mod_gicx00_wakes_redistributor_before_disabling_group0(void)
{
    fwk_id_t id;
    int status;

    id = FWK_ID_MODULE(FWK_MODULE_IDX_GICX00);

    write_icc_sre_Expect(0xF);
    write_igrpen0_el1_Expect(ICC_IGRPEN0_DISABLE);
    write_icc_pmr_Expect(0xFF);
    write_igrpen0_el1_Expect(ICC_IGRPEN0_ENABLE);
    write_igrpen0_el1_AddCallback(check_redistributor_awake);
    read_mpidr_el1_ExpectAndReturn(0x7);

    fwk_mmio_write_32(
        (uintptr_t)(gicr_reg + GICR_WAKER), GICR_WAKER_PROCESSOR_SLEEP);

    status = gicx00_init(id, 0, config_gicx00_ut.data);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

/* Test the Group 0 disable, interrupt setup, and enable sequence. */
void test_mod_gicx00_initializes_interrupts_while_group0_is_disabled(void)
{
    fwk_id_t id;
    int status;

    id = FWK_ID_MODULE(FWK_MODULE_IDX_GICX00);

    write_icc_sre_Expect(0xF);
    write_igrpen0_el1_Expect(ICC_IGRPEN0_DISABLE);
    write_icc_pmr_Expect(0xFF);
    write_igrpen0_el1_Expect(ICC_IGRPEN0_ENABLE);
    write_igrpen0_el1_AddCallback(check_interrupt_initialization_sequence);
    read_mpidr_el1_ExpectAndReturn(0x7);

    fwk_mmio_write_32(
        (uintptr_t)(gicr_reg + GICR_SGI_BASE + GICR_IGROUPR0), UINT32_MAX);

    status = gicx00_init(id, 0, config_gicx00_ut.data);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

int template_test_main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_mod_gicx00_init);
    RUN_TEST(test_mod_gicx00_init_gic720ae);
    RUN_TEST(test_mod_gicx00_wakes_redistributor_before_disabling_group0);
    RUN_TEST(test_mod_gicx00_initializes_interrupts_while_group0_is_disabled);

    return UNITY_END();
}

#if !defined(TEST_ON_TARGET)
int main(void)
{
    return template_test_main();
}
#endif
