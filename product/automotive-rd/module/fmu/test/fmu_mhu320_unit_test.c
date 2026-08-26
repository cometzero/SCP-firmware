/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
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

#include <control/mod_fmu_control_api.h>
#include <mod_fmu.h>
#include <mod_timer.h>

extern const struct mod_fmu_control_api fmu_mhu320_control_api;

#define TEST_FMU_ID FWK_ID_ELEMENT(FWK_MODULE_IDX_FMU, 0)

static uint8_t fmu_reg[64 * FWK_KIB];

static const struct mod_fmu_hw_config fmu_hardware = {
    .base = (uintptr_t)fmu_reg,
};

static struct mod_fmu_dev_config fmu_config = {
    .hardware = &fmu_hardware,
};

static int wait(
    fwk_id_t dev_id,
    uint32_t microseconds,
    bool (*condition)(void *),
    void *data)
{
    return condition(data) ? FWK_SUCCESS : FWK_E_DATA;
}

static struct mod_timer_api timer_api_impl = {
    .wait = wait,
};

void setUp(void)
{
    fwk_str_memset(fmu_reg, 0, sizeof(fmu_reg));
    timer_api = &timer_api_impl;
}

void tearDown(void)
{
}

void test_fmu_mhu320_inject_and_configure(void)
{
    int status;
    volatile struct mhu320_fmu_reg *registers =
        (volatile struct mhu320_fmu_reg *)fmu_reg;
    struct mod_fmu_fault fault = {
        .device_idx = 0,
        .node_idx = 2,
        .sm_idx = 1,
    };

    fwk_module_get_data_ExpectAndReturn(TEST_FMU_ID, &fmu_config);
    status = fmu_mhu320_control_api.inject(&fault);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_HEX32(
        0x20000100,
        registers->smerr);

    fwk_module_get_data_ExpectAndReturn(TEST_FMU_ID, &fmu_config);
    status = fmu_mhu320_control_api.set_enabled(&fault, true);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_HEX32(
        0x20000101,
        registers->smen);

    fwk_module_get_data_ExpectAndReturn(TEST_FMU_ID, &fmu_config);
    status = fmu_mhu320_control_api.set_critical(&fault, true);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_HEX32(
        0x20000101,
        registers->smcr);
}

void test_fmu_mhu320_fault_peek_and_ack(void)
{
    bool exists;
    volatile struct mhu320_fmu_reg *registers =
        (volatile struct mhu320_fmu_reg *)fmu_reg;
    bool fault_tracked = false;
    unsigned int node = 0;
    struct mod_fmu_fault fault = { 0 };

    /* Record pair 2 represents MHU block type 2. */
    registers->errgsr = FWK_BIT(5);
    registers->error_record[5].status =
        (1UL << FMU_ERRSTATUS_SMID_SHIFT) | FMU_ERRSTATUS_V_MASK;

    exists = fault_peek(&fmu_config, &node);
    fault_ack(&fmu_config, &fault, node, &fault_tracked);

    TEST_ASSERT_TRUE(exists);
    TEST_ASSERT_EQUAL(2, fault.node_idx);
    TEST_ASSERT_EQUAL(1, fault.sm_idx);
    TEST_ASSERT_TRUE(fault_tracked);
}

int fmu_test_main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_fmu_mhu320_inject_and_configure);
    RUN_TEST(test_fmu_mhu320_fault_peek_and_ack);

    return UNITY_END();
}

#if !defined(TEST_ON_TARGET)
int main(void)
{
    return fmu_test_main();
}
#endif
