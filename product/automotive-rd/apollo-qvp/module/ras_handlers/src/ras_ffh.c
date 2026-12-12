/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "cper/cper.h"
#include "internal/ras_defines.h"
#include "internal/ras_ffh.h"

#include <fwk_log.h>
#include <fwk_macros.h>
#include <fwk_mmio.h>
#include <fwk_status.h>

#include <arch_reg.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define AP_FFH_NOTIFY_INTID 90U
#define GICD_ISPENDR_BASE   UINT32_C(0x200)
#define GICD_REG_BITS       32U
#define GICD_REG_STRIDE     4U

#define ESTATUS_BLOCK_STATUS_UNCORRECTABLE   FWK_BIT(0)
#define ESTATUS_BLOCK_STATUS_CORRECTABLE     FWK_BIT(1)
#define ESTATUS_BLOCK_STATUS_ENTRY_COUNT     FWK_BIT(4)
#define ESTATUS_GENERIC_DATA_TIMESTAMP_VALID FWK_BIT(2)

static bool store_in_progress;

_Static_assert(
    offsetof(struct acpi_generic_error_status, data_entry) == 20U,
    "Invalid Generic Error Status header size");

_Static_assert(
    sizeof(struct acpi_generic_error_data_entry) == 72U,
    "Invalid Generic Error Data header size");

_Static_assert(
    offsetof(struct acpi_generic_error_status, payload) == 92U,
    "Invalid Generic Error payload offset");

static int32_t create_cper_status_block(
    const cper_record_t *cper_record,
    size_t cper_record_size,
    struct acpi_generic_error_status *status_block);

static int32_t cper_estatus_generate(
    const cper_record_t *cper_record,
    size_t cper_record_size,
    struct acpi_generic_error_status *estatus);

static int32_t get_estatus_block_status(
    const cper_record_t *cper_record,
    uint32_t *block_status);

int32_t cper_to_estatus(
    const cper_record_t *cper_record,
    size_t cper_record_size,
    struct acpi_generic_error_status *status_block)
{
    if ((cper_record == NULL) || (status_block == NULL)) {
        return FWK_E_PARAM;
    }

    if (cper_record_size < sizeof(cper_record_header_t)) {
        return FWK_E_SIZE;
    }

    if ((cper_record->cper_header.record_header.signature !=
         CPER_HEADER_SIGNATURE_START) ||
        (cper_record->cper_header.record_header.signature_end !=
         CPER_HEADER_SIGNATURE_END)) {
        return FWK_E_DATA;
    }

    return create_cper_status_block(
        cper_record, cper_record_size, status_block);
}

int32_t generic_error_store(
    const struct acpi_generic_error_status *status_block)
{
    const uint8_t *status_block_bytes = (const uint8_t *)status_block;
    const size_t status_header_size =
        offsetof(struct acpi_generic_error_status, data_entry);
    int32_t status;
    uint32_t block_status;
    /* Currently, the shared SRAM can store only one record at a time. It might
     * change in the future*/
    uint8_t *shared_buffer = (uint8_t *)SRAM_RAS_CPER_BASE;
    size_t status_block_size;

    if (status_block == NULL) {
        return FWK_E_PARAM;
    }

    if ((status_block->data_length < sizeof(status_block->data_entry)) ||
        (status_block->data_entry.error_data_length >
         sizeof(status_block->payload)) ||
        (status_block->data_length !=
         (sizeof(status_block->data_entry) +
          status_block->data_entry.error_data_length))) {
        return FWK_E_DATA;
    }

    status_block_size = status_header_size + status_block->data_length;
    if (SRAM_RAS_CPER_SIZE < status_block_size) {
        return FWK_E_SIZE;
    }

    block_status = status_block->block_status;
    if (block_status == 0U) {
        return FWK_E_DATA;
    }

    if (__atomic_test_and_set(&store_in_progress, __ATOMIC_ACQUIRE)) {
        return FWK_E_BUSY;
    }

    if (fwk_mmio_read_32(SRAM_RAS_CPER_BASE) != 0U) {
        status = FWK_E_BUSY;
    } else {
        memcpy(
            shared_buffer + sizeof(block_status),
            status_block_bytes + sizeof(block_status),
            status_block_size - sizeof(block_status));

        /* Complete the record before storing its ready marker. */
        BARRIER_DSYNC_FENCE_FULL();
        fwk_mmio_write_32(SRAM_RAS_CPER_BASE, block_status);

        /* Complete the ready marker before returning. */
        BARRIER_DSYNC_FENCE_FULL();

        status = FWK_SUCCESS;
    }

    __atomic_clear(&store_in_progress, __ATOMIC_RELEASE);

    return status;
}

