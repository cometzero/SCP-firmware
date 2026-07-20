/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "cper/cper.h"
#include "cper/cper_arm_ras_node_types.h"
#include "cper/cper_types.h"

#include <fwk_log.h>

#include <stdint.h>
#include <string.h>

int32_t cper_generate_ras_node(
    cper_record_t *cper_record,
    const uint64_t *error_records,
    size_t num_error_records,
    uint8_t record_id,
    cper_ras_component_type_t component_type)
{
    uint64_t *err_offset;

    if (num_error_records != CPER_RAS_NODE_ERROR_REGISTERS_COUNT) {
        FWK_LOG_WARN(
            "number of error records %zu is smaller then expected %d",
            num_error_records,
            CPER_RAS_NODE_ERROR_REGISTERS_COUNT);
        return CPER_ERR_INVAL;
    }

    err_offset = &cper_record->arm_node_section.error_syndrome.err_fr;

    cper_record->arm_node_section.revision = CPER_ARM_RAS_NODE_SECTION_REVISION;
    cper_record->arm_node_section.component_type = component_type;
    cper_record->arm_node_section.err_syndrome_arr_num_entries =
        CPER_RAS_SYNDROME_ARR_MAX;
    cper_record->arm_node_section.err_syndrome_arr_offset =
        offsetof(arm_ras_node_section_t, error_syndrome);
    cper_record->arm_node_section.error_syndrome.error_record_index = record_id;

    /* copy the error records*/
    memcpy(
        err_offset,
        error_records,
        sizeof(*error_records) * CPER_RAS_NODE_ERROR_REGISTERS_COUNT);

    return CPER_SUCCESS;
}
