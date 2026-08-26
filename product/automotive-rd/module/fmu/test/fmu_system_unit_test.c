/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "scp_unity.h"
#include "unity.h"

#include <Mockfwk_interrupt.h>
#include <Mockfwk_module.h>

#include <fwk_macros.h>
#include <fwk_mm.h>
#include <fwk_string.h>

#include UNIT_TEST_SRC

#include <control/internal/fmu_control_driver.h>
#include <mod_fmu.h>

extern const struct fmu_control_driver fmu_system_control_driver;

#define TEST_FMU_ID FWK_ID_ELEMENT(FWK_MODULE_IDX_FMU, 0)

#define TEST_FMU_ERRIMPDEF_IE_MASK  FWK_GEN_MASK(13, 9)
#define TEST_FMU_ERRIMPDEF_IE_SHIFT 9
#define TEST_FMU_SM_SYSTEM_INPUT_ERROR FWK_BIT(4)

static uint8_t fmu_reg[64 * FWK_KIB] = { 0 };

static const struct mod_fmu_hw_config fmu_hardware = {
    .base = (uintptr_t)fmu_reg,
};

struct mod_fmu_dev_config fmu_config = {
    .hardware = &fmu_hardware,
};

void setUp(void)
{
    /* Clear the cluster control registers between tests */
    fwk_str_memset(fmu_reg, 0, sizeof(fmu_reg));
}

void tearDown(void)
{
    /* Do nothing */
}

void test_fmu_system_inject(void)
{
    int status;
    uint32_t val;
    volatile struct system_fmu_reg *registers =
        (volatile struct system_fmu_reg *)fmu_reg;
    struct mod_fmu_fault fault = {
        .device_idx = 0,
        .node_idx = 1,
        .sm_idx = TEST_FMU_SM_SYSTEM_INPUT_ERROR,
    };

    status = fmu_system_control_driver.inject(&fmu_config, &fault);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    /* Assert fault has been injected */
    val = registers->impdef.error_record[1].value;
    TEST_ASSERT_BITS(
        TEST_FMU_ERRIMPDEF_IE_MASK,
        TEST_FMU_SM_SYSTEM_INPUT_ERROR << TEST_FMU_ERRIMPDEF_IE_SHIFT,
        val);
}

void test_fmu_system_next_fault_simple(void)
{
    bool fault_pending;
    int status;
    volatile struct system_fmu_reg *registers =
        (volatile struct system_fmu_reg *)fmu_reg;
    struct mod_fmu_fault fault = {
        .device_idx = 0,
        .node_idx = 1,
        .sm_idx = TEST_FMU_SM_SYSTEM_INPUT_ERROR,
    };
    unsigned int node;

    /* Set up FMU fault response */
    registers->errgsr[0].low = FWK_BIT(1);
    registers->error_record[1].status =
        TEST_FMU_SM_SYSTEM_INPUT_ERROR << FMU_ERR_STATUS_IERR_SHIFT;

    status = fault_peek(&fmu_config, &node, &fault_pending);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_TRUE(fault_pending);
    status = fault_ack(&fmu_config, &fault, node);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(1, fault.node_idx);
    TEST_ASSERT_EQUAL(TEST_FMU_SM_SYSTEM_INPUT_ERROR, fault.sm_idx);
}

void test_fmu_system_next_fault_multiple_pending(void)
{
    bool fault_pending;
    int status;
    volatile struct system_fmu_reg *registers =
        (volatile struct system_fmu_reg *)fmu_reg;
    unsigned int node;

    registers->errgsr[0].low = FWK_BIT(1) | FWK_BIT(5);

    status = fault_peek(&fmu_config, &node, &fault_pending);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_TRUE(fault_pending);
    TEST_ASSERT_EQUAL(5, node);
}

void test_fmu_system_next_fault_upstream(void)
{
    bool fault_pending;
    int status;
    unsigned int node;

    status = fault_peek(&fmu_config, &node, &fault_pending);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_FALSE(fault_pending);
}

void test_fmu_system_set_enabled(void)
{
    int status;
    bool enabled;
    struct mod_fmu_fault fault = {
        .device_idx = 0,
        .node_idx = 2,
        .sm_idx = MOD_FMU_SM_ALL,
    };
    /* Set value to true and read back */
    status =
        fmu_system_control_driver.set_enabled(&fmu_config, &fault, true);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status =
        fmu_system_control_driver.get_enabled(&fmu_config, &fault, &enabled);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(true, enabled);

    /* Set value to false and read back */
    status =
        fmu_system_control_driver.set_enabled(&fmu_config, &fault, false);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status =
        fmu_system_control_driver.get_enabled(&fmu_config, &fault, &enabled);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(false, enabled);
}

void test_fmu_system_set_count(void)
{
    int status;
    uint8_t count;
    status = fmu_system_control_driver.set_count(&fmu_config, 12, 13);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = fmu_system_control_driver.get_count(&fmu_config, 12, &count);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(13, count);
}

void test_fmu_system_set_threshold(void)
{
    int status;
    uint8_t count;
    status = fmu_system_control_driver.set_threshold(&fmu_config, 34, 25);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status =
        fmu_system_control_driver.get_threshold(&fmu_config, 34, &count);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(25, count);
}

void test_fmu_system_set_upgrade_enabled(void)
{
    int status;
    bool enabled;
    /* Set value to true and read back */
    status = fmu_system_control_driver.set_upgrade_enabled(
        &fmu_config, 101, true);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = fmu_system_control_driver.get_upgrade_enabled(
        &fmu_config, 101, &enabled);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(true, enabled);

    /* Set value to false and read back */
    status = fmu_system_control_driver.set_upgrade_enabled(
        &fmu_config, 101, false);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = fmu_system_control_driver.get_upgrade_enabled(
        &fmu_config, 101, &enabled);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(false, enabled);
}

int fmu_test_main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_fmu_system_inject);
    RUN_TEST(test_fmu_system_next_fault_simple);
    RUN_TEST(test_fmu_system_next_fault_multiple_pending);
    RUN_TEST(test_fmu_system_next_fault_upstream);
    RUN_TEST(test_fmu_system_set_enabled);
    RUN_TEST(test_fmu_system_set_count);
    RUN_TEST(test_fmu_system_set_threshold);
    RUN_TEST(test_fmu_system_set_upgrade_enabled);

    return UNITY_END();
}

#if !defined(TEST_ON_TARGET)
int main(void)
{
    return fmu_test_main();
}
#endif
