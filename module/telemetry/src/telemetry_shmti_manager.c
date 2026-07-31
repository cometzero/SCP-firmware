/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Description:
 *     Telemetry SHMTI Manager (Shared Memory Telemetry Interface).
 *
 */

#include <internal/shmti_macros.h>
#include <internal/telemetry.h>

#include <fwk_log.h>
#include <fwk_mm.h>

/* SHMTI (Shared Memory Telemetry Interface) Management */
#define BITS_PER_BYTE                   8
#define BITMAP_ALLOC_BLOCK_SIZE         8
#define BIT_POS(bit_num)                ((bit_num) % (BITS_PER_BYTE))
#define BITMAP_IDX(bit_num)             ((bit_num) / (BITS_PER_BYTE))
#define BIT_NUM_FOR_BYTE_OFFSET(offset) ((offset) / (BITMAP_ALLOC_BLOCK_SIZE))
#define BITMAP_GET_MIN_BITS_FOR_SIZE(size) \
    ((FWK_ALIGN_TO_PREVIOUS_PWR_OF_2(size, BITMAP_ALLOC_BLOCK_SIZE)) / \
     (BITMAP_ALLOC_BLOCK_SIZE))
#define BITMAP_GET_MAX_BITS_FOR_SIZE(size) \
    ((FWK_ALIGN_TO_NEXT_PWR_OF_2(size, BITMAP_ALLOC_BLOCK_SIZE)) / \
     (BITMAP_ALLOC_BLOCK_SIZE))
#define BITMAP_GET_MIN_BYTES_FOR_BIT_LEN(num_bits) \
    (((num_bits) + (BITS_PER_BYTE - 1)) / (BITS_PER_BYTE))

/* Macros to set and clear bits in the allocation bitmap */
#define BITMAP_SET_BITS(bitmap_byte, bit_pos_begin, bit_pos_end) \
    ((bitmap_byte) |= \
     ((0xFF >> (7 - (bit_pos_end))) & (0xFF << (bit_pos_begin))))

#define BITMAP_CLEAR_BITS(bitmap_byte, bit_pos_begin, bit_pos_end) \
    ((bitmap_byte) &= \
     ~(((0xFF >> (7 - (bit_pos_end))) & (0xFF << (bit_pos_begin)))))

#define QWORD_SIZE                   (8U)
#define SHMTI_HEADER_METADATA_OFFSET (8U)
#define SHMTI_HEADER_METADATA_SIZE   (8U)
#define SHMTI_SIGNATURE_SIZE         (4U)
#define SHMTI_MATCH_SEQUENCE_SIZE    (4U)
#define SHMTI_PROLOGUE_SIZE \
    (SHMTI_SIGNATURE_SIZE + SHMTI_MATCH_SEQUENCE_SIZE + \
     SHMTI_HEADER_METADATA_SIZE)
#define SHMTI_EPILOGUE_SIZE (SHMTI_MATCH_SEQUENCE_SIZE + SHMTI_SIGNATURE_SIZE)
#define SHMTI_MATCH_SEQUENCE_DEFAULT UINT32_C(2)
/* The Start Signature is ASCII "TBGN", indicating Telemetry Begin. */
#define SHMTI_START_SIGNATURE UINT32_C(0x5442474E)
/* The End Signature is ASCII "TEND", indicating Telemetry End. */
#define SHMTI_END_SIGNATURE UINT32_C(0x54454E44)

/* Macro to write SHMTI header metadata */
#define WRITE_SHMTI_HEADER_METADATA(header_address, N_QWORDS) \
    (*((uint32_t *)(header_address)) = (N_QWORDS))

#define WRITE_SHMTI_START_SIGNATURE(header_address) \
    (*((uint32_t *)(header_address)) = SHMTI_START_SIGNATURE)

#define WRITE_SHMTI_END_SIGNATURE(epilogue_address) \
    (*((uint32_t *)((epilogue_address) + SHMTI_MATCH_SEQUENCE_SIZE)) = \
         SHMTI_END_SIGNATURE)

#define SHMTI_START_MATCH_SEQUENCE_ADDR(header_address) \
    ((header_address) + SHMTI_SIGNATURE_SIZE)

#define WRITE_SHMTI_MATCH_SEQUENCE(sequence_address, sequence) \
    (*((uint32_t *)(sequence_address)) = (sequence))

