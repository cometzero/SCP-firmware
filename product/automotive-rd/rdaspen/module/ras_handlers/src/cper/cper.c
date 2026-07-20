/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "cper/cper.h"
#include "cper/cper_arm_processor_types.h"
#include "cper/cper_types.h"
#include "internal/ras_defines.h" /* Need to use a common place for the defines */

#include <fwk_log.h>
#include <fwk_time.h>

#include <stddef.h>
#include <string.h>

static uint64_t grecord_id = 0x00;

/*!
 * \brief Generate a CPER record from raw error data for GIC
 *
 * \param[in] cper_record - cper record to be populated
 * \param[in] error_records - array of error registers used to populate the cper
 * record \param[in] num_error_records - number of error registers (6) \retval
 * CPER_SUCCESS on success \retval < 0 in case of error
 */
extern int32_t cper_generate_ras_node(
    cper_record_t *cper_record,
    const uint64_t *error_records,
    size_t num_error_records,
    uint8_t record_id,
    cper_ras_component_type_t component_type);

/*!
 * \brief Generate a CPER record from raw error data for ARM CPU
 *
 * \param[in] cper_record - cper record to be populated
 * \param[in] error_records - array of error registers used to populate the cper
 * record \param[in] num_error_records - number of error registers (6)
 * \param[in] type - CPU type
 * \param[in] power_state - CPU powert status
 * \retval CPER_SUCCESS on success
 * \retval < 0 in case of error
 */
extern int32_t cper_generate_armcpu(
    cper_record_t *cper_record,
    const uint64_t *error_records,
    const size_t num_error_records,
    const uint8_t power_status);

/* static functions */
static int32_t generate_cper_header(
    cper_record_t *cper_record,
    const cper_type_t type,
    const uint64_t *error_records,
    const size_t num_error_records);

static int32_t generate_cper_section_descriptor(
    cper_record_t *cper_record,
    cper_type_t type);

static uint8_t cper_status_severity_to_cper_severity(
    cper_type_t type,
    uint64_t error_status_reg);

int cper_generate(cper_generate_params_t params)
{
    cper_record_t *cper_record;
    int ret;

    if (params.buffer == NULL) {
        FWK_LOG_WARN("buffer is NULL");
        return CPER_ERR_INVAL;
    }

    if (params.buffer_size < sizeof(*cper_record)) {
        FWK_LOG_WARN(
            "provided buffer %zu is smaller then expected %zu",
            params.buffer_size,
            sizeof(*cper_record));
        return CPER_ERR_NOSPC;
    }

    if (params.error_records == NULL) {
        FWK_LOG_WARN("error_records is NULL");
        return CPER_ERR_INVAL;
    }

    if (params.type >= CPER_TYPE_COUNT) {
        FWK_LOG_WARN("type is not supported");
        return CPER_ERR_UNSUPPORTED;
    }

    if (((params.type == CPER_TYPE_ARM_PROCESSOR) &&
         (params.num_error_records !=
          CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT)) ||
        ((params.type == CPER_TYPE_ARM_RAS_NODE) &&
         (params.num_error_records != CPER_RAS_NODE_ERROR_REGISTERS_COUNT))) {
        FWK_LOG_WARN("invalid number records count");
        return CPER_ERR_INVAL;
    }

    if ((params.error_records[ARM_RAS_ERROR_REG_INDEX_STATUS] &
         ARM_RAS_ERROR_REG_STATUS_VALID_MASK) == 0x00) {
        FWK_LOG_WARN("error is not valid");
        return CPER_ERR_STATUS_REG_INVALID;
    }

    cper_record = (cper_record_t *)params.buffer;

    memset(cper_record, 0, sizeof(*cper_record));

    ret = generate_cper_header(
        cper_record,
        params.type,
        params.error_records,
        params.num_error_records);
    if (ret != CPER_SUCCESS) {
        FWK_LOG_WARN("generate_cper_header failed ret=%d", ret);
        return ret;
    }

    ret = generate_cper_section_descriptor(cper_record, params.type);
    if (ret != CPER_SUCCESS) {
        FWK_LOG_WARN("generate_cper_section_descriptor failed ret=%d", ret);
        return CPER_ERR_INVAL;
    }

    switch (params.type) {
    case CPER_TYPE_ARM_PROCESSOR:
        return cper_generate_armcpu(
            cper_record,
            params.error_records,
            params.num_error_records,
            params.power_status);

    case CPER_TYPE_ARM_RAS_NODE:
        return cper_generate_ras_node(
            cper_record,
            params.error_records,
            params.num_error_records,
            params.record_id,
            params.component_type);

    default:
        FWK_LOG_WARN("unsuported CPER type provided");
        return CPER_ERR_UNSUPPORTED;
    }
}

