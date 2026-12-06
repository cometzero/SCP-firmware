/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "scp_unity.h"
#include "unity.h"

#include <Mockfwk_mm.h>
#include <Mockfwk_module.h>
#include <telemetry.h>

#include <mod_telemetry.h>

#include <fwk_align.h>

#include UNIT_TEST_SRC

static struct telemetry_shmti_context test_shmti_ctx;
static struct mod_telemetry_shmti_info test_shmti_info;
static uint8_t test_bitmap[32];
static alignas(uint64_t) uint8_t mem[1024];

void setUp()
{
    memset(&test_shmti_info, 0, sizeof(test_shmti_info));
    memset(test_bitmap, 0, sizeof(test_bitmap));
    memset(mem, 0, sizeof(mem));
    test_shmti_info.shmti_id = 0;
    test_shmti_info.start_addr = (uintptr_t)mem;
    test_shmti_info.length = 1024;

    test_shmti_ctx.shmti_created = false;
    test_shmti_ctx.allocation_map = test_bitmap;
    test_shmti_ctx.bitmap_len = sizeof(test_bitmap) * 8;
    test_shmti_ctx.shmti_info = &test_shmti_info;
}

void tearDown()
{
}

void test_shmti_bitmap_check_for_free_success(void)
{
    uint32_t bit_start = 0;
    size_t required_bits = 8;
    uint32_t bitmap_len = sizeof(test_bitmap) * 8;

    /* Ensure first 8 bits are free */
    int status = shmti_bitmap_check_for_free(
        test_bitmap,
        required_bits,
        sizeof(test_bitmap) * 8,
        0,
        bitmap_len,
        &bit_start);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(0, bit_start);
}

void test_shmti_bitmap_check_for_free_no_space(void)
{
    uint32_t bit_start = 0;
    size_t required_bits = 8;
    uint32_t bitmap_len = sizeof(test_bitmap) * 8;

    /* Mark all bits as used */
    memset(test_bitmap, 0xFF, sizeof(test_bitmap));
    int status = shmti_bitmap_check_for_free(
        test_bitmap,
        required_bits,
        sizeof(test_bitmap) * 8,
        0,
        bitmap_len,
        &bit_start);

    TEST_ASSERT_EQUAL(FWK_E_NOMEM, status);
}

void test_shmti_bitmap_check_for_free_middle_space(void)
{
    uint32_t bit_start = 0;
    size_t required_bits = 8;
    uint32_t bitmap_len = sizeof(test_bitmap) * 8;

    /* Mark first and last 8 bits as used */
    test_bitmap[0] = 0xFF;
    test_bitmap[15] = 0xFF;

    int status = shmti_bitmap_check_for_free(
        test_bitmap,
        required_bits,
        sizeof(test_bitmap) * 8,
        0,
        bitmap_len,
        &bit_start);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(8, bit_start);
}

void test_shmti_bitmap_check_for_free_restricted_search(void)
{
    uint32_t search_bit_start = 16, search_bit_end = 24;
    uint32_t allocated_region_start_bit;
    size_t required_bits = 4;

    /* Ensure range 16-24 is free */
    int status = shmti_bitmap_check_for_free(
        test_bitmap,
        required_bits,
        sizeof(test_bitmap) * 8,
        search_bit_start,
        search_bit_end,
        &allocated_region_start_bit);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(16, allocated_region_start_bit);
}

void test_shmti_bitmap_check_for_free_restricted_no_space(void)
{
    uint32_t search_bit_start = 16, search_bit_end = 20;
    uint32_t allocated_region_start_bit;
    size_t required_bits = 8;

    /* Search should fail if restricted range is too small */
    int status = shmti_bitmap_check_for_free(
        test_bitmap,
        required_bits,
        sizeof(test_bitmap) * 8,
        search_bit_start,
        search_bit_end,
        &allocated_region_start_bit);

    TEST_ASSERT_EQUAL(FWK_E_NOMEM, status);
}

/* Test: Invalid parameters return FWK_E_PARAM */
void test_shmti_bitmap_check_for_free_invalid_params(void)
{
    uint32_t bit_start = 0;

    /* Null bitmap */
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        shmti_bitmap_check_for_free(
            NULL, 8, sizeof(test_bitmap) * 8, 0, 16, &bit_start));

    /* Null start bit pointer */
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        shmti_bitmap_check_for_free(
            test_bitmap, 8, sizeof(test_bitmap) * 8, 0, 16, NULL));

    /* invalid range for search range. */
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        shmti_bitmap_check_for_free(
            test_bitmap, 8, sizeof(test_bitmap) * 8, 8, 7, &bit_start));

    /* Required bits exceed bitmap size */
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        shmti_bitmap_check_for_free(
            test_bitmap, 2000, sizeof(test_bitmap) * 8, 0, 16, &bit_start));
}

void run_shmti_bitmap_check_for_free_tests(void)
{
    RUN_TEST(test_shmti_bitmap_check_for_free_success);
    RUN_TEST(test_shmti_bitmap_check_for_free_no_space);
    RUN_TEST(test_shmti_bitmap_check_for_free_middle_space);
    RUN_TEST(test_shmti_bitmap_check_for_free_restricted_search);
    RUN_TEST(test_shmti_bitmap_check_for_free_restricted_no_space);
    RUN_TEST(test_shmti_bitmap_check_for_free_invalid_params);
}

void test_shmti_bitmap_mark_used_single_bit(void)
{
    shmti_bitmap_mark_used(test_bitmap, 10, 10, sizeof(test_bitmap) * 8);
    /* Bit 10 -> 0x00000100 */
    TEST_ASSERT_EQUAL_UINT8(0x04, test_bitmap[1]);
    test_bitmap[1] = 0x0;
}

void test_shmti_bitmap_mark_used_same_byte(void)
{
    shmti_bitmap_mark_used(test_bitmap, 3, 6, sizeof(test_bitmap) * 8);
    /* Bits 3-6 -> 01111000 */
    TEST_ASSERT_EQUAL_UINT8(0x78, test_bitmap[0]);
    test_bitmap[0] = 0x0;
}