/* Helper functions */
/*
 * Searches the free space in [search_region_start_bit, search_region_end_bit].
 */
static int shmti_bitmap_check_for_free(
    const uint8_t *allocation_bitmap,
    size_t required_bits,
    size_t bitmap_len,
    uint32_t search_region_start_bit,
    uint32_t search_region_end_bit,
    uint32_t *allocated_region_start_bit)
{
    size_t remaining_bits_needed = required_bits;
    uint32_t index, bit_pos;

    /* Validate input parameters */
    if (allocation_bitmap == NULL || allocated_region_start_bit == NULL) {
        return FWK_E_PARAM;
    }

    /* Ensure Search range is valid and requested space does not exceed bitmap
     * length
     */
    if (search_region_start_bit > search_region_end_bit ||
        remaining_bits_needed > bitmap_len) {
        return FWK_E_PARAM;
    }

    while (search_region_start_bit <= search_region_end_bit) {
        index = BITMAP_IDX(search_region_start_bit);
        bit_pos = BIT_POS(search_region_start_bit);

        /* Check if the current bit is free */
        if (!(allocation_bitmap[index] & (0x1 << bit_pos))) {
            /* Start tracking free block */
            if (remaining_bits_needed == required_bits) {
                *allocated_region_start_bit = search_region_start_bit;
            }
            remaining_bits_needed -= 1;
        } else {
            /* Reset counter if an allocated bit is found */
            remaining_bits_needed = required_bits;
        }

        search_region_start_bit++;

        /* If we found enough contiguous free bits, mark end and return success
         */
        if (remaining_bits_needed == 0) {
            return FWK_SUCCESS;
        }
    }

    /* No free block of required size found */
    return FWK_E_NOMEM;
}

/*
 * Mark the space in [start_bit_num, end_bit_num] as used.
 */
static void shmti_bitmap_mark_used(
    uint8_t *bitmap,
    uint32_t start_bit_num,
    uint32_t end_bit_num,
    size_t bitmap_len)
{
    uint32_t start_bitmap_index, end_bitmap_index;
    uint32_t start_bit_pos, end_bit_pos;

    /* Validate parameters to prevent out-of-bounds access */
    if (bitmap == NULL || start_bit_num > end_bit_num ||
        end_bit_num >= bitmap_len) {
        return;
    }

    /* Compute byte indices and bit positions */
    start_bitmap_index = BITMAP_IDX(start_bit_num);
    end_bitmap_index = BITMAP_IDX(end_bit_num);
    start_bit_pos = BIT_POS(start_bit_num);
    end_bit_pos = BIT_POS(end_bit_num);

    /* If the start and end bits are in the same byte, set bits directly */
    if (start_bitmap_index == end_bitmap_index) {
        BITMAP_SET_BITS(bitmap[start_bitmap_index], start_bit_pos, end_bit_pos);
        return;
    }

    /* Mark bits in the first byte from start_bit_pos to the end of the byte */
    BITMAP_SET_BITS(
        bitmap[start_bitmap_index], start_bit_pos, BITMAP_ALLOC_BLOCK_SIZE - 1);
    start_bitmap_index++;

    /* Set all bits in full bytes between start and end indices */
    while (start_bitmap_index < end_bitmap_index) {
        bitmap[start_bitmap_index++] = 0xFF;
    }

    /* Mark bits in the last byte from bit 0 to end_bit_pos */
    BITMAP_SET_BITS(bitmap[end_bitmap_index], 0, end_bit_pos);
}

static void shmti_bitmap_mark_free(
    uint8_t *bitmap,
    uint32_t start_bit_num,
    uint32_t end_bit_num,
    size_t bitmap_len)
{
    uint32_t start_bitmap_index, end_bitmap_index;
    uint32_t start_bit_pos, end_bit_pos;

    /* Validate parameters to prevent out-of-bounds access */
    if (bitmap == NULL || start_bit_num > end_bit_num ||
        end_bit_num >= bitmap_len) {
        return;
    }

    /* Compute byte indices and bit positions */
    start_bitmap_index = BITMAP_IDX(start_bit_num);
    end_bitmap_index = BITMAP_IDX(end_bit_num);
    start_bit_pos = BIT_POS(start_bit_num);
    end_bit_pos = BIT_POS(end_bit_num);

    /* If the start and end bits are in the same byte, clear bits directly */
    if (start_bitmap_index == end_bitmap_index) {
        BITMAP_CLEAR_BITS(
            bitmap[start_bitmap_index], start_bit_pos, end_bit_pos);
        return;
    }

    /* Clear bits in the first byte from start_bit_pos to the end of the byte */
    BITMAP_CLEAR_BITS(bitmap[start_bitmap_index], start_bit_pos, 7);
    start_bitmap_index++;

    /* Clear all bits in full bytes between start and end indices */
    while (start_bitmap_index < end_bitmap_index) {
        bitmap[start_bitmap_index++] = 0x00;
    }

    /* Clear bits in the last byte from bit 0 to end_bit_pos */
    BITMAP_CLEAR_BITS(bitmap[end_bitmap_index], 0, end_bit_pos);
}

