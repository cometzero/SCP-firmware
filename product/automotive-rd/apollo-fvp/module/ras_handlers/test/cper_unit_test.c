/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "cper.h"
#include "scp_unity.h"
#include "unity.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include UNIT_TEST_SRC

#define TEST_ERR_STATUS_AV      (UINT64_C(1) << 31)
#define TEST_ERR_STATUS_V       (UINT64_C(1) << 30)
#define TEST_ERR_STATUS_UE      (UINT64_C(1) << 29)
#define TEST_ERR_STATUS_CE_SOME (UINT64_C(0x2) << 24)
#define TEST_ERR_STATUS_DE      (UINT64_C(1) << 23)
#define TEST_ERR_STATUS_UET_UEO (UINT64_C(0x2) << 20)
#define TEST_ERR_STATUS_UET_UER (UINT64_C(0x3) << 20)

#define TEST_MAKE_STATUS(extra_bits, serr) \
    (TEST_ERR_STATUS_V | (extra_bits) | (serr))

#define TEST_MAKE_INPUT( \
    out_buffer, \
    out_buffer_size, \
    input_error_records, \
    input_num_records, \
    input_type, \
    input_component_type, \
    input_power_status) \
    ((cper_generate_params_t){ \
        .buffer = (out_buffer), \
        .buffer_size = (out_buffer_size), \
        .error_records = (input_error_records), \
        .num_error_records = (input_num_records), \
        .type = (input_type), \
        .component_type = (input_component_type), \
        .power_status = (input_power_status), \
    })

void setUp(void)
{
}

void tearDown(void)
{
}

void test_cper_buffer_is_null(void)
{
    cper_generate_params_t st_input = { 0 };

    TEST_ASSERT_EQUAL(CPER_ERR_INVAL, cper_generate(st_input));
}

void test_cper_buffer_too_small_is_rejected(void)
{
    uint8_t buffer[sizeof(cper_record_t) - 1] = { 0 };
    uint64_t error_records[CPER_RAS_NODE_ERROR_REGISTERS_COUNT] = { 0 };
    error_records[ARM_RAS_ERROR_REG_INDEX_STATUS] =
        TEST_MAKE_STATUS(TEST_ERR_STATUS_CE_SOME, 0x00);

    TEST_ASSERT_EQUAL(
        CPER_ERR_NOSPC,
        cper_generate(TEST_MAKE_INPUT(
            buffer,
            sizeof(buffer),
            error_records,
            CPER_RAS_NODE_ERROR_REGISTERS_COUNT,
            CPER_TYPE_ARM_RAS_NODE,
            CPER_RAS_COMPONENT_TYPE_GIC_ERROR,
            0x00)));
}

void test_cper_error_records_is_null(void)
{
    uint8_t buffer[sizeof(cper_record_t)] = { 0 };
    cper_generate_params_t st_input = {
        .buffer = buffer,
        .buffer_size = sizeof(buffer),
        .error_records = NULL,
        .num_error_records = CPER_RAS_NODE_ERROR_REGISTERS_COUNT,
        .type = CPER_TYPE_ARM_RAS_NODE,
    };

    TEST_ASSERT_EQUAL(CPER_ERR_INVAL, cper_generate(st_input));
}

void test_cper_unsupported_type_is_rejected(void)
{
    uint8_t buffer[sizeof(cper_record_t)] = { 0 };
    uint64_t error_records[CPER_RAS_NODE_ERROR_REGISTERS_COUNT] = { 0 };
    error_records[ARM_RAS_ERROR_REG_INDEX_STATUS] =
        TEST_MAKE_STATUS(TEST_ERR_STATUS_CE_SOME, 0x00);

    TEST_ASSERT_EQUAL(
        CPER_ERR_UNSUPPORTED,
        cper_generate(TEST_MAKE_INPUT(
            buffer,
            sizeof(buffer),
            error_records,
            CPER_RAS_NODE_ERROR_REGISTERS_COUNT,
            (cper_type_t)CPER_TYPE_COUNT,
            0x00,
            0x00)));
}

void test_cper_invalid_status_record_is_rejected(void)
{
    uint8_t buffer[sizeof(cper_record_t)] = { 0 };
    uint64_t error_records[CPER_RAS_NODE_ERROR_REGISTERS_COUNT] = { 0 };
    TEST_ASSERT_EQUAL(
        CPER_ERR_STATUS_REG_INVALID,
        cper_generate(TEST_MAKE_INPUT(
            buffer,
            sizeof(buffer),
            error_records,
            CPER_RAS_NODE_ERROR_REGISTERS_COUNT,
            CPER_TYPE_ARM_RAS_NODE,
            CPER_RAS_COMPONENT_TYPE_GIC_ERROR,
            0x00)));
}