void test_shmti_bitmap_mark_used_multiple_bytes(void)
{
    shmti_bitmap_mark_used(test_bitmap, 5, 11, sizeof(test_bitmap) * 8);
    /* Bits 5-7 -> 11100000 */
    TEST_ASSERT_EQUAL_UINT8(0xE0, test_bitmap[0]);
    /* Bits 8-11 -> 00001111 */
    TEST_ASSERT_EQUAL_UINT8(0x0F, test_bitmap[1]);
}

void test_shmti_bitmap_mark_used_full_byte(void)
{
    shmti_bitmap_mark_used(test_bitmap, 8, 15, sizeof(test_bitmap) * 8);
    /* Bits 8-15 -> 11111111 */
    TEST_ASSERT_EQUAL_UINT8(0xFF, test_bitmap[1]);
}

void test_shmti_bitmap_mark_used_boundary(void)
{
    shmti_bitmap_mark_used(test_bitmap, 120, 127, sizeof(test_bitmap) * 8);
    /* Last byte fully set */
    TEST_ASSERT_EQUAL_UINT8(0xFF, test_bitmap[15]);
}

void test_shmti_bitmap_mark_used_null_bitmap(void)
{
    size_t i;
    shmti_bitmap_mark_used(NULL, 5, 10, sizeof(test_bitmap) * 8);
    /* Expect no changes */
    for (i = 0; i < sizeof(test_bitmap); i++) {
        TEST_ASSERT_EQUAL_UINT8(0x00, test_bitmap[i]);
    }
}

void test_shmti_bitmap_mark_used_invalid_range(void)
{
    size_t i;
    shmti_bitmap_mark_used(test_bitmap, 10, 5, sizeof(test_bitmap) * 8);
    /* Expect no changes */
    for (i = 0; i < sizeof(test_bitmap); i++) {
        TEST_ASSERT_EQUAL_UINT8(0x00, test_bitmap[i]);
    }
}

void test_shmti_bitmap_mark_used_out_of_bounds(void)
{
    size_t i;
    shmti_bitmap_mark_used(test_bitmap, 120, 1300, sizeof(test_bitmap) * 8);
    /* Expect no changes */
    for (i = 0; i < sizeof(test_bitmap); i++) {
        TEST_ASSERT_EQUAL_UINT8(0x00, test_bitmap[i]);
    }
}

void test_shmti_bitmap_mark_free_single_bit(void)
{
    test_bitmap[1] = 0xFF;
    shmti_bitmap_mark_free(test_bitmap, 10, 10, sizeof(test_bitmap) * 8);
    /* Bit 10 -> 0x00000100 cleared */
    TEST_ASSERT_EQUAL_UINT8(0xFB, test_bitmap[1]);
}

void test_shmti_bitmap_mark_free_same_byte(void)
{
    test_bitmap[0] = 0xFF;
    shmti_bitmap_mark_free(test_bitmap, 3, 6, sizeof(test_bitmap) * 8);
    /* Bits 3-6 -> 01111000 cleared */
    TEST_ASSERT_EQUAL_UINT8(0x87, test_bitmap[0]);
}

void test_shmti_bitmap_mark_free_multiple_bytes(void)
{
    test_bitmap[0] = test_bitmap[1] = 0xFF;
    shmti_bitmap_mark_free(test_bitmap, 5, 11, sizeof(test_bitmap) * 8);
    /* Bits 5-7 cleared */
    TEST_ASSERT_EQUAL_UINT8(0x1F, test_bitmap[0]);
    /* Bits 8-11 cleared */
    TEST_ASSERT_EQUAL_UINT8(0xF0, test_bitmap[1]);
}

void test_shmti_bitmap_mark_free_full_byte(void)
{
    shmti_bitmap_mark_free(test_bitmap, 8, 15, sizeof(test_bitmap) * 8);
    /* Entire byte cleared */
    TEST_ASSERT_EQUAL_UINT8(0x00, test_bitmap[1]);
}

void test_shmti_bitmap_mark_free_boundary(void)
{
    shmti_bitmap_mark_free(test_bitmap, 120, 127, sizeof(test_bitmap) * 8);
    /* Last byte cleared */
    TEST_ASSERT_EQUAL_UINT8(0x00, test_bitmap[15]);
}

void test_shmti_bitmap_mark_free_null_bitmap(void)
{
    size_t i;
    memset(test_bitmap, 0xFF, sizeof(test_bitmap));
    shmti_bitmap_mark_free(NULL, 5, 10, sizeof(test_bitmap) * 8);
    for (i = 0; i < sizeof(test_bitmap); i++) {
        TEST_ASSERT_EQUAL_UINT8(0xFF, test_bitmap[i]);
    }
}

void test_shmti_bitmap_mark_free_invalid_range(void)
{
    size_t i;
    memset(test_bitmap, 0xFF, sizeof(test_bitmap));
    shmti_bitmap_mark_free(test_bitmap, 10, 5, sizeof(test_bitmap) * 8);
    /* Expect no changes */
    for (i = 0; i < sizeof(test_bitmap); i++) {
        TEST_ASSERT_EQUAL_UINT8(0xFF, test_bitmap[i]);
    }
}

void test_shmti_bitmap_mark_free_out_of_bounds(void)
{
    size_t i;
    memset(test_bitmap, 0xFF, sizeof(test_bitmap));
    shmti_bitmap_mark_free(test_bitmap, 120, 1300, sizeof(test_bitmap) * 8);
    /* Expect no changes */
    for (i = 0; i < sizeof(test_bitmap); i++) {
        TEST_ASSERT_EQUAL_UINT8(0xFF, test_bitmap[i]);
    }
}

void run_shmti_bitmap_mark_free_tests(void)
{
    RUN_TEST(test_shmti_bitmap_mark_free_single_bit);
    RUN_TEST(test_shmti_bitmap_mark_free_same_byte);
    RUN_TEST(test_shmti_bitmap_mark_free_multiple_bytes);
    RUN_TEST(test_shmti_bitmap_mark_free_full_byte);
    RUN_TEST(test_shmti_bitmap_mark_free_boundary);
    RUN_TEST(test_shmti_bitmap_mark_free_null_bitmap);
    RUN_TEST(test_shmti_bitmap_mark_free_invalid_range);
    RUN_TEST(test_shmti_bitmap_mark_free_out_of_bounds);
}