static int32_t generate_cper_header(
    cper_record_t *cper_record,
    const cper_type_t type,
    const uint64_t *error_records,
    const size_t num_error_records)
{
    cper_record->cper_header.record_header.signature =
        CPER_HEADER_SIGNATURE_START;
    cper_record->cper_header.record_header.revision = CPER_REVISION;
    cper_record->cper_header.record_header.signature_end =
        CPER_HEADER_SIGNATURE_END;
    cper_record->cper_header.record_header.section_count = CPER_SECTION_MAX;
    cper_record->cper_header.record_header.record_id =
        __atomic_add_fetch(&grecord_id, 1, __ATOMIC_SEQ_CST);

    cper_record->cper_header.record_header.error_severity =
        cper_status_severity_to_cper_severity(
            type, error_records[ARM_RAS_ERROR_REG_INDEX_STATUS]);

    cper_record->cper_header.record_header.validation_bits =
        ((1 << CPER_HEADER_VALIDATION_BITS_TIMESTAMP_ID_VALID) |
         (1 << CPER_HEADER_VALIDATION_BITS_PARTITION_ID_VALID) |
         (1 << CPER_HEADER_VALIDATION_BITS_PLATFORM_ID_VALID));

    cper_record->cper_header.record_header.record_length =
        (type == CPER_TYPE_ARM_RAS_NODE) ?
        (sizeof(cper_header_t) + offsetof(arm_ras_node_section_t, aux_data)) :
        (sizeof(cper_header_t) +
         offsetof(arm_process_error_section_t, context));

    cper_record->cper_header.record_header.timestamp = fwk_time_current();

    memcpy(
        cper_record->cper_header.record_header.platform_id,
        cper_platform_id,
        CPER_UUID_SIZE);
    memcpy(
        cper_record->cper_header.record_header.partition_id,
        cper_partition_id,
        CPER_UUID_SIZE);
    memcpy(
        cper_record->cper_header.record_header.creator_id,
        cper_creator_id,
        CPER_UUID_SIZE);
    memcpy(
        cper_record->cper_header.record_header.notify_type,
        cper_notify_type_pei,
        CPER_UUID_SIZE); /* we receive notification as an interrupt */

    cper_record->cper_header.record_header.flags =
        CPER_HW_ERROR_FLAGS_UNKNOWN; /* Any other scenario we will set this
                                        field to Zero  */
    cper_record->cper_header.record_header.persistence_info = 0;

    return CPER_SUCCESS;
}

static int32_t generate_cper_section_descriptor(
    cper_record_t *cper_record,
    cper_type_t type)
{
    cper_record->cper_header.section_desc[0].section_offset =
        sizeof(cper_header_t);
    cper_record->cper_header.section_desc[0].revision = CPER_REVISION;
    /* according to
     * https://confluence.arm.com/display/~rajreg01/Definition+of+Common+Platform+Error+Record+(CPER)+in+compliance+with+OCP's+RAS+API+specification
     */
    cper_record->cper_header.section_desc[0].validation_bits = 0;
    cper_record->cper_header.section_desc[0].flags = 0;

    switch (type) {
    case CPER_TYPE_ARM_PROCESSOR:
        cper_record->cper_header.section_desc[0].section_length =
            offsetof(arm_process_error_section_t, context);
        memcpy(
            cper_record->cper_header.section_desc[0].section_type,
            cper_section_type_arm_cpu,
            CPER_UUID_SIZE);
        break;
    case CPER_TYPE_ARM_RAS_NODE:
        cper_record->cper_header.section_desc[0].section_length =
            offsetof(arm_ras_node_section_t, aux_data);
        memcpy(
            cper_record->cper_header.section_desc[0].section_type,
            cper_section_type_arm_system_ip,
            CPER_UUID_SIZE);
        break;
    default:
        return CPER_ERR_INVAL;
    }
    cper_record->cper_header.section_desc[0].section_severity =
        cper_record->cper_header.record_header.error_severity;
    memset(cper_record->cper_header.section_desc[0].fru_id, 0, CPER_UUID_SIZE);
    memset(
        cper_record->cper_header.section_desc[0].fru_text,
        0,
        CPER_FRU_TEXT_SIZE);

    return CPER_SUCCESS;
}

static uint8_t cper_status_severity_to_cper_severity(
    cper_type_t type,
    uint64_t error_status_reg)
{
    switch (type) {
    case CPER_TYPE_ARM_PROCESSOR:
    case CPER_TYPE_ARM_RAS_NODE: {
        if (((error_status_reg & ARM_ERROR_STATUS_CE_MASK) >>
             ARM_ERROR_STATUS_CE_BIT) == ARM_ERROR_STATUS_CE_SOME) {
            return CPER_ERROR_SEVERITY_CORRECTED;
        }

        if (((error_status_reg & ARM_ERROR_STATUS_DE_MASK) >>
             ARM_ERROR_STATUS_DE_BIT) != ARM_ERROR_STATUS_DE_DEFERRED) {
            return CPER_ERROR_SEVERITY_RECOVERABLE;
        }

        if (((error_status_reg & ARM_ERROR_STATUS_UE_MASK) >>
             ARM_ERROR_STATUS_UE_BIT) != ARM_ERROR_STATUS_UE_CORRECTED) {
            if ((((error_status_reg & ARM_ERROR_STATUS_UET_MASK) >>
                  ARM_ERROR_STATUS_UET_BIT) == ARM_ERROR_STATUS_UET_UEO) ||
                (((error_status_reg & ARM_ERROR_STATUS_UET_MASK) >>
                  ARM_ERROR_STATUS_UET_BIT) == ARM_ERROR_STATUS_UET_UER)) {
                return CPER_ERROR_SEVERITY_RECOVERABLE;
            }
        }

        return CPER_ERROR_SEVERITY_FATAL;
    } break;
    default:
        FWK_LOG_WARN("type not supported failed ret=%d", type);
        break;
    }

    return CPER_ERROR_SEVERITY_UNKNOWN;
}