static int32_t get_estatus_block_status(
    const cper_record_t *cper_record,
    uint32_t *block_status)
{
    *block_status = ESTATUS_BLOCK_STATUS_ENTRY_COUNT;

    switch (cper_record->cper_header.record_header.error_severity) {
    case CPER_ERROR_SEVERITY_RECOVERABLE:
    case CPER_ERROR_SEVERITY_FATAL:
        *block_status |= ESTATUS_BLOCK_STATUS_UNCORRECTABLE;
        break;

    case CPER_ERROR_SEVERITY_CORRECTED:
        *block_status |= ESTATUS_BLOCK_STATUS_CORRECTABLE;
        break;

    case CPER_ERROR_SEVERITY_INFORMATIONAL:
        break;

    default:
        return FWK_E_DATA;
    }

    return FWK_SUCCESS;
}

static int32_t cper_estatus_generate(
    const cper_record_t *cper_record,
    size_t cper_record_size,
    struct acpi_generic_error_status *estatus)
{
    const cper_section_descriptor_t *section_desc;
    struct acpi_generic_error_data_entry *gdata;
    int32_t status;
    uint32_t block_status;
    size_t section_length;

    if ((cper_record == NULL) || (estatus == NULL)) {
        return FWK_E_PARAM;
    }

    if (cper_record->cper_header.record_header.section_count != 1U) {
        return FWK_E_DATA;
    }

    section_desc = &cper_record->cper_header.section_desc[0];
    section_length = section_desc->section_length;

    if ((section_desc->section_offset < sizeof(cper_header_t)) ||
        (section_desc->section_offset > cper_record_size) ||
        (section_length > (cper_record_size - section_desc->section_offset))) {
        return FWK_E_DATA;
    }

    if (section_length > sizeof(estatus->payload)) {
        return FWK_E_SIZE;
    }

    status = get_estatus_block_status(cper_record, &block_status);
    if (status != FWK_SUCCESS) {
        return status;
    }

    memset(estatus, 0, sizeof(*estatus));

    gdata = &estatus->data_entry;

    estatus->raw_data_offset = 0U;
    estatus->raw_data_length = 0U;
    estatus->data_length = (uint32_t)(sizeof(*gdata) + section_length);
    estatus->error_severity =
        cper_record->cper_header.record_header.error_severity;

    memcpy(gdata->section_type, section_desc->section_type, CPER_UUID_SIZE);
    gdata->error_severity = section_desc->section_severity;
    gdata->revision = ACPI_GENERIC_ERROR_DATA_REVISION;
    gdata->validation_bits =
        section_desc->validation_bits & ~ESTATUS_GENERIC_DATA_TIMESTAMP_VALID;
    gdata->flags = (uint8_t)section_desc->flags;
    gdata->error_data_length = (uint32_t)section_length;
    memcpy(gdata->fru_id, section_desc->fru_id, CPER_UUID_SIZE);
    memcpy(gdata->fru_text, section_desc->fru_text, CPER_FRU_TEXT_SIZE);
    gdata->timestamp = 0U;
    memcpy(
        estatus->payload,
        ((const uint8_t *)cper_record) + section_desc->section_offset,
        section_length);

    estatus->block_status = block_status;

    return FWK_SUCCESS;
}

void generic_error_notify_ap(void)
{
    uint32_t reg_idx = AP_FFH_NOTIFY_INTID / GICD_REG_BITS;
    uint32_t bit_idx = AP_FFH_NOTIFY_INTID % GICD_REG_BITS;

    fwk_mmio_write_32(
        AP_GICD_BASE_VIEW0 + GICD_ISPENDR_BASE + (reg_idx * GICD_REG_STRIDE),
        FWK_BIT(bit_idx));
}

static int32_t create_cper_status_block(
    const cper_record_t *cper_record,
    size_t cper_record_size,
    struct acpi_generic_error_status *status_block)
{
    size_t declared_record_size;

    if (cper_record_size < sizeof(cper_header_t)) {
        FWK_LOG_WARN(
            MOD_NAME "CPER record is too small: size=%lu, minimum=%lu",
            (unsigned long)cper_record_size,
            (unsigned long)sizeof(cper_header_t));
        return FWK_E_SIZE;
    }

    declared_record_size = cper_record->cper_header.record_header.record_length;
    if ((declared_record_size < sizeof(cper_header_t)) ||
        (declared_record_size > cper_record_size)) {
        FWK_LOG_WARN(
            MOD_NAME "Invalid CPER record length: declared=%lu, available=%lu",
            (unsigned long)declared_record_size,
            (unsigned long)cper_record_size);
        return FWK_E_DATA;
    }

    return cper_estatus_generate(
        cper_record, declared_record_size, status_block);
}
