/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef CPER_ARM_RAS_NODE_TYPES_H
#define CPER_ARM_RAS_NODE_TYPES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the structures definitions are based on DEN0085_ACPI_for_Arm_RAS_2.0_EAC0.pdf
 */
#define CPER_IP_INSTANCE_SIZE               UINT8_C(16)
#define CPER_IP_TYPE_SIZE                   UINT8_C(24)
#define CPER_USER_DATA_SIZE                 UINT8_C(16)
#define CPER_RAS_NODE_ERROR_REGISTERS_COUNT UINT8_C(6)
#define CPER_RAS_SYNDROME_ARR_MAX           UINT8_C(1)

#pragma pack(push, 1)

typedef struct aux_context_data {
    uint32_t length; /* offset 0 */
    uint8_t flags; /* offset 4 */
    uint8_t reserved_1; /* offset 5 */
    uint16_t reg_arr_entry_count; /* offset 6 */
    uint16_t addr_space_identifier; /* offset 8 */
    uint8_t reserved_2[6]; /* offset 10 */
} aux_context_data_t;

typedef struct aux_data_header {
    uint8_t version; /* offset 0 */
    uint8_t reserved_1; /* offset 1 */
    uint16_t addr_space_arr_entry_count; /* offset 2 */
    uint32_t aux_data_size; /* offset 4 */
    uint32_t offset_key_val_pair_array; /* offset 8 */
    uint16_t key_val_pair_arrr_entry_count; /* offset 12 */
    uint8_t reserved_2[2]; /* offset 14 */
} aux_data_header_t;

typedef struct aux_data {
    aux_data_header_t aux_data_header;
    aux_context_data_t context_data;
} aux_data_t;

/* DEN0085 Table 21 */
typedef struct error_syndrome {
    uint32_t error_record_index; /* offset 0 */
    uint8_t ras_extension_revision; /* offset 4 */
    uint8_t reserved[3]; /* offset 5 */
    uint64_t err_fr; /* offset 8 */
    uint64_t err_ctlr; /* offset 16 */
    uint64_t err_status; /* offset 24 */
    uint64_t err_addr; /* offset 32 */
    uint64_t err_misc0; /* offset 40 */
    uint64_t err_misc1; /* offset 48 */
} error_syndrome_t;

/* DEN0085 Table 20 */
typedef struct arm_ras_node_section {
    uint32_t revision; /* offset 0 */
    uint8_t component_type; /* offset 4 */
    uint8_t reserved[3]; /* offset 5 */
    uint32_t err_syndrome_arr_num_entries; /* offset 8 */
    uint16_t err_syndrome_arr_offset; /* offset 12 */
    uint16_t aux_data_offset; /* offset 14 */
    uint8_t ip_instance_format; /* offset 16 */
    uint8_t ip_type_format; /* offset 17 */
    uint8_t reserved_2[6]; /* offset 18 */
    uint8_t ip_instance[CPER_IP_INSTANCE_SIZE]; /* offset 24 */
    uint8_t ip_type[CPER_IP_TYPE_SIZE]; /* offset 40 */
    uint8_t user_data[CPER_USER_DATA_SIZE]; /* offset 64 */
    error_syndrome_t error_syndrome; /* offset 80 */
    aux_data_t aux_data;
} arm_ras_node_section_t;

#pragma pack(pop)

#ifdef __cplusplus
}
#endif

#endif /* CPER_ARM_RAS_NODE_TYPES_H */