void run_shmti_bitmap_mark_used_tests(void)
{
    RUN_TEST(test_shmti_bitmap_mark_used_single_bit);
    RUN_TEST(test_shmti_bitmap_mark_used_same_byte);
    RUN_TEST(test_shmti_bitmap_mark_used_multiple_bytes);
    RUN_TEST(test_shmti_bitmap_mark_used_full_byte);
    RUN_TEST(test_shmti_bitmap_mark_used_boundary);
    RUN_TEST(test_shmti_bitmap_mark_used_null_bitmap);
    RUN_TEST(test_shmti_bitmap_mark_used_invalid_range);
    RUN_TEST(test_shmti_bitmap_mark_used_out_of_bounds);
}

void test_shmti_init_bitmap_success(void)
{
    size_t test_mem_size = 1024;
    uint8_t *test_alloced_bitmap = NULL;
    uint32_t test_alloced_bitmap_len = 0;

    memset(test_bitmap, 0, sizeof(test_bitmap));
    fwk_mm_alloc_ExpectAnyArgsAndReturn(test_bitmap);

    int status = shmti_init_bitmap(
        &test_alloced_bitmap, test_mem_size, &test_alloced_bitmap_len);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(test_mem_size / 8, test_alloced_bitmap_len);
    TEST_ASSERT_NOT_NULL(test_alloced_bitmap);
}