static int shmti_init_bitmap(
    uint8_t **bitmap,
    size_t mem_size,
    uint32_t *bitmap_len)
{
    /* Validate input parameters */
    if (bitmap == NULL || bitmap_len == NULL || mem_size == 0) {
        return FWK_E_PARAM;
    }

    /* Calculate bitmap length in bits, ensuring alignment */
    *bitmap_len = BITMAP_GET_MIN_BITS_FOR_SIZE(mem_size);

    /* Allocate memory for the bitmap */
    *bitmap = fwk_mm_alloc(1, BITMAP_GET_MIN_BYTES_FOR_BIT_LEN(*bitmap_len));
    if (*bitmap == NULL) {
        return FWK_E_NOMEM;
    }

    /* Initialize the bitmap to zero (all memory blocks are free) */
    memset(*bitmap, 0, BITMAP_GET_MIN_BYTES_FOR_BIT_LEN(*bitmap_len));

    return FWK_SUCCESS;
}

/*!
 * \brief Initialize the SHMTI allocation map.
 *
 * \details Clears the map so all blocks previously allocated to DE payloads
 *          become available. It then marks the prologue blocks as used
 *          because they store the start signature, start match sequence, and
 *          header metadata. The epilogue blocks are also marked as used
 *          because they store the end match sequence and end signature. This
 *          prevents DE allocations from overwriting SHMTI control data.
 */
static void shmti_init_allocation_map(struct telemetry_shmti_context *shmti_ctx)
{
    memset(
        shmti_ctx->allocation_map,
        0,
        BITMAP_GET_MIN_BYTES_FOR_BIT_LEN(shmti_ctx->bitmap_len));

    shmti_bitmap_mark_used(
        shmti_ctx->allocation_map,
        0,
        BITMAP_GET_MIN_BITS_FOR_SIZE(SHMTI_PROLOGUE_SIZE) - 1U,
        shmti_ctx->bitmap_len);
    shmti_bitmap_mark_used(
        shmti_ctx->allocation_map,
        shmti_ctx->bitmap_len -
            BITMAP_GET_MIN_BITS_FOR_SIZE(SHMTI_EPILOGUE_SIZE),
        shmti_ctx->bitmap_len - 1U,
        shmti_ctx->bitmap_len);
}

/*!
 * \brief Update the TDCF payload length reported to the agent.
 *
 * Header-Metadata0 contains the number of payload QWORDs that the agent must
 * scan after the Prologue. The count extends through the highest allocated
 * payload QWORD and excludes the Prologue and Epilogue. It is zero when the
 * payload contains no allocated TDCF lines.
 *
 * \param[in] shmti_ctx Context for the SHMTI allocation being updated.
 */
static void shmti_update_payload_qword_count(
    const struct telemetry_shmti_context *shmti_ctx)
{
    uint32_t bit_num;
    uint32_t payload_qwords = 0U;
    uint32_t payload_start_bit = BIT_NUM_FOR_BYTE_OFFSET(SHMTI_PROLOGUE_SIZE);
    uint32_t payload_end_bit = shmti_ctx->bitmap_len -
        BITMAP_GET_MIN_BITS_FOR_SIZE(SHMTI_EPILOGUE_SIZE) - 1U;

    /*
     * Scan backward over the payload allocation bits to find the highest
     * allocated QWORD. The distance from the payload start to that QWORD is
     * the complete payload span the agent must scan, including any free gaps
     * between allocated TDCF lines.
     */
    for (bit_num = payload_end_bit + 1U; bit_num-- > payload_start_bit;) {
        if ((shmti_ctx->allocation_map[BITMAP_IDX(bit_num)] &
             (UINT8_C(1) << BIT_POS(bit_num))) != 0U) {
            payload_qwords = bit_num - payload_start_bit + 1U;
            break;
        }
    }

    /* Publish the payload QWORD count in TDCF Header-Metadata0. */
    WRITE_SHMTI_HEADER_METADATA(
        shmti_ctx->shmti_info->start_addr + SHMTI_HEADER_METADATA_OFFSET,
        payload_qwords);
    /* Header-Metadata1 is not configured by this implementation. */
    WRITE_SHMTI_HEADER_METADATA(
        shmti_ctx->shmti_info->start_addr + SHMTI_HEADER_METADATA_OFFSET +
            sizeof(uint32_t),
        0U);
}

