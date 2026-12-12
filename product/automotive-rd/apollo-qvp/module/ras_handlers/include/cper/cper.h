/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

/*!
 * \file
 * \brief CPER generation interface
 */

#ifndef CPER_H
#define CPER_H

#include "cper_types.h"

#include <stddef.h>
#include <stdint.h>

#if ( \
    (APOLLO_QVP_PLATFORM_VARIANT == APOLLO_QVP_VARIANT_FVP) || \
    (APOLLO_QVP_PLATFORM_VARIANT == APOLLO_QVP_VARIANT_RTL))
#    include "cper_apollo_qvp.h"
#else
#    error "platform not supported"
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define CPER_SUCCESS                0
#define CPER_ERR_INVAL              -1
#define CPER_ERR_NOSPC              -2
#define CPER_ERR_UNSUPPORTED        -3
#define CPER_ERR_STATUS_REG_INVALID -4

typedef enum cper_type {
    CPER_TYPE_ARM_PROCESSOR = 0,
    CPER_TYPE_ARM_RAS_NODE,
    CPER_TYPE_COUNT,
} cper_type_t;

typedef enum cper_hw_error_flags {
    CPER_HW_ERROR_FLAGS_UNKNOWN = 0x00,
    CPER_HW_ERROR_FLAGS_RECOVERED = 0x01,
    CPER_HW_ERROR_FLAGS_PREVERR = 0x02,
    CPER_HW_ERROR_FLAGS_SIMULATED = 0x04,
} cper_hw_error_flags_t;

typedef enum cper_ras_component_type {
    CPER_RAS_COMPONENT_TYPE_PROCESSOR_ERROR = 0x00,
    CPER_RAS_COMPONENT_TYPE_MEMORY_ERROR = 0x01,
    CPER_RAS_COMPONENT_TYPE_SMMU_ERROR = 0x02,
    CPER_RAS_COMPONENT_TYPE_VENDOR_DEFINED_ERROR = 0x03,
    CPER_RAS_COMPONENT_TYPE_GIC_ERROR = 0x04,
    CPER_RAS_COMPONENT_TYPE_PCIE_ERROR = 0x05,
    CPER_RAS_COMPONENT_TYPE_PROXY_ERROR = 0x06,
} cper_ras_component_type_t;

typedef enum cper_error_severity {
    CPER_ERROR_SEVERITY_RECOVERABLE = 0x00,
    CPER_ERROR_SEVERITY_FATAL,
    CPER_ERROR_SEVERITY_CORRECTED,
    CPER_ERROR_SEVERITY_INFORMATIONAL,
    CPER_ERROR_SEVERITY_UNKNOWN,
} cper_error_severity_t;

typedef enum cper_header_validation_bits {
    CPER_HEADER_VALIDATION_BITS_PLATFORM_ID_VALID = 0x00,
    CPER_HEADER_VALIDATION_BITS_TIMESTAMP_ID_VALID = 0x01,
    CPER_HEADER_VALIDATION_BITS_PARTITION_ID_VALID = 0x02
} cper_header_validation_bits_t;

typedef enum arm_ras_error_reg_index {
    ARM_RAS_ERROR_REG_INDEX_FR = 0x00, /* common for arm process & ras node */
    ARM_RAS_ERROR_REG_INDEX_CTLR, /* common for arm process & ras node */
    ARM_RAS_ERROR_REG_INDEX_STATUS, /* common for arm process & ras node */
    ARM_RAS_ERROR_REG_INDEX_ADDR, /* common for arm process & ras node */
    ARM_RAS_ERROR_REG_INDEX_MISC_0, /* common for arm process & ras node */
    ARM_RAS_ERROR_REG_INDEX_MISC_1, /* common for arm process & ras node */
    ARM_RAS_ERROR_REG_INDEX_MISC_2, /* only arm process */
    ARM_RAS_ERROR_REG_INDEX_MISC_3, /* only arm process */

} arm_ras_error_reg_index_t;

#define ARM_RAS_ERROR_REG_STATUS_VALID_MASK (1 << 30)

typedef struct cper_input_data {
    uint8_t *buffer; /* output buffer that will hold the CPER record*/
    size_t buffer_size; /* size of the output buffer should be at least
                           sizeof(cper_record_t) */
    uint64_t *error_records; /* array of error register*/
    size_t num_error_records; /* number of error register*/
    cper_type_t type; /* CPER section type */
    cper_ras_component_type_t component_type; /* relevant only for RAS node */
    uint8_t
        power_status; /* relevant only for ARMCPU should be taken from PPU */
    uint8_t
        record_id; /* relevant only for ARM RAS NODE indicates the record id*/

} cper_generate_params_t;

/*!
 * \brief Generate a CPER record from raw error data.
 *
 * \param[in] params  input for cper_generate that contains the relevant
 * information to generate the CPER record \retval CPER_SUCCESS on success
 * \retval < 0 on failure
 */
int cper_generate(cper_generate_params_t params);

#ifdef __cplusplus
}
#endif

#endif /* CPER_H */