void test_shmti_init_bitmap_null_bitmap(void)
{
    size_t test_mem_size = 1024;
    uint32_t test_alloced_bitmap_len = 0;

    int status =
        shmti_init_bitmap(NULL, test_mem_size, &test_alloced_bitmap_len);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_shmti_init_bitmap_null_bitmap_len(void)
{
    size_t test_mem_size = 1024;
    uint8_t *test_alloced_bitmap = NULL;

    int status = shmti_init_bitmap(&test_alloced_bitmap, test_mem_size, NULL);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_shmti_init_bitmap_zero_mem_size(void)
{
    uint8_t *test_alloced_bitmap = test_bitmap;
    uint32_t test_alloced_bitmap_len = 0;
    int status =
        shmti_init_bitmap(&test_alloced_bitmap, 0, &test_alloced_bitmap_len);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_shmti_init_bitmap_allocation_failure(void)
{
    size_t test_mem_size = 1024;
    uint8_t *test_alloced_bitmap = NULL;
    uint32_t test_alloced_bitmap_len = 0;

    fwk_mm_alloc_ExpectAnyArgsAndReturn(NULL);

    int status = shmti_init_bitmap(
        &test_alloced_bitmap, test_mem_size, &test_alloced_bitmap_len);

    TEST_ASSERT_EQUAL(FWK_E_NOMEM, status);
    TEST_ASSERT_NULL(test_alloced_bitmap);
}

/* Test that bitmap initialization clears only the allocated bitmap bytes. */
void test_shmti_init_bitmap_zero_initialized(void)
{
    uint8_t guard_bytes = 8;
    uint8_t *test_alloced_bitmap = NULL;
    uint32_t test_alloced_bitmap_len = 0;
    size_t test_mem_size = 1028;

    /* Fill with non-zero values */
    memset(test_bitmap, 0xFF, sizeof(test_bitmap));
    fwk_mm_alloc_ExpectAnyArgsAndReturn(test_bitmap + guard_bytes);

    int status = shmti_init_bitmap(
        &test_alloced_bitmap, test_mem_size, &test_alloced_bitmap_len);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(
        BITMAP_GET_MIN_BITS_FOR_SIZE(test_mem_size), test_alloced_bitmap_len);
    TEST_ASSERT_NOT_NULL(test_bitmap);
    TEST_ASSERT_EQUAL_PTR(test_alloced_bitmap, test_bitmap + guard_bytes);

    /* Ensure all bytes are zero */
    for (size_t i = 0;
         i < BITMAP_GET_MIN_BYTES_FOR_BIT_LEN(test_alloced_bitmap_len);
         i++) {
        TEST_ASSERT_EQUAL_UINT8(0x00, test_alloced_bitmap[i]);
    }

    /* Ensure the guard bytes on both sides remain unchanged. */
    for (size_t i = 0; i < guard_bytes; i++) {
        TEST_ASSERT_EQUAL_UINT8(0xFF, test_bitmap[i]);
        TEST_ASSERT_EQUAL_UINT8(
            0xFF,
            test_bitmap
                [guard_bytes +
                 BITMAP_GET_MIN_BYTES_FOR_BIT_LEN(test_alloced_bitmap_len) +
                 i]);
    }
}

void run_shmti_init_bitmap_tests(void)
{
    RUN_TEST(test_shmti_init_bitmap_success);
    RUN_TEST(test_shmti_init_bitmap_null_bitmap);
    RUN_TEST(test_shmti_init_bitmap_null_bitmap_len);
    RUN_TEST(test_shmti_init_bitmap_zero_mem_size);
    RUN_TEST(test_shmti_init_bitmap_allocation_failure);
    RUN_TEST(test_shmti_init_bitmap_zero_initialized);
}

void test_shmti_create_success(void)
{
    int status;
    memset(test_bitmap, 0, sizeof(test_bitmap));
    fwk_mm_alloc_ExpectAnyArgsAndReturn(test_bitmap);
    uint32_t expected_bit_map_sz = BITMAP_GET_MIN_BYTES_FOR_BIT_LEN(
        BITMAP_GET_MIN_BITS_FOR_SIZE(test_shmti_info.length));
    uintptr_t expected_end_seq_addr =
        (uintptr_t)(mem + test_shmti_info.length - SHMTI_EPILOGUE_SIZE);
    uint32_t *start_signature = (uint32_t *)test_shmti_info.start_addr;
    uint32_t *start_sequence =
        (uint32_t *)(test_shmti_info.start_addr + SHMTI_SIGNATURE_SIZE);
    uint32_t *end_sequence = (uint32_t *)expected_end_seq_addr;
    uint32_t *end_signature =
        (uint32_t *)(expected_end_seq_addr + SHMTI_MATCH_SEQUENCE_SIZE);
    /* First two bits for prologue: 00000011*/
    uint32_t expected_start_of_allocation_map_for_prologue = 0x3;
    /* Last one bit for Epilogue: 10000000*/
    uint32_t expected_end_of_allocation_map_for_epilogue = 0x80;

    status = shmti_create(&test_shmti_ctx);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_TRUE(test_shmti_ctx.shmti_created);
    TEST_ASSERT_EQUAL(
        test_shmti_ctx.bitmap_len,
        BITMAP_GET_MIN_BITS_FOR_SIZE(test_shmti_info.length));
    TEST_ASSERT_EQUAL(expected_end_seq_addr, test_shmti_ctx.end_seq_addr);
    TEST_ASSERT_EQUAL_HEX32(SHMTI_START_SIGNATURE, *start_signature);
    TEST_ASSERT_EQUAL_UINT32(SHMTI_MATCH_SEQUENCE_DEFAULT, *start_sequence);
    TEST_ASSERT_EQUAL_UINT32(SHMTI_MATCH_SEQUENCE_DEFAULT, *end_sequence);
    TEST_ASSERT_EQUAL_HEX32(SHMTI_END_SIGNATURE, *end_signature);
    /* Check if Prologue has been updated. */
    TEST_ASSERT_EQUAL_HEX8(
        expected_start_of_allocation_map_for_prologue,
        test_shmti_ctx.allocation_map[0]);
    /* Check if Epilogue has been updated. */
    TEST_ASSERT_EQUAL_HEX8(
        expected_end_of_allocation_map_for_epilogue,
        test_shmti_ctx.allocation_map[expected_bit_map_sz - 1]);
    /* Check if everything else remains available. */
    TEST_ASSERT_EACH_EQUAL_HEX8(
        0x0, &test_shmti_ctx.allocation_map[1], expected_bit_map_sz - 2);
}

void test_shmti_create_null_context(void)
{
    int status = shmti_create(NULL);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_shmti_create_null_shmti_info(void)
{
    test_shmti_ctx.shmti_info = NULL;
    int status = shmti_create(&test_shmti_ctx);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_shmti_create_unaligned_start_addr(void)
{
    test_shmti_info.start_addr = (uintptr_t)(mem + 1);

    int status = shmti_create(&test_shmti_ctx);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_FALSE(test_shmti_ctx.shmti_created);
}

void test_shmti_create_unaligned_length(void)
{
    test_shmti_info.length = 1025;

    int status = shmti_create(&test_shmti_ctx);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_FALSE(test_shmti_ctx.shmti_created);
}

void test_shmti_create_too_small(void)
{
    test_shmti_info.length =
        SHMTI_PROLOGUE_SIZE + SHMTI_EPILOGUE_SIZE - QWORD_SIZE;

    int status = shmti_create(&test_shmti_ctx);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_FALSE(test_shmti_ctx.shmti_created);
}

void test_shmti_create_allocation_failure(void)
{
    fwk_mm_alloc_ExpectAnyArgsAndReturn(NULL);

    int status = shmti_create(&test_shmti_ctx);

    TEST_ASSERT_EQUAL(FWK_E_NOMEM, status);
    TEST_ASSERT_FALSE(test_shmti_ctx.shmti_created);
}

void test_shmti_create_bitmap_initialization(void)
{
    memset(test_bitmap, 0, sizeof(test_bitmap));
    fwk_mm_alloc_ExpectAnyArgsAndReturn(test_bitmap);

    int status = shmti_create(&test_shmti_ctx);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(128, test_shmti_ctx.bitmap_len);
}

void test_shmti_create_header_metadata_written(void)
{
    uint32_t *header_metadata =
        (uint32_t *)(test_shmti_info.start_addr + SHMTI_HEADER_METADATA_OFFSET);

    memset(test_bitmap, 0, sizeof(test_bitmap));
    fwk_mm_alloc_ExpectAnyArgsAndReturn(test_bitmap);
    int status = shmti_create(&test_shmti_ctx);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(0U, header_metadata[0]);
    TEST_ASSERT_EQUAL_UINT32(0U, header_metadata[1]);
}

void test_shmti_create_reserved_memory_marked_used(void)
{
    memset(test_bitmap, 0, sizeof(test_bitmap));
    fwk_mm_alloc_ExpectAnyArgsAndReturn(test_bitmap);

    int status = shmti_create(&test_shmti_ctx);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_NOT_EQUAL(0, test_shmti_ctx.allocation_map[0]);
}

void run_shmti_create_tests(void)
{
    RUN_TEST(test_shmti_create_success);
    RUN_TEST(test_shmti_create_null_context);
    RUN_TEST(test_shmti_create_null_shmti_info);
    RUN_TEST(test_shmti_create_unaligned_start_addr);
    RUN_TEST(test_shmti_create_unaligned_length);
    RUN_TEST(test_shmti_create_too_small);
    RUN_TEST(test_shmti_create_allocation_failure);
    RUN_TEST(test_shmti_create_bitmap_initialization);
    RUN_TEST(test_shmti_create_header_metadata_written);
    RUN_TEST(test_shmti_create_reserved_memory_marked_used);
}

void test_shmti_alloc_pool_success(void)
{
    uint32_t arg_offset;
    uint32_t *payload_qwords =
        (uint32_t *)(test_shmti_info.start_addr + SHMTI_HEADER_METADATA_OFFSET);

    fwk_mm_alloc_ExpectAnyArgsAndReturn(test_bitmap);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, shmti_create(&test_shmti_ctx));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, shmti_alloc_pool(&test_shmti_ctx, 24U, &arg_offset));
    TEST_ASSERT_EQUAL_UINT32(SHMTI_PROLOGUE_SIZE, arg_offset);
    TEST_ASSERT_EQUAL_UINT32(3U, *payload_qwords);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, shmti_alloc_pool(&test_shmti_ctx, 24U, &arg_offset));
    TEST_ASSERT_EQUAL_UINT32(SHMTI_PROLOGUE_SIZE + 24U, arg_offset);
    TEST_ASSERT_EQUAL_UINT32(6U, *payload_qwords);
}

void test_shmti_alloc_pool_null_offset_arg_failure(void)
{
    TEST_ASSERT_EQUAL(FWK_E_PARAM, shmti_alloc_pool(&test_shmti_ctx, 16, NULL));
}

void test_shmti_alloc_pool_non_initialised_shmti_failure(void)
{
    uint32_t arg_offset;
    memset(&test_shmti_ctx, 0, sizeof(struct telemetry_shmti_context));
    memset(&test_shmti_info, 0, sizeof(struct mod_telemetry_shmti_info));
    test_shmti_ctx.shmti_created = false;
    TEST_ASSERT_EQUAL(
        FWK_E_STATE, shmti_alloc_pool(&test_shmti_ctx, 16, &arg_offset));
}

void test_shmti_alloc_pool_no_space_returns_enomem_failure(void)
{
    uint32_t arg_offset;
    memset(&test_shmti_ctx, 0, sizeof(struct telemetry_shmti_context));
    memset(&test_shmti_info, 0, sizeof(struct mod_telemetry_shmti_info));
    test_shmti_info.shmti_id = 1;
    test_shmti_info.length = 1024;
    test_shmti_info.start_addr = (uintptr_t)mem;
    test_shmti_ctx.shmti_info = &test_shmti_info;
    test_shmti_ctx.shmti_created = true;
    test_shmti_ctx.bitmap_len = 1024 / 8;
    test_shmti_ctx.allocation_map = test_bitmap;
    memset(test_bitmap, UINT32_C(0xFF), sizeof(test_bitmap));

    TEST_ASSERT_EQUAL(
        FWK_E_NOMEM, shmti_alloc_pool(&test_shmti_ctx, 16, &arg_offset));

    test_bitmap[15] = 0xF;
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, shmti_alloc_pool(&test_shmti_ctx, 16, &arg_offset));
}

void run_shmti_alloc_tests(void)
{
    RUN_TEST(test_shmti_alloc_pool_success);
    RUN_TEST(test_shmti_alloc_pool_null_offset_arg_failure);
    RUN_TEST(test_shmti_alloc_pool_non_initialised_shmti_failure);
    RUN_TEST(test_shmti_alloc_pool_no_space_returns_enomem_failure);
}

/*
 * Verify freeing payload allocations clears the allocation state, updates the
 * payload size reported in Header-Metadata0.
 */
void test_shmti_free_pool_success(void)
{
    uint32_t arg_offset;
    uint32_t first_offset;
    uint32_t *start_sequence;
    uint32_t *end_sequence;
    uint32_t *header_metadata1 =
        (uint32_t *)(test_shmti_info.start_addr + SHMTI_HEADER_METADATA_OFFSET +
                     sizeof(uint32_t));
    uint32_t *payload_qwords =
        (uint32_t *)(test_shmti_info.start_addr + SHMTI_HEADER_METADATA_OFFSET);

    fwk_mm_alloc_ExpectAnyArgsAndReturn(test_bitmap);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, shmti_create(&test_shmti_ctx));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, shmti_alloc_pool(&test_shmti_ctx, 24U, &first_offset));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, shmti_alloc_pool(&test_shmti_ctx, 24U, &arg_offset));
    *(uint32_t *)(test_shmti_info.start_addr + first_offset) =
        METADATA_DATA_LINE_USES_LINE_TIMESTAMP;
    *(uint32_t *)(test_shmti_info.start_addr + arg_offset) =
        METADATA_DATA_LINE_USES_LINE_TIMESTAMP;
    *header_metadata1 = 0xA5A5A5A5U;
    start_sequence =
        (uint32_t *)SHMTI_START_MATCH_SEQUENCE_ADDR(test_shmti_info.start_addr);
    end_sequence = (uint32_t *)test_shmti_ctx.end_seq_addr;
    TEST_ASSERT_EQUAL_UINT32(6U, *payload_qwords);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, shmti_free_pool(&test_shmti_ctx, 24U, arg_offset));
    TEST_ASSERT_EQUAL_UINT32(3U, *payload_qwords);
    TEST_ASSERT_EQUAL_UINT32(0U, *header_metadata1);
    TEST_ASSERT_EQUAL_UINT32(4U, *start_sequence);
    TEST_ASSERT_EQUAL_UINT32(*start_sequence, *end_sequence);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, shmti_free_pool(&test_shmti_ctx, 24U, first_offset));
    TEST_ASSERT_EQUAL_UINT32(0U, *payload_qwords);
    TEST_ASSERT_EQUAL_UINT32(6U, *start_sequence);
    TEST_ASSERT_EQUAL_UINT32(*start_sequence, *end_sequence);
}

