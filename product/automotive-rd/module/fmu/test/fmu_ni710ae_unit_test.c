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
#include <fwk_mmio.h>
#include <fwk_string.h>

#include UNIT_TEST_SRC

#include <control/mod_fmu_control_api.h>
#include <mod_fmu.h>

extern const struct mod_fmu_control_api fmu_ni710ae_control_api;

#define TEST_FMU_ID FWK_ID_ELEMENT(FWK_MODULE_IDX_FMU, 0)

#define TEST_FMU_ERR_SMEN 0xE204
#define TEST_FMU_ERRDEVID 0xFFC8
#define TEST_FMU_ERR_STATUS(n) (0x010 + ((n) * 64U))
#define TEST_FMU_ERRGSR        0xE000
#define TEST_FMU_SM_SYSTEM_INPUT_ERROR FWK_BIT(4)

static uint8_t fmu_reg[64 * FWK_KIB] = { 0 };

static const struct mod_fmu_hw_config fmu_hardware = {
    .base = (uintptr_t)&fmu_reg[0],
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

void test_fmu_ni710ae_inject(void)
{
    int status;
    struct mod_fmu_fault fault = {
        .device_idx = 0,
        .node_idx = 1,
        .sm_idx = 2,
    };

    /* Set numer of records value to 1 */
    fwk_mmio_write_32((uintptr_t)fmu_reg + TEST_FMU_ERRDEVID, FWK_BIT(1));

    fwk_module_get_data_ExpectAndReturn(TEST_FMU_ID, &fmu_config);
    status = fmu_ni710ae_control_api.inject(&fault);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

void test_fmu_ni710ae_next_fault_simple(void)
{
    bool fault_pending;
    int status;
    struct mod_fmu_fault fault = {
        .device_idx = 0,
        .node_idx = 1,
        .sm_idx = TEST_FMU_SM_SYSTEM_INPUT_ERROR,
    };
    unsigned int node;

    /* Set up FMU fault response */
    fwk_mmio_write_32((uintptr_t)fmu_reg + TEST_FMU_ERRGSR, FWK_BIT(1));
    fwk_mmio_write_32(
        (uintptr_t)fmu_reg + TEST_FMU_ERR_STATUS(1),
        TEST_FMU_SM_SYSTEM_INPUT_ERROR << FMU_ERR_STATUS_IERR_SHIFT);

    status = fault_peek(&fmu_config, &node, &fault_pending);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_TRUE(fault_pending);
    status = fault_ack(&fmu_config, &fault, node);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(1, fault.node_idx);
    TEST_ASSERT_EQUAL(TEST_FMU_SM_SYSTEM_INPUT_ERROR, fault.sm_idx);
}

void test_fmu_ni710ae_next_fault_multiple_pending(void)
{
    bool fault_pending;
    int status;
    unsigned int node;

    fwk_mmio_write_32(
        (uintptr_t)fmu_reg + TEST_FMU_ERRGSR,
        FWK_BIT(1) | FWK_BIT(5));

    status = fault_peek(&fmu_config, &node, &fault_pending);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_TRUE(fault_pending);
    TEST_ASSERT_EQUAL(5, node);
}

void test_fmu_ni710ae_set_enabled(void)
{
    int status;
    struct mod_fmu_fault fault = {
        .device_idx = 0,
        .node_idx = 2,
        .sm_idx = 1,
    };
    uint32_t val;

    /* Set numer of records value to 1*/
    fwk_mmio_write_32((uintptr_t)fmu_reg + TEST_FMU_ERRDEVID, FWK_BIT(1));

    /* Set value to true and read back */
    fwk_module_get_data_ExpectAndReturn(TEST_FMU_ID, &fmu_config);
    status = fmu_ni710ae_control_api.set_enabled(&fault, true);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    val = fwk_mmio_read_32(fmu_config.hardware->base + TEST_FMU_ERR_SMEN);
    TEST_ASSERT_EQUAL_HEX(0x0003FFFF, val);

    /* Set value to false and read back */
    fwk_module_get_data_ExpectAndReturn(TEST_FMU_ID, &fmu_config);
    status = fmu_ni710ae_control_api.set_enabled(&fault, false);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    val = fwk_mmio_read_32(fmu_config.hardware->base + TEST_FMU_ERR_SMEN);
    TEST_ASSERT_EQUAL_HEX(0, val);
}

void test_fmu_ni710ae_set_critical(void)
{
    int status;
    struct mod_fmu_fault fault = {
        .device_idx = 0,
        .node_idx = 2,
        .sm_idx = 1,
    };
    uint32_t val;

    /* Set value to true and read back */
    fwk_module_get_data_ExpectAndReturn(TEST_FMU_ID, &fmu_config);
    status = fmu_ni710ae_control_api.set_critical(&fault, true);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    val = fwk_mmio_read_32(fmu_config.hardware->base + TEST_FMU_ERR_SMEN);
    TEST_ASSERT_EQUAL_HEX(0x0003BFFF, val);

    /* Set value to false and read back */
    fwk_module_get_data_ExpectAndReturn(TEST_FMU_ID, &fmu_config);
    status = fmu_ni710ae_control_api.set_critical(&fault, false);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    val = fwk_mmio_read_32(fmu_config.hardware->base + TEST_FMU_ERR_SMEN);
    TEST_ASSERT_EQUAL_HEX(0x0003FFFF, val);
}

int fmu_test_main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_fmu_ni710ae_next_fault_simple);
    RUN_TEST(test_fmu_ni710ae_next_fault_multiple_pending);
    RUN_TEST(test_fmu_ni710ae_set_enabled);
    RUN_TEST(test_fmu_ni710ae_set_critical);
    RUN_TEST(test_fmu_ni710ae_inject);

    return UNITY_END();
}

#if !defined(TEST_ON_TARGET)
int main(void)
{
    return fmu_test_main();
}
#endif