/*
 * Clear every TDCF line in an allocation and mark it invalid. Preserve the
 * line-extension bit because it tells the agent that the line is 24 bytes and
 * includes an extra 8-byte timestamp field.
 */
static int shmti_clear_payload_lines(uintptr_t start_addr, size_t size)
{
    uint32_t metadata_value;
    uint32_t metadata_layout;
    uint32_t *metadata;
    uintptr_t current_addr = start_addr;
    size_t line_size;
    size_t remaining_size = size;

    /*
     * First check that every stored line fits within the requested allocation
     * size. This prevents clearing a 24-byte line from a smaller free request.
     */
    while (remaining_size > 0U) {
        metadata = (uint32_t *)current_addr;
        line_size = ((*metadata & METADATA_DATA_LINE_HAS_EXTENSION) != 0U) ?
            MOD_TELEMETRY_DE_LINE_SIZE_TS :
            MOD_TELEMETRY_DE_LINE_SIZE_NON_TS;
        if (line_size > remaining_size) {
            return FWK_E_DATA;
        }

        current_addr += line_size;
        remaining_size -= line_size;
    }

    current_addr = start_addr;
    remaining_size = size;

    while (remaining_size > 0U) {
        metadata = (uint32_t *)current_addr;
        metadata_value = *metadata;
        metadata_layout = metadata_value & METADATA_DATA_LINE_HAS_EXTENSION;
        line_size = (metadata_layout != 0U) ? MOD_TELEMETRY_DE_LINE_SIZE_TS :
                                              MOD_TELEMETRY_DE_LINE_SIZE_NON_TS;

        memset((void *)current_addr, 0, line_size);
        *metadata = metadata_layout | METADATA_DATA_LINE_INVALID;

        current_addr += line_size;
        remaining_size -= line_size;
    }

    return FWK_SUCCESS;
}

int shmti_create(struct telemetry_shmti_context *shmti_ctx)
{
    int status;

    /* Validate input */
    if (shmti_ctx == NULL || shmti_ctx->shmti_info == NULL) {
        return FWK_E_PARAM;
    }

    if (!FWK_IS_ALIGNED(shmti_ctx->shmti_info->start_addr, QWORD_SIZE)) {
        return FWK_E_PARAM;
    }

    if ((shmti_ctx->shmti_info->length % QWORD_SIZE) != 0U) {
        return FWK_E_PARAM;
    }

    if (shmti_ctx->shmti_info->length <
        (SHMTI_PROLOGUE_SIZE + SHMTI_EPILOGUE_SIZE)) {
        return FWK_E_PARAM;
    }

    /* Initialize the bitmap for tracking memory allocation */
    status = shmti_init_bitmap(
        &shmti_ctx->allocation_map,
        shmti_ctx->shmti_info->length,
        &shmti_ctx->bitmap_len);
    if (status != FWK_SUCCESS) {
        return status;
    }

    shmti_init_allocation_map(shmti_ctx);

    /* Compute the end sequence address */
    shmti_ctx->end_seq_addr = shmti_ctx->shmti_info->start_addr +
        FWK_ALIGN_TO_PREVIOUS_PWR_OF_2(
                                  shmti_ctx->shmti_info->length, QWORD_SIZE) -
        SHMTI_EPILOGUE_SIZE;

    /* Zero down Prologue and Epilogue. */
    memset((void *)shmti_ctx->shmti_info->start_addr, 0, SHMTI_PROLOGUE_SIZE);

    memset((void *)shmti_ctx->end_seq_addr, 0, SHMTI_EPILOGUE_SIZE);

    /* Write metadata header in SHMTI memory */
    WRITE_SHMTI_START_SIGNATURE(shmti_ctx->shmti_info->start_addr);
    WRITE_SHMTI_MATCH_SEQUENCE(
        SHMTI_START_MATCH_SEQUENCE_ADDR(shmti_ctx->shmti_info->start_addr),
        SHMTI_MATCH_SEQUENCE_DEFAULT);
    /* No payload lines are present until a DE is allocated. */
    WRITE_SHMTI_HEADER_METADATA(
        shmti_ctx->shmti_info->start_addr + SHMTI_HEADER_METADATA_OFFSET, 0U);
    WRITE_SHMTI_MATCH_SEQUENCE(
        shmti_ctx->end_seq_addr, SHMTI_MATCH_SEQUENCE_DEFAULT);
    WRITE_SHMTI_END_SIGNATURE(shmti_ctx->end_seq_addr);

    /* Mark SHMTI as successfully created */
    shmti_ctx->shmti_created = true;

    return FWK_SUCCESS;
}