/* Verify freeing a non-timestamped line clears data and marks it invalid. */
void test_shmti_free_pool_clears_middle_non_timestamped_line(void)
{
    uint32_t first_offset;
    uint32_t second_offset;
    uint32_t *first_word;
    uint32_t *second_metadata;
    uint32_t *payload_qwords =
        (uint32_t *)(test_shmti_info.start_addr + SHMTI_HEADER_METADATA_OFFSET);

    fwk_mm_alloc_ExpectAnyArgsAndReturn(test_bitmap);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, shmti_create(&test_shmti_ctx));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, shmti_alloc_pool(&test_shmti_ctx, 16U, &first_offset));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, shmti_alloc_pool(&test_shmti_ctx, 16U, &second_offset));
    first_word = (uint32_t *)(test_shmti_info.start_addr + first_offset);
    second_metadata = (uint32_t *)(test_shmti_info.start_addr + second_offset);
    first_word[0] = 0U;
    first_word[1] = 0x11223344U;
    first_word[2] = 0x55667788U;
    first_word[3] = 0x99AABBCCU;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, shmti_free_pool(&test_shmti_ctx, 16U, first_offset));

    TEST_ASSERT_EQUAL_HEX32(METADATA_DATA_LINE_INVALID, first_word[0]);
    TEST_ASSERT_EQUAL_HEX32(0U, first_word[1]);
    TEST_ASSERT_EQUAL_HEX32(0U, first_word[2]);
    TEST_ASSERT_EQUAL_HEX32(0U, first_word[3]);
    TEST_ASSERT_EQUAL_HEX32(0U, *second_metadata);
    TEST_ASSERT_EQUAL_UINT32(4U, *payload_qwords);
}

