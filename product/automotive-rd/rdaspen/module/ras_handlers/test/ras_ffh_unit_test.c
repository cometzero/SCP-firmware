/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "ras_ffh.h"
#include "scp_unity.h"
#include "unity.h"

#include <fwk_macros.h>
#include <fwk_status.h>

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include UNIT_TEST_SRC

#define TEST_SECTION_LENGTH 16U

static cper_record_t test_record;
static struct acpi_generic_error_status test_status_block;

static void prepare_test_record(uint32_t severity)
{
    cper_section_descriptor_t *section_desc;
    uint8_t *section;

    memset(&test_record, 0, sizeof(test_record));
    memset(&test_status_block, 0xA5, sizeof(test_status_block));

    test_record.cper_header.record_header.section_count = 1U;
    test_record.cper_header.record_header.error_severity = severity;

    section_desc = &test_record.cper_header.section_desc[0];
    section_desc->section_offset = offsetof(cper_record_t, arm_node_section);
    section_desc->section_length = TEST_SECTION_LENGTH;
    section_desc->section_severity = severity;
    section_desc->revision = CPER_REVISION;
    section_desc->validation_bits = FWK_BIT(0) | FWK_BIT(1) | FWK_BIT(2);
    section_desc->flags = FWK_BIT(0);

    for (size_t idx = 0U; idx < CPER_UUID_SIZE; idx++) {
        section_desc->section_type[idx] = (uint8_t)(0x10U + idx);
        section_desc->fru_id[idx] = (uint8_t)(0x20U + idx);
    }

    for (size_t idx = 0U; idx < CPER_FRU_TEXT_SIZE; idx++) {
        section_desc->fru_text[idx] = (uint8_t)(0x30U + idx);
    }

    section = ((uint8_t *)&test_record) + section_desc->section_offset;
    for (size_t idx = 0U; idx < TEST_SECTION_LENGTH; idx++) {
        section[idx] = (uint8_t)(0x40U + idx);
    }
}

void setUp(void)
{
}

void tearDown(void)
{
}

void test_cper_estatus_rejects_invalid_parameters(void)
{
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        cper_estatus_generate(NULL, sizeof(test_record), &test_status_block));
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        cper_estatus_generate(&test_record, sizeof(test_record), NULL));
}

void test_cper_estatus_rejects_oversized_payload(void)
{
    cper_section_descriptor_t *section_desc;
    size_t record_size;

    prepare_test_record(CPER_ERROR_SEVERITY_CORRECTED);
    section_desc = &test_record.cper_header.section_desc[0];
    section_desc->section_length = sizeof(test_status_block.payload) + 1U;
    record_size = section_desc->section_offset + section_desc->section_length;

    TEST_ASSERT_EQUAL(
        FWK_E_SIZE,
        cper_estatus_generate(&test_record, record_size, &test_status_block));
}

void test_cper_estatus_rejects_invalid_section_bounds(void)
{
    prepare_test_record(CPER_ERROR_SEVERITY_CORRECTED);
    test_record.cper_header.section_desc[0].section_offset =
        sizeof(test_record) + 1U;

    TEST_ASSERT_EQUAL(
        FWK_E_DATA,
        cper_estatus_generate(
            &test_record, sizeof(test_record), &test_status_block));
}