int shmti_verify_no_payload_allocations(
    const struct telemetry_shmti_context *shmti_ctx)
{
    uint32_t bit_num;
    uint32_t payload_start_bit;
    uint32_t payload_end_bit;
    uint32_t reserved_bit_count;

    if ((shmti_ctx == NULL) || (shmti_ctx->shmti_info == NULL) ||
        (shmti_ctx->allocation_map == NULL) ||
        (shmti_ctx->shmti_info->start_addr == (uintptr_t)NULL) ||
        (shmti_ctx->end_seq_addr == (uintptr_t)NULL)) {
        return FWK_E_PARAM;
    }

    if (!shmti_ctx->shmti_created) {
        return FWK_E_STATE;
    }

    reserved_bit_count = BITMAP_GET_MIN_BITS_FOR_SIZE(SHMTI_PROLOGUE_SIZE) +
        BITMAP_GET_MIN_BITS_FOR_SIZE(SHMTI_EPILOGUE_SIZE);
    if (shmti_ctx->bitmap_len < reserved_bit_count) {
        return FWK_E_PARAM;
    }

    payload_start_bit = BIT_NUM_FOR_BYTE_OFFSET(SHMTI_PROLOGUE_SIZE);
    payload_end_bit = shmti_ctx->bitmap_len -
        BITMAP_GET_MIN_BITS_FOR_SIZE(SHMTI_EPILOGUE_SIZE) - 1U;

    for (bit_num = payload_start_bit; bit_num <= payload_end_bit; ++bit_num) {
        if ((shmti_ctx->allocation_map[BITMAP_IDX(bit_num)] &
             (UINT8_C(1) << BIT_POS(bit_num))) != 0U) {
            return FWK_E_STATE;
        }
    }

    return FWK_SUCCESS;
}

int shmti_alloc_pool(
    struct telemetry_shmti_context *shmti_ctx,
    size_t size,
    uint32_t *offset)
{
    int status;
    uint32_t start_bit_num = 0, end_bit_num;

    /* Validate input parameters */
    if (size == 0 || offset == NULL) {
        return FWK_E_PARAM;
    }

    /* Ensure that the SHMTI context is properly initialized */
    if (!shmti_ctx->shmti_created) {
        return FWK_E_STATE;
    }

    /*
     * Attempt to find a contiguous free block in the bitmap. bitmap_len is a
     * bit count, while the search end is an inclusive zero-based bit index;
     * therefore, the last valid search index is bitmap_len - 1U.
     */
    status = shmti_bitmap_check_for_free(
        shmti_ctx->allocation_map,
        BITMAP_GET_MAX_BITS_FOR_SIZE(size),
        shmti_ctx->bitmap_len,
        0,
        shmti_ctx->bitmap_len - 1U,
        &start_bit_num);

    if (status != FWK_SUCCESS) {
        return FWK_E_NOMEM;
    }

    end_bit_num = start_bit_num + BITMAP_GET_MAX_BITS_FOR_SIZE(size) - 1;
    /* Mark the allocated space as used */
    shmti_bitmap_mark_used(
        shmti_ctx->allocation_map,
        start_bit_num,
        end_bit_num,
        shmti_ctx->bitmap_len);
    /* Extend the agent-visible payload to include the new TDCF line. */
    shmti_update_payload_qword_count(shmti_ctx);

    /* Compute the allocated memory address */
    *offset = start_bit_num * 8;
    return FWK_SUCCESS;
}