/* Verify freeing a timestamped line keeps the line size hint and clears data.
 */
void test_shmti_free_pool_clears_middle_timestamped_line(void)
{
    uint32_t first_offset;
    uint32_t second_offset;
    uint32_t *first_word;
    uint32_t *second_metadata;
    uint32_t *payload_qwords =
        (uint32_t *)(test_shmti_info.start_addr + SHMTI_HEADER_METADATA_OFFSET);

    fwk_mm_alloc_ExpectAnyArgsAndReturn(test_bitmap);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, shmti_create(&test_shmti_ctx));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, shmti_alloc_pool(&test_shmti_ctx, 24U, &first_offset));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, shmti_alloc_pool(&test_shmti_ctx, 16U, &second_offset));
    first_word = (uint32_t *)(test_shmti_info.start_addr + first_offset);
    second_metadata = (uint32_t *)(test_shmti_info.start_addr + second_offset);
    first_word[0] = METADATA_DATA_LINE_USES_LINE_TIMESTAMP;
    first_word[1] = 0x11223344U;
    first_word[2] = 0x55667788U;
    first_word[3] = 0x99AABBCCU;
    first_word[4] = 0xDDEEFF00U;
    first_word[5] = 0xAABBCCDDU;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, shmti_free_pool(&test_shmti_ctx, 24U, first_offset));

    TEST_ASSERT_EQUAL_HEX32(
        METADATA_DATA_LINE_HAS_EXTENSION | METADATA_DATA_LINE_INVALID,
        first_word[0]);
    TEST_ASSERT_EQUAL_HEX32(0U, first_word[1]);
    TEST_ASSERT_EQUAL_HEX32(0U, first_word[2]);
    TEST_ASSERT_EQUAL_HEX32(0U, first_word[3]);
    TEST_ASSERT_EQUAL_HEX32(0U, first_word[4]);
    TEST_ASSERT_EQUAL_HEX32(0U, first_word[5]);
    TEST_ASSERT_EQUAL_HEX32(0U, *second_metadata);
    TEST_ASSERT_EQUAL_UINT32(5U, *payload_qwords);
}

/* Verify freeing a multi-line timestamped allocation clears every line. */
void test_shmti_free_pool_clears_multiline_timestamped_allocation(void)
{
    uint32_t offset;
    uint32_t *first_word;
    uint32_t *second_word;

    fwk_mm_alloc_ExpectAnyArgsAndReturn(test_bitmap);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, shmti_create(&test_shmti_ctx));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, shmti_alloc_pool(&test_shmti_ctx, 48U, &offset));
    first_word = (uint32_t *)(test_shmti_info.start_addr + offset);
    second_word = (uint32_t *)(test_shmti_info.start_addr + offset +
                               MOD_TELEMETRY_DE_LINE_SIZE_TS);
    first_word[0] = METADATA_DATA_LINE_USES_LINE_TIMESTAMP;
    first_word[1] = 0x11223344U;
    first_word[2] = 0x55667788U;
    first_word[3] = 0x99AABBCCU;
    first_word[4] = 0xDDEEFF00U;
    first_word[5] = 0xAABBCCDDU;
    second_word[0] = METADATA_DATA_LINE_USES_LINE_TIMESTAMP;
    second_word[1] = 0x12345678U;
    second_word[2] = 0x9ABCDEF0U;
    second_word[3] = 0x13572468U;
    second_word[4] = 0x24681357U;
    second_word[5] = 0xABCDEF12U;

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, shmti_free_pool(&test_shmti_ctx, 48U, offset));

    TEST_ASSERT_EQUAL_HEX32(
        METADATA_DATA_LINE_HAS_EXTENSION | METADATA_DATA_LINE_INVALID,
        first_word[0]);
    TEST_ASSERT_EQUAL_HEX32(0U, first_word[1]);
    TEST_ASSERT_EQUAL_HEX32(0U, first_word[2]);
    TEST_ASSERT_EQUAL_HEX32(0U, first_word[3]);
    TEST_ASSERT_EQUAL_HEX32(0U, first_word[4]);
    TEST_ASSERT_EQUAL_HEX32(0U, first_word[5]);
    TEST_ASSERT_EQUAL_HEX32(
        METADATA_DATA_LINE_HAS_EXTENSION | METADATA_DATA_LINE_INVALID,
        second_word[0]);
    TEST_ASSERT_EQUAL_HEX32(0U, second_word[1]);
    TEST_ASSERT_EQUAL_HEX32(0U, second_word[2]);
    TEST_ASSERT_EQUAL_HEX32(0U, second_word[3]);
    TEST_ASSERT_EQUAL_HEX32(0U, second_word[4]);
    TEST_ASSERT_EQUAL_HEX32(0U, second_word[5]);
}