void test_cper_gic_generation_success(void)
{
    uint8_t buffer[sizeof(cper_record_t)] = { 0 };
    uint64_t error_records[CPER_RAS_NODE_ERROR_REGISTERS_COUNT] = {
        UINT64_C(0x11), /* ERRXFR */
        UINT64_C(0x22), /* ERRXCTLR */
        TEST_MAKE_STATUS(TEST_ERR_STATUS_AV | TEST_ERR_STATUS_CE_SOME, 0x00),
        UINT64_C(0x44), /* ERRXADDR */
        UINT64_C(0x55), /* ERRXMISC0 */
        UINT64_C(0x66), /* ERRXMISC1 */
    };
    cper_record_t *record = (cper_record_t *)buffer;
    int i_ret;

    i_ret = cper_generate(TEST_MAKE_INPUT(
        buffer,
        sizeof(buffer),
        error_records,
        CPER_RAS_NODE_ERROR_REGISTERS_COUNT,
        CPER_TYPE_ARM_RAS_NODE,
        CPER_RAS_COMPONENT_TYPE_GIC_ERROR,
        0x00));

    TEST_ASSERT_EQUAL(CPER_SUCCESS, i_ret);
    TEST_ASSERT_EQUAL_HEX32(
        CPER_HEADER_SIGNATURE_START,
        record->cper_header.record_header.signature);
    TEST_ASSERT_EQUAL_HEX32(
        CPER_HEADER_SIGNATURE_END,
        record->cper_header.record_header.signature_end);
    TEST_ASSERT_EQUAL_UINT16(
        CPER_REVISION, record->cper_header.record_header.revision);
    TEST_ASSERT_EQUAL_UINT16(
        CPER_SECTION_MAX, record->cper_header.record_header.section_count);
    TEST_ASSERT_TRUE(record->cper_header.record_header.record_id != 0x00);

    TEST_ASSERT_EQUAL_UINT32(
        sizeof(cper_header_t) + offsetof(arm_ras_node_section_t, aux_data),
        record->cper_header.record_header.record_length);
    TEST_ASSERT_EQUAL_UINT32(
        sizeof(cper_header_t),
        record->cper_header.section_desc[0].section_offset);
    TEST_ASSERT_EQUAL_UINT32(
        offsetof(arm_ras_node_section_t, aux_data),
        record->cper_header.section_desc[0].section_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(
        cper_section_type_arm_system_ip,
        record->cper_header.section_desc[0].section_type,
        CPER_UUID_SIZE);
    TEST_ASSERT_EQUAL_UINT32(
        CPER_ERROR_SEVERITY_CORRECTED,
        record->cper_header.record_header.error_severity);
    TEST_ASSERT_EQUAL_UINT32(
        record->cper_header.record_header.error_severity,
        record->cper_header.section_desc[0].section_severity);
    TEST_ASSERT_EQUAL_HEX32(
        CPER_ARM_RAS_NODE_SECTION_REVISION, record->arm_node_section.revision);
    TEST_ASSERT_EQUAL_UINT8(
        CPER_RAS_COMPONENT_TYPE_GIC_ERROR,
        record->arm_node_section.component_type);
    TEST_ASSERT_EQUAL_UINT32(
        1U, record->arm_node_section.err_syndrome_arr_num_entries);
    TEST_ASSERT_EQUAL_UINT16(
        offsetof(arm_ras_node_section_t, error_syndrome),
        record->arm_node_section.err_syndrome_arr_offset);
    TEST_ASSERT_EQUAL_UINT64(
        error_records[ARM_RAS_ERROR_REG_INDEX_FR],
        record->arm_node_section.error_syndrome.err_fr);
    TEST_ASSERT_EQUAL_UINT64(
        error_records[ARM_RAS_ERROR_REG_INDEX_CTLR],
        record->arm_node_section.error_syndrome.err_ctlr);
    TEST_ASSERT_EQUAL_UINT64(
        error_records[ARM_RAS_ERROR_REG_INDEX_STATUS],
        record->arm_node_section.error_syndrome.err_status);
    TEST_ASSERT_EQUAL_UINT64(
        error_records[ARM_RAS_ERROR_REG_INDEX_ADDR],
        record->arm_node_section.error_syndrome.err_addr);
    TEST_ASSERT_EQUAL_UINT64(
        error_records[ARM_RAS_ERROR_REG_INDEX_MISC_0],
        record->arm_node_section.error_syndrome.err_misc0);
    TEST_ASSERT_EQUAL_UINT64(
        error_records[ARM_RAS_ERROR_REG_INDEX_MISC_1],
        record->arm_node_section.error_syndrome.err_misc1);
}

void test_cper_cmn_generation_uses_vendor_component_type(void)
{
    uint8_t buffer[sizeof(cper_record_t)] = { 0 };
    uint64_t error_records[CPER_RAS_NODE_ERROR_REGISTERS_COUNT] = {
        UINT64_C(0x11),
        UINT64_C(0x22),
        TEST_MAKE_STATUS(TEST_ERR_STATUS_AV | TEST_ERR_STATUS_CE_SOME, 0x00),
        UINT64_C(0x44),
        UINT64_C(0x55),
        UINT64_C(0x66),
    };
    cper_record_t *record = (cper_record_t *)buffer;

    TEST_ASSERT_EQUAL(
        CPER_SUCCESS,
        cper_generate(TEST_MAKE_INPUT(
            buffer,
            sizeof(buffer),
            error_records,
            CPER_RAS_NODE_ERROR_REGISTERS_COUNT,
            CPER_TYPE_ARM_RAS_NODE,
            CPER_RAS_COMPONENT_TYPE_VENDOR_DEFINED_ERROR,
            0x00)));

    TEST_ASSERT_EQUAL_UINT8(
        CPER_RAS_COMPONENT_TYPE_VENDOR_DEFINED_ERROR,
        record->arm_node_section.component_type);
    TEST_ASSERT_EQUAL_UINT64(
        error_records[ARM_RAS_ERROR_REG_INDEX_STATUS],
        record->arm_node_section.error_syndrome.err_status);
}

void test_cper_gic_severity_mapping_matrix(void)
{
    struct severity_case {
        uint64_t status;
        uint32_t expected_severity;
    };
    static const struct severity_case test_cases[] = {
        { TEST_MAKE_STATUS(TEST_ERR_STATUS_CE_SOME, 0x00),
          CPER_ERROR_SEVERITY_CORRECTED },
        { TEST_MAKE_STATUS(TEST_ERR_STATUS_DE, 0x00),
          CPER_ERROR_SEVERITY_RECOVERABLE },
        { TEST_MAKE_STATUS(TEST_ERR_STATUS_UE | TEST_ERR_STATUS_UET_UEO, 0x00),
          CPER_ERROR_SEVERITY_RECOVERABLE },
        { TEST_MAKE_STATUS(TEST_ERR_STATUS_UE | TEST_ERR_STATUS_UET_UER, 0x00),
          CPER_ERROR_SEVERITY_RECOVERABLE },
        { TEST_MAKE_STATUS(TEST_ERR_STATUS_UE, 0x00),
          CPER_ERROR_SEVERITY_FATAL },
    };
    uint8_t buffer[sizeof(cper_record_t)] = { 0 };
    uint64_t error_records[CPER_RAS_NODE_ERROR_REGISTERS_COUNT] = { 0 };
    cper_record_t *record = (cper_record_t *)buffer;
    size_t i;

    for (i = 0; i < (sizeof(test_cases) / sizeof(test_cases[0])); i++) {
        error_records[ARM_RAS_ERROR_REG_INDEX_STATUS] = test_cases[i].status;
        TEST_ASSERT_EQUAL(
            CPER_SUCCESS,
            cper_generate(TEST_MAKE_INPUT(
                buffer,
                sizeof(buffer),
                error_records,
                CPER_RAS_NODE_ERROR_REGISTERS_COUNT,
                CPER_TYPE_ARM_RAS_NODE,
                CPER_RAS_COMPONENT_TYPE_GIC_ERROR,
                0x00)));
        TEST_ASSERT_EQUAL_UINT32(
            test_cases[i].expected_severity,
            record->cper_header.record_header.error_severity);
        TEST_ASSERT_EQUAL_UINT32(
            test_cases[i].expected_severity,
            record->cper_header.section_desc[0].section_severity);
    }
}

void test_cper_armcpu_cache_generation_success(void)
{
    uint8_t buffer[sizeof(cper_record_t)] = { 0 };
    uint64_t error_records[CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT] = {
        UINT64_C(0x101),
        UINT64_C(0x202),
        TEST_MAKE_STATUS(
            TEST_ERR_STATUS_AV | TEST_ERR_STATUS_CE_SOME,
            PROC_ERR_STATUS_SERR_INTERNAL_MEM_DATA),
        UINT64_C(0x404),
        PROC_MISC_UNIT_L1_DATA_CACHE,
        UINT64_C(0x606),
        UINT64_C(0x707),
        UINT64_C(0x808),
    };
    cper_record_t *record = (cper_record_t *)buffer;

    TEST_ASSERT_EQUAL(
        CPER_SUCCESS,
        cper_generate(TEST_MAKE_INPUT(
            buffer,
            sizeof(buffer),
            error_records,
            CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT,
            CPER_TYPE_ARM_PROCESSOR,
            1U,
            0x00)));
    TEST_ASSERT_EQUAL_UINT32(
        offsetof(arm_process_error_section_t, context),
        record->cper_header.section_desc[0].section_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(
        cper_section_type_arm_cpu,
        record->cper_header.section_desc[0].section_type,
        CPER_UUID_SIZE);
    TEST_ASSERT_EQUAL_UINT8(
        (1U << PROC_ERROR_INFO_TYPE_CACHE_BIT),
        record->arm_process_error_section.error_info.type);
    TEST_ASSERT_EQUAL_UINT32(
        (1U << PROC_ERROR_VALIDATION_BITS_RUNNING_STATE_VALID_BIT),
        record->arm_process_error_section.validation_bits);
    TEST_ASSERT_EQUAL_UINT16(
        1U, record->arm_process_error_section.err_info_num);
    TEST_ASSERT_EQUAL_UINT16(
        0x00, record->arm_process_error_section.context_info_num);
    TEST_ASSERT_EQUAL_UINT32(
        0U, record->arm_process_error_section.running_state);
    TEST_ASSERT_EQUAL_UINT16(
        (1U << ERROR_INFO_VALIDATION_BITS_MULTIPE_ERROR_COUNT_VALID_BIT) |
            (1U << ERROR_INFO_VALIDATION_BITS_PHYSICAL_FAULT_ADDRESS_BIT),
        record->arm_process_error_section.error_info.validation_bits);
    TEST_ASSERT_EQUAL_UINT64(
        error_records[ARM_RAS_ERROR_REG_INDEX_ADDR],
        record->arm_process_error_section.error_info.physical_fault_address);
    TEST_ASSERT_TRUE(
        (record->arm_process_error_section.error_info.arm_proc_error_info.cache
             .bits.validation_bits &
         0x01U) != 0x00);
    TEST_ASSERT_EQUAL_UINT8(
        1U,
        record->arm_process_error_section.error_info.arm_proc_error_info.cache
            .bits.transaction_type);
    TEST_ASSERT_TRUE(
        (record->arm_process_error_section.error_info.arm_proc_error_info.cache
             .bits.validation_bits &
         0x04U) != 0x00);
    TEST_ASSERT_EQUAL_UINT8(
        1U,
        record->arm_process_error_section.error_info.arm_proc_error_info.cache
            .bits.level);
    TEST_ASSERT_TRUE(
        (record->arm_process_error_section.error_info.arm_proc_error_info.cache
             .bits.validation_bits &
         0x10U) != 0x00);
    TEST_ASSERT_EQUAL_UINT8(
        1U,
        record->arm_process_error_section.error_info.arm_proc_error_info.cache
            .bits.corrected);
}

void test_cper_armcpu_tlb_generation_success(void)
{
    uint8_t buffer[sizeof(cper_record_t)] = { 0 };
    uint64_t error_records[CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT] = {
        UINT64_C(0x111),
        UINT64_C(0x222),
        TEST_MAKE_STATUS(
            TEST_ERR_STATUS_AV | TEST_ERR_STATUS_UE | TEST_ERR_STATUS_UET_UEO,
            PROC_ERR_STATUS_SERR_TLB_DATA),
        UINT64_C(0x444),
        PROC_MISC_UNIT_L2_TLB,
        UINT64_C(0x666),
        UINT64_C(0x777),
        UINT64_C(0x888),
    };
    cper_record_t *record = (cper_record_t *)buffer;

    TEST_ASSERT_EQUAL(
        CPER_SUCCESS,
        cper_generate(TEST_MAKE_INPUT(
            buffer,
            sizeof(buffer),
            error_records,
            CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT,
            CPER_TYPE_ARM_PROCESSOR,
            0x00,
            0x00)));
    TEST_ASSERT_EQUAL_UINT8(
        (1U << PROC_ERROR_INFO_TYPE_TLB_BIT),
        record->arm_process_error_section.error_info.type);
    TEST_ASSERT_TRUE(
        (record->arm_process_error_section.error_info.arm_proc_error_info.tlb
             .bits.validation_bits &
         0x01U) != 0x00);
    TEST_ASSERT_EQUAL_UINT8(
        2U,
        record->arm_process_error_section.error_info.arm_proc_error_info.tlb
            .bits.transaction_type);
    TEST_ASSERT_TRUE(
        (record->arm_process_error_section.error_info.arm_proc_error_info.tlb
             .bits.validation_bits &
         0x04U) != 0x00);
    TEST_ASSERT_EQUAL_UINT8(
        2U,
        record->arm_process_error_section.error_info.arm_proc_error_info.tlb
            .bits.level);
    TEST_ASSERT_EQUAL_UINT8(
        0x00,
        record->arm_process_error_section.error_info.arm_proc_error_info.tlb
            .bits.corrected);
    TEST_ASSERT_TRUE(
        (record->arm_process_error_section.error_info.arm_proc_error_info.tlb
             .bits.validation_bits &
         0x40U) != 0x00);
    TEST_ASSERT_EQUAL_UINT8(
        1U,
        record->arm_process_error_section.error_info.arm_proc_error_info.tlb
            .bits.restartable_pc);
}

void test_cper_armcpu_bus_generation_success(void)
{
    uint8_t buffer[sizeof(cper_record_t)] = { 0 };
    uint64_t error_records[CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT] = {
        UINT64_C(0x1111),
        UINT64_C(0x2222),
        TEST_MAKE_STATUS(
            TEST_ERR_STATUS_AV | TEST_ERR_STATUS_UE | TEST_ERR_STATUS_UET_UER,
            PROC_ERR_STATUS_SERR_COMPLETER_ERROR_RESPONSE),
        UINT64_C(0x4444),
        UINT64_C(0x5555),
        UINT64_C(0x6666),
        UINT64_C(0x7777),
        UINT64_C(0x8888),
    };
    cper_record_t *record = (cper_record_t *)buffer;

    TEST_ASSERT_EQUAL(
        CPER_SUCCESS,
        cper_generate(TEST_MAKE_INPUT(
            buffer,
            sizeof(buffer),
            error_records,
            CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT,
            CPER_TYPE_ARM_PROCESSOR,
            0x00,
            0x00)));
    TEST_ASSERT_EQUAL_UINT8(
        (1U << PROC_ERROR_INFO_TYPE_BUS_BIT),
        record->arm_process_error_section.error_info.type);
    TEST_ASSERT_TRUE(
        (record->arm_process_error_section.error_info.arm_proc_error_info.bus
             .bits.validation_bits &
         0x01U) != 0x00);
    TEST_ASSERT_EQUAL_UINT8(
        2U,
        record->arm_process_error_section.error_info.arm_proc_error_info.bus
            .bits.transaction_type);
    TEST_ASSERT_EQUAL_UINT8(
        0x00,
        record->arm_process_error_section.error_info.arm_proc_error_info.bus
            .bits.corrected);
    TEST_ASSERT_TRUE(
        (record->arm_process_error_section.error_info.arm_proc_error_info.bus
             .bits.validation_bits &
         0x40U) != 0x00);
    TEST_ASSERT_EQUAL_UINT8(
        1U,
        record->arm_process_error_section.error_info.arm_proc_error_info.bus
            .bits.restartable_pc);
}

void test_cper_armcpu_address_invalid_does_not_claim_physical_address_valid(
    void)
{
    uint8_t buffer[sizeof(cper_record_t)] = { 0 };
    uint64_t error_records[CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT] = {
        UINT64_C(0x10),
        UINT64_C(0x20),
        TEST_MAKE_STATUS(
            TEST_ERR_STATUS_CE_SOME, PROC_ERR_STATUS_SERR_INTERNAL_MEM_DATA),
        UINT64_C(0x40),
        PROC_MISC_UNIT_L1_DATA_CACHE,
        UINT64_C(0x60),
        UINT64_C(0x70),
        UINT64_C(0x80),
    };
    cper_record_t *record = (cper_record_t *)buffer;

    TEST_ASSERT_EQUAL(
        CPER_SUCCESS,
        cper_generate(TEST_MAKE_INPUT(
            buffer,
            sizeof(buffer),
            error_records,
            CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT,
            CPER_TYPE_ARM_PROCESSOR,
            0x00,
            0x00)));
    TEST_ASSERT_EQUAL_UINT16(
        (1U << ERROR_INFO_VALIDATION_BITS_MULTIPE_ERROR_COUNT_VALID_BIT),
        record->arm_process_error_section.error_info.validation_bits);
}

void test_cper_armcpu_uarch_generation_success(void)
{
    uint8_t buffer[sizeof(cper_record_t)] = { 0 };
    uint64_t error_records[CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT] = {
        UINT64_C(0x9001),
        UINT64_C(0x9002),
        TEST_MAKE_STATUS(
            TEST_ERR_STATUS_AV | TEST_ERR_STATUS_CE_SOME,
            PROC_ERR_STATUS_SERR_TFP) |
            ((uint64_t)PROC_ERR_STATUS_IERR_RENAME
             << PROC_ERR_STATUS_IERR_SHIFT),
        UINT64_C(0x9004),
        PROC_MISC_UNIT_INVALID,
        UINT64_C(0x9006),
        UINT64_C(0x9007),
        UINT64_C(0x9008),
    };
    cper_record_t *record = (cper_record_t *)buffer;

    TEST_ASSERT_EQUAL(
        CPER_SUCCESS,
        cper_generate(TEST_MAKE_INPUT(
            buffer,
            sizeof(buffer),
            error_records,
            CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT,
            CPER_TYPE_ARM_PROCESSOR,
            0x00,
            0x00)));
    TEST_ASSERT_EQUAL_UINT8(
        (1U << PROC_ERROR_INFO_TYPE_UARCH_BIT),
        record->arm_process_error_section.error_info.type);
}

void test_cper_gic_address_invalid_still_generates_record(void)
{
    uint8_t buffer[sizeof(cper_record_t)] = { 0 };
    uint64_t error_records[CPER_RAS_NODE_ERROR_REGISTERS_COUNT] = {
        UINT64_C(0x31),
        UINT64_C(0x32),
        TEST_MAKE_STATUS(TEST_ERR_STATUS_CE_SOME, 0x00),
        UINT64_C(0x34),
        UINT64_C(0x35),
        UINT64_C(0x36),
    };
    cper_record_t *record = (cper_record_t *)buffer;

    TEST_ASSERT_EQUAL(
        CPER_SUCCESS,
        cper_generate(TEST_MAKE_INPUT(
            buffer,
            sizeof(buffer),
            error_records,
            CPER_RAS_NODE_ERROR_REGISTERS_COUNT,
            CPER_TYPE_ARM_RAS_NODE,
            CPER_RAS_COMPONENT_TYPE_GIC_ERROR,
            0x00)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(
        cper_section_type_arm_system_ip,
        record->cper_header.section_desc[0].section_type,
        CPER_UUID_SIZE);
    TEST_ASSERT_EQUAL_UINT64(
        error_records[ARM_RAS_ERROR_REG_INDEX_ADDR],
        record->arm_node_section.error_syndrome.err_addr);
}

void test_cper_armcpu_restartable_flag_from_uet_ueo(void)
{
    struct restartable_case {
        uint8_t expected_type;
        uint64_t status;
        uint64_t misc0;
    };
    static const struct restartable_case test_cases[] = {
        { (1U << PROC_ERROR_INFO_TYPE_CACHE_BIT),
          TEST_MAKE_STATUS(
              TEST_ERR_STATUS_AV | TEST_ERR_STATUS_UE | TEST_ERR_STATUS_UET_UEO,
              PROC_ERR_STATUS_SERR_INTERNAL_MEM_DATA),
          PROC_MISC_UNIT_L1_DATA_CACHE },
        { (1U << PROC_ERROR_INFO_TYPE_TLB_BIT),
          TEST_MAKE_STATUS(
              TEST_ERR_STATUS_AV | TEST_ERR_STATUS_UE | TEST_ERR_STATUS_UET_UEO,
              PROC_ERR_STATUS_SERR_TLB_DATA),
          PROC_MISC_UNIT_L2_TLB },
        { (1U << PROC_ERROR_INFO_TYPE_BUS_BIT),
          TEST_MAKE_STATUS(
              TEST_ERR_STATUS_AV | TEST_ERR_STATUS_UE | TEST_ERR_STATUS_UET_UEO,
              PROC_ERR_STATUS_SERR_COMPLETER_ERROR_RESPONSE),
          UINT64_C(0) },
    };
    uint8_t buffer[sizeof(cper_record_t)] = { 0 };
    uint64_t error_records[CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT] = { 0 };
    cper_record_t *record = (cper_record_t *)buffer;
    size_t i;

    for (i = 0; i < (sizeof(test_cases) / sizeof(test_cases[0])); i++) {
        memset(buffer, 0, sizeof(buffer));
        memset(error_records, 0, sizeof(error_records));
        error_records[ARM_RAS_ERROR_REG_INDEX_STATUS] = test_cases[i].status;
        error_records[ARM_RAS_ERROR_REG_INDEX_MISC_0] = test_cases[i].misc0;

        TEST_ASSERT_EQUAL(
            CPER_SUCCESS,
            cper_generate(TEST_MAKE_INPUT(
                buffer,
                sizeof(buffer),
                error_records,
                CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT,
                CPER_TYPE_ARM_PROCESSOR,
                0x00,
                0x00)));
        TEST_ASSERT_EQUAL_UINT8(
            test_cases[i].expected_type,
            record->arm_process_error_section.error_info.type);

        if (test_cases[i].expected_type ==
            (1U << PROC_ERROR_INFO_TYPE_CACHE_BIT)) {
            TEST_ASSERT_TRUE(
                (record->arm_process_error_section.error_info
                     .arm_proc_error_info.cache.bits.validation_bits &
                 0x40U) != 0x00);
            TEST_ASSERT_EQUAL_UINT8(
                1U,
                record->arm_process_error_section.error_info.arm_proc_error_info
                    .cache.bits.restartable_pc);
        } else if (
            test_cases[i].expected_type ==
            (1U << PROC_ERROR_INFO_TYPE_TLB_BIT)) {
            TEST_ASSERT_TRUE(
                (record->arm_process_error_section.error_info
                     .arm_proc_error_info.tlb.bits.validation_bits &
                 0x40U) != 0x00);
            TEST_ASSERT_EQUAL_UINT8(
                1U,
                record->arm_process_error_section.error_info.arm_proc_error_info
                    .tlb.bits.restartable_pc);
        } else {
            TEST_ASSERT_TRUE(
                (record->arm_process_error_section.error_info
                     .arm_proc_error_info.bus.bits.validation_bits &
                 0x40U) != 0x00);
            TEST_ASSERT_EQUAL_UINT8(
                1U,
                record->arm_process_error_section.error_info.arm_proc_error_info
                    .bus.bits.restartable_pc);
        }
    }
}

void test_cper_armcpu_non_restartable_flag_for_uc_or_ueu(void)
{
    uint8_t buffer[sizeof(cper_record_t)] = { 0 };
    uint64_t error_records[CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT] = {
        UINT64_C(0x41),
        UINT64_C(0x42),
        TEST_MAKE_STATUS(
            TEST_ERR_STATUS_AV | TEST_ERR_STATUS_UE,
            PROC_ERR_STATUS_SERR_INTERNAL_MEM_DATA),
        UINT64_C(0x44),
        PROC_MISC_UNIT_L1_DATA_CACHE,
        UINT64_C(0x46),
        UINT64_C(0x47),
        UINT64_C(0x48),
    };
    cper_record_t *record = (cper_record_t *)buffer;

    TEST_ASSERT_EQUAL(
        CPER_SUCCESS,
        cper_generate(TEST_MAKE_INPUT(
            buffer,
            sizeof(buffer),
            error_records,
            CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT,
            CPER_TYPE_ARM_PROCESSOR,
            0x00,
            0x00)));
    TEST_ASSERT_TRUE(
        (record->arm_process_error_section.error_info.arm_proc_error_info.cache
             .bits.validation_bits &
         0x40U) != 0x00);
    TEST_ASSERT_EQUAL_UINT8(
        0x00,
        record->arm_process_error_section.error_info.arm_proc_error_info.cache
            .bits.restartable_pc);
}

void test_cper_armcpu_corrected_flag_from_ce(void)
{
    struct corrected_case {
        uint8_t expected_type;
        uint64_t status;
        uint64_t misc0;
    };
    static const struct corrected_case test_cases[] = {
        { (1U << PROC_ERROR_INFO_TYPE_CACHE_BIT),
          TEST_MAKE_STATUS(
              TEST_ERR_STATUS_AV | TEST_ERR_STATUS_CE_SOME,
              PROC_ERR_STATUS_SERR_INTERNAL_MEM_DATA),
          PROC_MISC_UNIT_L1_DATA_CACHE },
        { (1U << PROC_ERROR_INFO_TYPE_TLB_BIT),
          TEST_MAKE_STATUS(
              TEST_ERR_STATUS_AV | TEST_ERR_STATUS_CE_SOME,
              PROC_ERR_STATUS_SERR_TLB_DATA),
          PROC_MISC_UNIT_L2_TLB },
        { (1U << PROC_ERROR_INFO_TYPE_BUS_BIT),
          TEST_MAKE_STATUS(
              TEST_ERR_STATUS_AV | TEST_ERR_STATUS_CE_SOME,
              PROC_ERR_STATUS_SERR_COMPLETER_ERROR_RESPONSE),
          UINT64_C(0) },
    };
    uint8_t buffer[sizeof(cper_record_t)] = { 0 };
    uint64_t error_records[CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT] = { 0 };
    cper_record_t *record = (cper_record_t *)buffer;
    size_t i;

    for (i = 0; i < (sizeof(test_cases) / sizeof(test_cases[0])); i++) {
        memset(buffer, 0, sizeof(buffer));
        memset(error_records, 0, sizeof(error_records));
        error_records[ARM_RAS_ERROR_REG_INDEX_STATUS] = test_cases[i].status;
        error_records[ARM_RAS_ERROR_REG_INDEX_MISC_0] = test_cases[i].misc0;

        TEST_ASSERT_EQUAL(
            CPER_SUCCESS,
            cper_generate(TEST_MAKE_INPUT(
                buffer,
                sizeof(buffer),
                error_records,
                CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT,
                CPER_TYPE_ARM_PROCESSOR,
                0x00,
                0x00)));
        TEST_ASSERT_EQUAL_UINT8(
            test_cases[i].expected_type,
            record->arm_process_error_section.error_info.type);

        if (test_cases[i].expected_type ==
            (1U << PROC_ERROR_INFO_TYPE_CACHE_BIT)) {
            TEST_ASSERT_TRUE(
                (record->arm_process_error_section.error_info
                     .arm_proc_error_info.cache.bits.validation_bits &
                 0x10U) != 0x00);
            TEST_ASSERT_EQUAL_UINT8(
                1U,
                record->arm_process_error_section.error_info.arm_proc_error_info
                    .cache.bits.corrected);
        } else if (
            test_cases[i].expected_type ==
            (1U << PROC_ERROR_INFO_TYPE_TLB_BIT)) {
            TEST_ASSERT_TRUE(
                (record->arm_process_error_section.error_info
                     .arm_proc_error_info.tlb.bits.validation_bits &
                 0x10U) != 0x00);
            TEST_ASSERT_EQUAL_UINT8(
                1U,
                record->arm_process_error_section.error_info.arm_proc_error_info
                    .tlb.bits.corrected);
        } else {
            TEST_ASSERT_TRUE(
                (record->arm_process_error_section.error_info
                     .arm_proc_error_info.bus.bits.validation_bits &
                 0x10U) != 0x00);
            TEST_ASSERT_EQUAL_UINT8(
                1U,
                record->arm_process_error_section.error_info.arm_proc_error_info
                    .bus.bits.corrected);
        }
    }
}

void test_cper_armcpu_section_and_record_severity_match(void)
{
    uint8_t buffer[sizeof(cper_record_t)] = { 0 };
    uint64_t error_records[CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT] = {
        UINT64_C(0x51),
        UINT64_C(0x52),
        TEST_MAKE_STATUS(
            TEST_ERR_STATUS_DE, PROC_ERR_STATUS_SERR_INTERNAL_MEM_DATA),
        UINT64_C(0x54),
        PROC_MISC_UNIT_L1_DATA_CACHE,
        UINT64_C(0x56),
        UINT64_C(0x57),
        UINT64_C(0x58),
    };
    cper_record_t *record = (cper_record_t *)buffer;

    TEST_ASSERT_EQUAL(
        CPER_SUCCESS,
        cper_generate(TEST_MAKE_INPUT(
            buffer,
            sizeof(buffer),
            error_records,
            CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT,
            CPER_TYPE_ARM_PROCESSOR,
            0x00,
            0x00)));
    TEST_ASSERT_EQUAL_UINT32(
        CPER_ERROR_SEVERITY_RECOVERABLE,
        record->cper_header.record_header.error_severity);
    TEST_ASSERT_EQUAL_UINT32(
        record->cper_header.record_header.error_severity,
        record->cper_header.section_desc[0].section_severity);
}

void test_cper_header_ids_and_notify_type_are_populated(void)
{
    uint8_t buffer[sizeof(cper_record_t)] = { 0 };
    uint64_t error_records[CPER_RAS_NODE_ERROR_REGISTERS_COUNT] = { 0 };
    cper_record_t *record = (cper_record_t *)buffer;

    error_records[ARM_RAS_ERROR_REG_INDEX_STATUS] =
        TEST_MAKE_STATUS(TEST_ERR_STATUS_CE_SOME, 0x00);

    TEST_ASSERT_EQUAL(
        CPER_SUCCESS,
        cper_generate(TEST_MAKE_INPUT(
            buffer,
            sizeof(buffer),
            error_records,
            CPER_RAS_NODE_ERROR_REGISTERS_COUNT,
            CPER_TYPE_ARM_RAS_NODE,
            CPER_RAS_COMPONENT_TYPE_GIC_ERROR,
            0x00)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(
        cper_platform_id,
        record->cper_header.record_header.platform_id,
        CPER_UUID_SIZE);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(
        cper_partition_id,
        record->cper_header.record_header.partition_id,
        CPER_UUID_SIZE);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(
        cper_creator_id,
        record->cper_header.record_header.creator_id,
        CPER_UUID_SIZE);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(
        cper_notify_type_pei,
        record->cper_header.record_header.notify_type,
        CPER_UUID_SIZE);
}

void test_cper_gic_section_descriptor_fields(void)
{
    static const uint8_t zero_uuid[CPER_UUID_SIZE] = { 0 };
    static const uint8_t zero_fru_text[CPER_FRU_TEXT_SIZE] = { 0 };
    uint8_t buffer[sizeof(cper_record_t)] = { 0 };
    uint64_t error_records[CPER_RAS_NODE_ERROR_REGISTERS_COUNT] = { 0 };
    cper_record_t *record = (cper_record_t *)buffer;

    error_records[ARM_RAS_ERROR_REG_INDEX_STATUS] =
        TEST_MAKE_STATUS(TEST_ERR_STATUS_DE, 0x00);

    TEST_ASSERT_EQUAL(
        CPER_SUCCESS,
        cper_generate(TEST_MAKE_INPUT(
            buffer,
            sizeof(buffer),
            error_records,
            CPER_RAS_NODE_ERROR_REGISTERS_COUNT,
            CPER_TYPE_ARM_RAS_NODE,
            CPER_RAS_COMPONENT_TYPE_GIC_ERROR,
            0x00)));
    TEST_ASSERT_EQUAL_UINT16(
        CPER_REVISION, record->cper_header.section_desc[0].revision);
    TEST_ASSERT_EQUAL_UINT8(
        0x00, record->cper_header.section_desc[0].validation_bits);
    TEST_ASSERT_EQUAL_UINT8(0x00, record->cper_header.section_desc[0].reserved);
    TEST_ASSERT_EQUAL_UINT32(0x00, record->cper_header.section_desc[0].flags);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(
        zero_uuid, record->cper_header.section_desc[0].fru_id, CPER_UUID_SIZE);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(
        zero_fru_text,
        record->cper_header.section_desc[0].fru_text,
        CPER_FRU_TEXT_SIZE);
}

void test_cper_num_error_records_too_small_for_armcpu(void)
{
    uint8_t buffer[sizeof(cper_record_t)] = { 0 };
    uint64_t error_records[CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT] = { 0 };

    error_records[ARM_RAS_ERROR_REG_INDEX_STATUS] = TEST_MAKE_STATUS(
        TEST_ERR_STATUS_CE_SOME, PROC_ERR_STATUS_SERR_INTERNAL_MEM_DATA);

    TEST_ASSERT_EQUAL(
        CPER_ERR_INVAL,
        cper_generate(TEST_MAKE_INPUT(
            buffer,
            sizeof(buffer),
            error_records,
            CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT - 1,
            CPER_TYPE_ARM_PROCESSOR,
            0x00,
            0x00)));
}

void test_cper_num_error_records_too_small_for_gic(void)
{
    uint8_t buffer[sizeof(cper_record_t)] = { 0 };
    uint64_t error_records[CPER_RAS_NODE_ERROR_REGISTERS_COUNT] = { 0 };

    error_records[ARM_RAS_ERROR_REG_INDEX_STATUS] =
        TEST_MAKE_STATUS(TEST_ERR_STATUS_CE_SOME, 0x00);

    TEST_ASSERT_EQUAL(
        CPER_ERR_INVAL,
        cper_generate(TEST_MAKE_INPUT(
            buffer,
            sizeof(buffer),
            error_records,
            CPER_RAS_NODE_ERROR_REGISTERS_COUNT - 1,
            CPER_TYPE_ARM_RAS_NODE,
            CPER_RAS_COMPONENT_TYPE_GIC_ERROR,
            0x00)));
}

void test_cper_no_error_serr_returns_success_without_payload_change(void)
{
    uint8_t buffer[sizeof(cper_record_t)] = { 0 };
    uint64_t error_records[CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT] = {
        UINT64_C(0x71),
        UINT64_C(0x72),
        TEST_MAKE_STATUS(TEST_ERR_STATUS_AV, PROC_ERR_STATUS_SERR_NO_ERROR),
        UINT64_C(0x74),
        UINT64_C(0x00),
        UINT64_C(0x76),
        UINT64_C(0x77),
        UINT64_C(0x78),
    };
    cper_record_t *record = (cper_record_t *)buffer;

    TEST_ASSERT_EQUAL(
        CPER_SUCCESS,
        cper_generate(TEST_MAKE_INPUT(
            buffer,
            sizeof(buffer),
            error_records,
            CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT,
            CPER_TYPE_ARM_PROCESSOR,
            0x00,
            0x00)));
    TEST_ASSERT_EQUAL_UINT64(
        0x00,
        record->arm_process_error_section.error_info.arm_proc_error_info.raw);
}

void test_cper_record_id_increments(void)
{
    uint8_t buffer_first[sizeof(cper_record_t)] = { 0 };
    uint8_t buffer_second[sizeof(cper_record_t)] = { 0 };
    uint64_t error_records[CPER_RAS_NODE_ERROR_REGISTERS_COUNT] = { 0 };
    cper_record_t *record_first = (cper_record_t *)buffer_first;
    cper_record_t *record_second = (cper_record_t *)buffer_second;

    error_records[ARM_RAS_ERROR_REG_INDEX_STATUS] =
        TEST_MAKE_STATUS(TEST_ERR_STATUS_CE_SOME, 0x00);

    TEST_ASSERT_EQUAL(
        CPER_SUCCESS,
        cper_generate(TEST_MAKE_INPUT(
            buffer_first,
            sizeof(buffer_first),
            error_records,
            CPER_RAS_NODE_ERROR_REGISTERS_COUNT,
            CPER_TYPE_ARM_RAS_NODE,
            CPER_RAS_COMPONENT_TYPE_GIC_ERROR,
            0x00)));
    TEST_ASSERT_EQUAL(
        CPER_SUCCESS,
        cper_generate(TEST_MAKE_INPUT(
            buffer_second,
            sizeof(buffer_second),
            error_records,
            CPER_RAS_NODE_ERROR_REGISTERS_COUNT,
            CPER_TYPE_ARM_RAS_NODE,
            CPER_RAS_COMPONENT_TYPE_GIC_ERROR,
            0x00)));
    TEST_ASSERT_GREATER_THAN_UINT64(
        record_first->cper_header.record_header.record_id,
        record_second->cper_header.record_header.record_id);
}

int cper_test_main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_cper_buffer_is_null);
    RUN_TEST(test_cper_buffer_too_small_is_rejected);
    RUN_TEST(test_cper_error_records_is_null);
    RUN_TEST(test_cper_unsupported_type_is_rejected);
    RUN_TEST(test_cper_invalid_status_record_is_rejected);
    RUN_TEST(test_cper_gic_generation_success);
    RUN_TEST(test_cper_cmn_generation_uses_vendor_component_type);
    RUN_TEST(test_cper_gic_severity_mapping_matrix);
    RUN_TEST(test_cper_armcpu_cache_generation_success);
    RUN_TEST(test_cper_armcpu_tlb_generation_success);
    RUN_TEST(test_cper_armcpu_bus_generation_success);
    RUN_TEST(
        test_cper_armcpu_address_invalid_does_not_claim_physical_address_valid);
    RUN_TEST(test_cper_armcpu_uarch_generation_success);
    RUN_TEST(test_cper_gic_address_invalid_still_generates_record);
    RUN_TEST(test_cper_armcpu_restartable_flag_from_uet_ueo);
    RUN_TEST(test_cper_armcpu_non_restartable_flag_for_uc_or_ueu);
    RUN_TEST(test_cper_armcpu_corrected_flag_from_ce);
    RUN_TEST(test_cper_armcpu_section_and_record_severity_match);
    RUN_TEST(test_cper_header_ids_and_notify_type_are_populated);
    RUN_TEST(test_cper_gic_section_descriptor_fields);
    RUN_TEST(test_cper_num_error_records_too_small_for_armcpu);
    RUN_TEST(test_cper_num_error_records_too_small_for_gic);
    RUN_TEST(test_cper_no_error_serr_returns_success_without_payload_change);
    RUN_TEST(test_cper_record_id_increments);

    return UNITY_END();
}

int main(void)
{
    return cper_test_main();
}