void test_cper_estatus_generates_revision_3_corrected_entry(void)
{
    struct acpi_generic_error_status *estatus = &test_status_block;
    struct acpi_generic_error_data_entry *gdata;
    const cper_section_descriptor_t *section_desc;
    uint8_t *payload;
    const uint8_t *source_payload;

    prepare_test_record(CPER_ERROR_SEVERITY_CORRECTED);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        cper_estatus_generate(
            &test_record, sizeof(test_record), &test_status_block));

    gdata = &estatus->data_entry;
    payload = estatus->payload;
    section_desc = &test_record.cper_header.section_desc[0];
    source_payload =
        ((const uint8_t *)&test_record) + section_desc->section_offset;

    TEST_ASSERT_EQUAL_UINT32(
        ESTATUS_BLOCK_STATUS_ENTRY_COUNT | ESTATUS_BLOCK_STATUS_CORRECTABLE,
        estatus->block_status);
    TEST_ASSERT_EQUAL_UINT32(0U, estatus->raw_data_offset);
    TEST_ASSERT_EQUAL_UINT32(0U, estatus->raw_data_length);
    TEST_ASSERT_EQUAL_UINT32(
        sizeof(*gdata) + TEST_SECTION_LENGTH, estatus->data_length);
    TEST_ASSERT_EQUAL_UINT32(
        CPER_ERROR_SEVERITY_CORRECTED, estatus->error_severity);

    TEST_ASSERT_EQUAL_UINT16(ACPI_GENERIC_ERROR_DATA_REVISION, gdata->revision);
    TEST_ASSERT_EQUAL_UINT8(FWK_BIT(0) | FWK_BIT(1), gdata->validation_bits);
    TEST_ASSERT_EQUAL_UINT64(0U, gdata->timestamp);
    TEST_ASSERT_EQUAL_UINT32(TEST_SECTION_LENGTH, gdata->error_data_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(
        section_desc->section_type, gdata->section_type, CPER_UUID_SIZE);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(source_payload, payload, TEST_SECTION_LENGTH);
}

void test_cper_estatus_marks_fatal_entry_uncorrectable(void)
{
    struct acpi_generic_error_status *estatus = &test_status_block;

    prepare_test_record(CPER_ERROR_SEVERITY_FATAL);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        cper_estatus_generate(
            &test_record, sizeof(test_record), &test_status_block));

    TEST_ASSERT_EQUAL_UINT32(
        ESTATUS_BLOCK_STATUS_ENTRY_COUNT | ESTATUS_BLOCK_STATUS_UNCORRECTABLE,
        estatus->block_status);
}

void test_cper_to_estatus_rejects_invalid_signature(void)
{
    cper_record_header_t header = { 0 };

    TEST_ASSERT_EQUAL(
        FWK_E_DATA,
        cper_to_estatus(
            (const cper_record_t *)&header,
            sizeof(header),
            &test_status_block));
}

void test_cper_to_estatus_rejects_truncated_cper(void)
{
    cper_record_header_t header = {
        .signature = CPER_HEADER_SIGNATURE_START,
    };

    TEST_ASSERT_EQUAL(
        FWK_E_SIZE,
        cper_to_estatus(
            (const cper_record_t *)&header,
            sizeof(header.signature),
            &test_status_block));
}

void test_cper_to_estatus_rejects_invalid_end_signature(void)
{
    cper_record_header_t header = { 0 };

    header.signature = CPER_HEADER_SIGNATURE_START;
    header.signature_end = 0U;

    TEST_ASSERT_EQUAL(
        FWK_E_DATA,
        cper_to_estatus(
            (const cper_record_t *)&header,
            sizeof(header),
            &test_status_block));
}

int ras_ffh_test_main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_cper_estatus_rejects_invalid_parameters);
    RUN_TEST(test_cper_estatus_rejects_oversized_payload);
    RUN_TEST(test_cper_estatus_rejects_invalid_section_bounds);
    RUN_TEST(test_cper_estatus_generates_revision_3_corrected_entry);
    RUN_TEST(test_cper_estatus_marks_fatal_entry_uncorrectable);
    RUN_TEST(test_cper_to_estatus_rejects_invalid_signature);
    RUN_TEST(test_cper_to_estatus_rejects_truncated_cper);
    RUN_TEST(test_cper_to_estatus_rejects_invalid_end_signature);

    return UNITY_END();
}

#if !defined(TEST_ON_TARGET)
int main(void)
{
    return ras_ffh_test_main();
}
#endif