/* Verify invalid stored line metadata fails without clearing payload data. */
void test_shmti_free_pool_rejects_invalid_line_layout_without_clearing(void)
{
    uint32_t offset;
    uint32_t *line;
    uint32_t *payload_qwords =
        (uint32_t *)(test_shmti_info.start_addr + SHMTI_HEADER_METADATA_OFFSET);
    uint32_t *start_sequence;
    uint32_t *end_sequence;

    fwk_mm_alloc_ExpectAnyArgsAndReturn(test_bitmap);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, shmti_create(&test_shmti_ctx));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, shmti_alloc_pool(&test_shmti_ctx, 16U, &offset));
    line = (uint32_t *)(test_shmti_info.start_addr + offset);
    line[0] = METADATA_DATA_LINE_USES_LINE_TIMESTAMP;
    line[1] = 0x11223344U;
    line[2] = 0x55667788U;
    line[3] = 0x99AABBCCU;
    start_sequence =
        (uint32_t *)SHMTI_START_MATCH_SEQUENCE_ADDR(test_shmti_info.start_addr);
    end_sequence = (uint32_t *)test_shmti_ctx.end_seq_addr;

    TEST_ASSERT_EQUAL(
        FWK_E_DATA, shmti_free_pool(&test_shmti_ctx, 16U, offset));

    TEST_ASSERT_EQUAL_HEX32(METADATA_DATA_LINE_USES_LINE_TIMESTAMP, line[0]);
    TEST_ASSERT_EQUAL_HEX32(0x11223344U, line[1]);
    TEST_ASSERT_EQUAL_HEX32(0x55667788U, line[2]);
    TEST_ASSERT_EQUAL_HEX32(0x99AABBCCU, line[3]);
    TEST_ASSERT_EQUAL_UINT32(2U, *payload_qwords);
    TEST_ASSERT_EQUAL_UINT32(4U, *start_sequence);
    TEST_ASSERT_EQUAL_UINT32(*start_sequence, *end_sequence);
}

void test_shmti_free_pool_size_zero(void)
{
    test_shmti_ctx.shmti_created = true;
    TEST_ASSERT_EQUAL(FWK_E_PARAM, shmti_free_pool(&test_shmti_ctx, 0, 16));
}

void test_shmti_free_pool_invalid_offset(void)
{
    test_shmti_ctx.shmti_created = true;
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM,
        shmti_free_pool(&test_shmti_ctx, 16, test_shmti_info.length + 1));
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM, shmti_free_pool(&test_shmti_ctx, 16, QWORD_SIZE));
}

void test_shmti_free_pool_uninitialized_shmti(void)
{
    test_shmti_ctx.shmti_created = false;
    TEST_ASSERT_EQUAL(FWK_E_STATE, shmti_free_pool(&test_shmti_ctx, 16, 16));
}

/* Verify an odd sequence prevents freeing and leaves memory unchanged. */
void test_shmti_free_pool_rejects_odd_sequence_without_changes(void)
{
    uint32_t offset;
    uint8_t expected_mem[sizeof(mem)];
    uint8_t expected_bitmap[sizeof(test_bitmap)];
    uint32_t *start_sequence;
    uint32_t *end_sequence;

    fwk_mm_alloc_ExpectAnyArgsAndReturn(test_bitmap);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, shmti_create(&test_shmti_ctx));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, shmti_alloc_pool(&test_shmti_ctx, 16U, &offset));
    start_sequence =
        (uint32_t *)SHMTI_START_MATCH_SEQUENCE_ADDR(test_shmti_info.start_addr);
    end_sequence = (uint32_t *)test_shmti_ctx.end_seq_addr;
    *start_sequence = 3U;
    *end_sequence = 3U;
    memcpy(expected_mem, mem, sizeof(expected_mem));
    memcpy(expected_bitmap, test_bitmap, sizeof(expected_bitmap));

    TEST_ASSERT_EQUAL(
        FWK_E_STATE, shmti_free_pool(&test_shmti_ctx, 16U, offset));
    TEST_ASSERT_EQUAL_MEMORY(expected_mem, mem, sizeof(mem));
    TEST_ASSERT_EQUAL_MEMORY(expected_bitmap, test_bitmap, sizeof(test_bitmap));
}

void run_shmti_free_tests(void)
{
    RUN_TEST(test_shmti_free_pool_success);
    RUN_TEST(test_shmti_free_pool_clears_middle_non_timestamped_line);
    RUN_TEST(test_shmti_free_pool_clears_middle_timestamped_line);
    RUN_TEST(test_shmti_free_pool_clears_multiline_timestamped_allocation);
    RUN_TEST(test_shmti_free_pool_rejects_invalid_line_layout_without_clearing);
    RUN_TEST(test_shmti_free_pool_size_zero);
    RUN_TEST(test_shmti_free_pool_invalid_offset);
    RUN_TEST(test_shmti_free_pool_uninitialized_shmti);
    RUN_TEST(test_shmti_free_pool_rejects_odd_sequence_without_changes);
}

void test_shmti_seq_inc_success(void)
{
    int status;
    uint32_t start_value[] = { SHMTI_START_SIGNATURE, 10 };
    uint32_t end_value[] = { 10, SHMTI_END_SIGNATURE };
    test_shmti_info.start_addr = (uintptr_t)start_value;
    test_shmti_ctx.end_seq_addr = (uintptr_t)end_value;

    status = shmti_seq_inc(&test_shmti_ctx);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_HEX32(SHMTI_START_SIGNATURE, start_value[0]);
    TEST_ASSERT_EQUAL_UINT32(11, start_value[1]);
    TEST_ASSERT_EQUAL_UINT32(11, end_value[0]);
    TEST_ASSERT_EQUAL_HEX32(SHMTI_END_SIGNATURE, end_value[1]);
}

void test_shmti_seq_inc_wraps_to_default(void)
{
    int status;
    uint32_t start_value[] = { SHMTI_START_SIGNATURE, UINT32_MAX };
    uint32_t end_value[] = { UINT32_MAX, SHMTI_END_SIGNATURE };
    test_shmti_info.start_addr = (uintptr_t)start_value;
    test_shmti_ctx.end_seq_addr = (uintptr_t)end_value;

    status = shmti_seq_inc(&test_shmti_ctx);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(SHMTI_MATCH_SEQUENCE_DEFAULT, start_value[1]);
    TEST_ASSERT_EQUAL_UINT32(SHMTI_MATCH_SEQUENCE_DEFAULT, end_value[0]);
}

