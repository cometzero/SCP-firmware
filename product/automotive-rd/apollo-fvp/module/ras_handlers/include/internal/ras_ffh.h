/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

/*!
 * \file
 * \brief Create and publish Generic Error Status Blocks through FFH.
 */

#ifndef RAS_FFH_H
#define RAS_FFH_H

#include "cper/cper_types.h"

#include <stddef.h>
#include <stdint.h>

#define ACPI_GENERIC_ERROR_DATA_REVISION UINT16_C(0x0300)

#define ACPI_GENERIC_ERROR_PAYLOAD_SIZE \
    ((sizeof(arm_process_error_section_t) > sizeof(arm_ras_node_section_t)) ? \
         sizeof(arm_process_error_section_t) : \
         sizeof(arm_ras_node_section_t))

#pragma pack(push, 1)
struct acpi_generic_error_data_entry {
    uint8_t section_type[CPER_UUID_SIZE];
    uint32_t error_severity;
    uint16_t revision;
    uint8_t validation_bits;
    uint8_t flags;
    uint32_t error_data_length;
    uint8_t fru_id[CPER_UUID_SIZE];
    uint8_t fru_text[CPER_FRU_TEXT_SIZE];
    uint64_t timestamp;
};

struct acpi_generic_error_status {
    uint32_t block_status;
    uint32_t raw_data_offset;
    uint32_t raw_data_length;
    uint32_t data_length;
    uint32_t error_severity;
    struct acpi_generic_error_data_entry data_entry;
    uint8_t payload[ACPI_GENERIC_ERROR_PAYLOAD_SIZE];
};
#pragma pack(pop)

/*!
 * \brief Convert a CPER record to a Generic Error Status Block.
 *
 * \param[in] cper_record Source CPER record.
 * \param[in] cper_record_size Size of the CPER record in bytes.
 * \param[out] status_block Destination buffer.
 *
 * \retval FWK_SUCCESS The status block was created successfully.
 * \retval <0 An error occurred.
 */
int32_t cper_to_estatus(
    const cper_record_t *cper_record,
    size_t cper_record_size,
    struct acpi_generic_error_status *status_block);

/*!
 * \brief Store a Generic Error Status Block in the shared SRAM.
 *
 * \param[in] status_block Status block to store.
 *
 * \retval FWK_SUCCESS The status block was stored successfully.
 * \retval FWK_E_BUSY The previous status block has not been consumed.
 * \retval <0 An error occurred.
 */
int32_t generic_error_store(
    const struct acpi_generic_error_status *status_block);

/*!
 * \brief Notify the AP that a Generic Error Status Block is ready.
 */
void generic_error_notify_ap(void);

#endif /* RAS_FFH_H */