int shmti_free_pool(
    struct telemetry_shmti_context *shmti_ctx,
    size_t size,
    uint32_t offset)
{
    int status;
    uintptr_t payload_addr;
    uint32_t start_sequence;
    uint32_t start_bit_num, end_bit_num;

    if ((shmti_ctx == NULL) || (shmti_ctx->shmti_info == NULL) ||
        (shmti_ctx->allocation_map == NULL) ||
        (shmti_ctx->shmti_info->start_addr == (uintptr_t)NULL) ||
        (shmti_ctx->end_seq_addr == (uintptr_t)NULL) || (size == 0U)) {
        return FWK_E_PARAM;
    }

    if (!shmti_ctx->shmti_created) {
        return FWK_E_STATE;
    }

    if ((offset < SHMTI_PROLOGUE_SIZE) ||
        (offset >= shmti_ctx->shmti_info->length)) {
        return FWK_E_PARAM;
    }

    if (size > (shmti_ctx->shmti_info->length - offset)) {
        return FWK_E_PARAM;
    }

    payload_addr = shmti_ctx->shmti_info->start_addr + offset;
    if ((payload_addr + size) > shmti_ctx->end_seq_addr) {
        return FWK_E_PARAM;
    }

    start_sequence = *((uint32_t *)SHMTI_START_MATCH_SEQUENCE_ADDR(
        shmti_ctx->shmti_info->start_addr));
    /*
     * An odd sequence means an SHMTI update is already in progress. This is
     * not expected in event context, so check defensively before incrementing.
     */
    if ((start_sequence & 1U) != 0U) {
        return FWK_E_STATE;
    }

    /*
     * Use an odd sequence while clearing the freed TDCF lines and updating
     * the allocator state so agents reject reads during the change.
     */
    status = shmti_seq_inc(shmti_ctx);
    if (status != FWK_SUCCESS) {
        return status;
    }

    /*
     * Clear the payload using the stored line metadata. If the stored layout
     * does not fit in the requested size, report a data error.
     */
    status = shmti_clear_payload_lines(payload_addr, size);
    if (status != FWK_SUCCESS) {
        /*
         * No payload line was cleared if layout validation failed. Close the
         * sequence window before reporting the error.
         */
        if (shmti_seq_inc(shmti_ctx) != FWK_SUCCESS) {
            return FWK_E_STATE;
        }
        return status;
    }

    /* Compute start and end offsets in the bitmap */
    start_bit_num = BIT_NUM_FOR_BYTE_OFFSET(offset);
    end_bit_num = BIT_NUM_FOR_BYTE_OFFSET(offset + size) - 1;

    /* Mark the memory block as free */
    shmti_bitmap_mark_free(
        shmti_ctx->allocation_map,
        start_bit_num,
        end_bit_num,
        shmti_ctx->bitmap_len);
    /* Shrink the advertised payload when its last allocation is removed. */
    shmti_update_payload_qword_count(shmti_ctx);

    /*
     * Move the sequence back to an even value so agents can accept reads after
     * the TDCF lines and payload length are consistent again.
     */
    return shmti_seq_inc(shmti_ctx);
}

int shmti_seq_inc(const struct telemetry_shmti_context *shmti_ctx)
{
    uint32_t next_sequence;
    uint32_t *start_seq_addr;
    uint32_t *end_seq_addr;

    if ((shmti_ctx == NULL) || (shmti_ctx->shmti_info == NULL) ||
        (shmti_ctx->shmti_info->start_addr == (uintptr_t)NULL) ||
        (shmti_ctx->end_seq_addr == (uintptr_t)NULL)) {
        return FWK_E_PARAM;
    }

    /* Get the memory addresses for start and end sequence markers */
    start_seq_addr = (uint32_t *)SHMTI_START_MATCH_SEQUENCE_ADDR(
        shmti_ctx->shmti_info->start_addr);
    end_seq_addr = (uint32_t *)shmti_ctx->end_seq_addr;

    /* Keep zero reserved by restarting the sequence after integer overflow. */
    next_sequence = (*start_seq_addr == UINT32_MAX) ?
        SHMTI_MATCH_SEQUENCE_DEFAULT :
        *start_seq_addr + 1U;

    /* Both markers describe the same SHMTI update generation. */
    *start_seq_addr = next_sequence;
    *end_seq_addr = next_sequence;

    return FWK_SUCCESS;
}