void test_shmti_seq_inc_null_start_or_end_addr(void)
{
    int status;
    uint32_t start_value[] = { SHMTI_START_SIGNATURE, 10 };
    uint32_t end_value[] = { 20, SHMTI_END_SIGNATURE };
    test_shmti_info.start_addr = (uintptr_t)start_value;
    test_shmti_ctx.end_seq_addr = (uintptr_t)end_value;

    /* Inject failure on start match sequence addr. */
    test_shmti_info.start_addr = (uintptr_t)NULL;
    status = shmti_seq_inc(&test_shmti_ctx);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_EQUAL_HEX32(SHMTI_START_SIGNATURE, start_value[0]);
    TEST_ASSERT_EQUAL_UINT32(10, start_value[1]);
    TEST_ASSERT_EQUAL_UINT32(20, end_value[0]);
    TEST_ASSERT_EQUAL_HEX32(SHMTI_END_SIGNATURE, end_value[1]);

    test_shmti_info.start_addr = (uintptr_t)start_value;
    /* Inject failure on end match sequence addr. */
    test_shmti_ctx.end_seq_addr = (uintptr_t)NULL;
    status = shmti_seq_inc(&test_shmti_ctx);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
    TEST_ASSERT_EQUAL_HEX32(SHMTI_START_SIGNATURE, start_value[0]);
    TEST_ASSERT_EQUAL_UINT32(10, start_value[1]);
    TEST_ASSERT_EQUAL_UINT32(20, end_value[0]);
    TEST_ASSERT_EQUAL_HEX32(SHMTI_END_SIGNATURE, end_value[1]);
}

/* Helper function to invoke all shmti_seq_inc tests */
void run_shmti_seq_inc_tests(void)
{
    RUN_TEST(test_shmti_seq_inc_success);
    RUN_TEST(test_shmti_seq_inc_wraps_to_default);
    RUN_TEST(test_shmti_seq_inc_null_start_or_end_addr);
}

/* Prepare an initialized SHMTI region for allocation verification tests. */
static void prepare_shmti_verify_context(void)
{
    fwk_mm_alloc_ExpectAnyArgsAndReturn(test_bitmap);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, shmti_create(&test_shmti_ctx));
}

/* Verify an empty SHMTI payload allocation range is accepted. */
void test_shmti_verify_no_payload_allocations_success(void)
{
    prepare_shmti_verify_context();

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, shmti_verify_no_payload_allocations(&test_shmti_ctx));
}

/* Verify the check reports a payload allocation that was not released. */
void test_shmti_verify_no_payload_allocations_rejects_payload_allocation(void)
{
    uint32_t offset;
    uint8_t expected_mem[sizeof(mem)];
    uint8_t expected_bitmap[sizeof(test_bitmap)];

    prepare_shmti_verify_context();
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, shmti_alloc_pool(&test_shmti_ctx, 16U, &offset));
    memcpy(expected_mem, mem, sizeof(expected_mem));
    memcpy(expected_bitmap, test_bitmap, sizeof(expected_bitmap));

    TEST_ASSERT_EQUAL(
        FWK_E_STATE, shmti_verify_no_payload_allocations(&test_shmti_ctx));
    TEST_ASSERT_EQUAL_MEMORY(expected_mem, mem, sizeof(mem));
    TEST_ASSERT_EQUAL_MEMORY(expected_bitmap, test_bitmap, sizeof(test_bitmap));
}

/* Verify the check succeeds after the only payload allocation is freed. */
void test_shmti_verify_no_payload_allocations_after_free(void)
{
    uint32_t offset;

    prepare_shmti_verify_context();
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, shmti_alloc_pool(&test_shmti_ctx, 16U, &offset));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, shmti_free_pool(&test_shmti_ctx, 16U, offset));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, shmti_verify_no_payload_allocations(&test_shmti_ctx));
}

/* Verify invalid or uninitialized SHMTI contexts are rejected. */
void test_shmti_verify_no_payload_allocations_rejects_invalid_context(void)
{
    const struct mod_telemetry_shmti_info *saved_info;
    uint8_t *saved_allocation_map;
    uintptr_t saved_start_addr;
    uintptr_t saved_end_seq_addr;

    TEST_ASSERT_EQUAL(FWK_E_PARAM, shmti_verify_no_payload_allocations(NULL));

    prepare_shmti_verify_context();
    saved_info = test_shmti_ctx.shmti_info;
    test_shmti_ctx.shmti_info = NULL;
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM, shmti_verify_no_payload_allocations(&test_shmti_ctx));
    test_shmti_ctx.shmti_info = saved_info;

    saved_allocation_map = test_shmti_ctx.allocation_map;
    test_shmti_ctx.allocation_map = NULL;
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM, shmti_verify_no_payload_allocations(&test_shmti_ctx));
    test_shmti_ctx.allocation_map = saved_allocation_map;

    saved_start_addr = test_shmti_info.start_addr;
    test_shmti_info.start_addr = (uintptr_t)NULL;
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM, shmti_verify_no_payload_allocations(&test_shmti_ctx));
    test_shmti_info.start_addr = saved_start_addr;

    saved_end_seq_addr = test_shmti_ctx.end_seq_addr;
    test_shmti_ctx.end_seq_addr = (uintptr_t)NULL;
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM, shmti_verify_no_payload_allocations(&test_shmti_ctx));
    test_shmti_ctx.end_seq_addr = saved_end_seq_addr;

    test_shmti_ctx.shmti_created = false;
    TEST_ASSERT_EQUAL(
        FWK_E_STATE, shmti_verify_no_payload_allocations(&test_shmti_ctx));
}

/* Run all SHMTI payload allocation verification tests. */
void run_shmti_verify_tests(void)
{
    RUN_TEST(test_shmti_verify_no_payload_allocations_success);
    RUN_TEST(
        test_shmti_verify_no_payload_allocations_rejects_payload_allocation);
    RUN_TEST(test_shmti_verify_no_payload_allocations_after_free);
    RUN_TEST(test_shmti_verify_no_payload_allocations_rejects_invalid_context);
}

int main(void)
{
    UNITY_BEGIN();

    run_shmti_bitmap_check_for_free_tests();
    run_shmti_bitmap_mark_used_tests();
    run_shmti_bitmap_mark_free_tests();
    run_shmti_init_bitmap_tests();
    run_shmti_create_tests();
    run_shmti_alloc_tests();
    run_shmti_free_tests();
    run_shmti_seq_inc_tests();
    run_shmti_verify_tests();

    return UNITY_END();
}
