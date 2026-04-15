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

#include <stdbool.h>
#include <stdint.h>

#define PROC_ERR_STATUS_AV_MASK (UINT64_C(0x1) << 31)

static int32_t cper_generate_arm_processor_error_info(
    cper_record_t *cper_record,
    const uint64_t *error_records,
    const size_t num_error_records);

static int32_t cper_generate_arm_context_info(
    cper_record_t *cper_record,
    const uint64_t *error_records,
    const size_t num_error_records);

static int32_t cper_generate_arm_error_info_cache(
    cper_record_t *cper_record,
    const uint64_t *error_records);

static int32_t cper_generate_arm_error_info_tlb(
    cper_record_t *cper_record,
    const uint64_t *error_records);

static int32_t cper_generate_arm_error_info_bus(
    cper_record_t *cper_record,
    const uint64_t *error_records);

static uint8_t cper_get_arm_processor_error_type(uint64_t err_status);

static bool unit_to_transaction_type(uint8_t unit, uint8_t *transaction_type);

int32_t cper_generate_armcpu(
    cper_record_t *cper_record,
    const uint64_t *error_records,
    const size_t num_error_records,
    cper_type_t type,
    const uint8_t power_status)

{
    if (num_error_records != CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT) {
        FWK_LOG_WARN(
            "number of error records %zu is smaller then expected %d",
            num_error_records,
            CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT);
        return CPER_ERR_INVAL;
    }

    cper_record->arm_process_error_section.validation_bits =
        (1 << PROC_ERROR_VALIDATION_BITS_RUNNING_STATE_VALID_BIT);
    cper_record->arm_process_error_section.err_info_num = CPER_SECTION_MAX;
    cper_record->arm_process_error_section.context_info_num =
        CPER_ARM_PROCESSOR_CONTEXT_INFO_NUM;
    cper_record->arm_process_error_section.section_length =
        offsetof(arm_process_error_section_t, context);
    cper_record->arm_process_error_section.error_affinity_level = 0; /* TODO */

    if (type == CPER_TYPE_ARMCPU_A720AE) /* not supported on Cortex A720AE*/
    {
        cper_record->arm_process_error_section.mpidr_el1 = 0;
        cper_record->arm_process_error_section.midr_el1 = 0;
    }

    if (power_status == PROC_PPU_POWER_STATUS_ON) {
        cper_record->arm_process_error_section.running_state = 0x01;
        cper_record->arm_process_error_section.psci_state = 0x0;
    } else if (
        (power_status == PROC_PPU_POWER_STATUS_OFF) ||
        (power_status == PROC_PPU_POWER_STATUS_EMU_OFF)) {
        cper_record->arm_process_error_section.running_state = 0x0;
        cper_record->arm_process_error_section.psci_state = 0x0;
    } else {
        cper_record->arm_process_error_section.running_state = 0x0;
        cper_record->arm_process_error_section.psci_state = 0x1;
    }

    cper_generate_arm_context_info(
        cper_record, error_records, num_error_records);

    return cper_generate_arm_processor_error_info(
        cper_record, error_records, num_error_records);
}

static int32_t cper_generate_arm_processor_error_info(
    cper_record_t *cper_record,
    const uint64_t *error_records,
    const size_t num_error_records)
{
    uint8_t status_reg_serr_bits;

    cper_record->arm_process_error_section.error_info.version =
        CPER_ARM_PROCESSOR_ERROR_INFO_VERSION;
    cper_record->arm_process_error_section.error_info.length =
        sizeof(arm_processor_error_info_t);
    cper_record->arm_process_error_section.error_info.validation_bits =
        (1 << ERROR_INFO_VALIDATION_BITS_MULTIPE_ERROR_COUNT_VALID_BIT);

    if ((error_records[ARM_RAS_ERROR_REG_INDEX_STATUS] &
         PROC_ERR_STATUS_AV_MASK) != 0U) {
        cper_record->arm_process_error_section.error_info.validation_bits |=
            (1 << ERROR_INFO_VALIDATION_BITS_PHYSICAL_FAULT_ADDRESS_BIT);
    }

    cper_record->arm_process_error_section.error_info.type =
        cper_get_arm_processor_error_type(
            error_records[ARM_RAS_ERROR_REG_INDEX_STATUS]);
    cper_record->arm_process_error_section.error_info.multiple_error =
        CPER_ARM_PROCESSOR_ERROR_INFO_MULTIPLE_SINGLE;
    cper_record->arm_process_error_section.error_info.flags =
        CPER_ARM_PROCESSOR_ERROR_INFO_FLAGS_NONE;
    cper_record->arm_process_error_section.error_info.virtual_fault_address = 0;
    cper_record->arm_process_error_section.error_info.physical_fault_address =
        error_records[ARM_RAS_ERROR_REG_INDEX_ADDR];

    status_reg_serr_bits = error_records[ARM_RAS_ERROR_REG_INDEX_STATUS] & 0x1f;

    switch (status_reg_serr_bits) {
    case PROC_ERR_STATUS_SERR_NO_ERROR:
        return CPER_SUCCESS;

    /* cache errors */
    case PROC_ERR_STATUS_SERR_INTERNAL_MEM_DATA:
    case PROC_ERR_STATUS_SERR_ASSOC_MEM_DATA:
    case PROC_ERR_STATUS_SERR_ASSOC_MEM_ADDR_CTRL:
        return cper_generate_arm_error_info_cache(cper_record, error_records);
    /* tlb error */
    case PROC_ERR_STATUS_SERR_TLB_DATA:
    case PROC_ERR_STATUS_SERR_TLB_ADDR_CTRL:
        return cper_generate_arm_error_info_tlb(cper_record, error_records);
    /* bus error */
    case PROC_ERR_STATUS_SERR_COMPLETER_ERROR_RESPONSE:
    case PROC_ERR_STATUS_SERR_DEFERRED_ERROR_PASS_THROUGH:
        return cper_generate_arm_error_info_bus(cper_record, error_records);
    }

    return CPER_SUCCESS;
}

static int32_t cper_generate_arm_context_info(
    cper_record_t *cper_record,
    const uint64_t *error_records,
    const size_t num_error_records)
{
    /* Currnetly not supported - STUB */
    return CPER_SUCCESS;
}

static uint8_t cper_get_arm_processor_error_type(uint64_t err_status)
{
    switch (PROC_ERR_STATUS_SERR(err_status)) {
    case PROC_ERR_STATUS_SERR_NO_ERROR:
        return (1 << PROC_ERROR_INFO_TYPE_UARCH_BIT);

    case PROC_ERR_STATUS_SERR_INTERNAL_MEM_DATA:
    case PROC_ERR_STATUS_SERR_ASSOC_MEM_DATA:
    case PROC_ERR_STATUS_SERR_ASSOC_MEM_ADDR_CTRL:
        return (1 << PROC_ERROR_INFO_TYPE_CACHE_BIT);

    case PROC_ERR_STATUS_SERR_TLB_DATA:
    case PROC_ERR_STATUS_SERR_TLB_ADDR_CTRL:
        return (1 << PROC_ERROR_INFO_TYPE_TLB_BIT);

    case PROC_ERR_STATUS_SERR_COMPLETER_ERROR_RESPONSE:
    case PROC_ERR_STATUS_SERR_DEFERRED_ERROR_PASS_THROUGH:
        return (1 << PROC_ERROR_INFO_TYPE_BUS_BIT);

    case PROC_ERR_STATUS_SERR_TFP:
        break;

    default:
        return (1 << PROC_ERROR_INFO_TYPE_UARCH_BIT);
    }

    if (PROC_ERR_STATUS_SERR(err_status) == PROC_ERR_STATUS_SERR_TFP) {
        switch (PROC_ERR_STATUS_IERR(err_status)) {
        case PROC_ERR_STATUS_IERR_DSIDE:
        case PROC_ERR_STATUS_IERR_LEVEL_2:
        case PROC_ERR_STATUS_IERR_ISIDE:
            return (1 << PROC_ERROR_INFO_TYPE_CACHE_BIT);

        case PROC_ERR_STATUS_IERR_MMU:
            return (1 << PROC_ERROR_INFO_TYPE_TLB_BIT);

        case PROC_ERR_STATUS_IERR_GIC_CPU_INTERFACE:
        case PROC_ERR_STATUS_IERR_AXIS_BRIDGE:
            return (1 << PROC_ERROR_INFO_TYPE_BUS_BIT);

        default:
            return (1 << PROC_ERROR_INFO_TYPE_UARCH_BIT);
        }
    }

    return (1 << PROC_ERROR_INFO_TYPE_UARCH_BIT);
}

/* helper functions */
static bool unit_to_transaction_type(uint8_t unit, uint8_t *transaction_type)
{
    switch (unit) {
    case PROC_MISC_UNIT_INVALID:
        return false;
    case PROC_MISC_UNIT_L1_INSTRUCTION_CACHE:
        *transaction_type = 0x00; /* instruction */
        return true;
    case PROC_MISC_UNIT_L1_DATA_CACHE:
        *transaction_type = 0x01; /* data access */
        return true;
    case PROC_MISC_UNIT_L2_TLB:
    case PROC_MISC_UNIT_L2_CACHE:
        *transaction_type = 0x02; /* generic */
        return true;
    default:
        return false;
    }
}

static int32_t cper_generate_arm_error_info_cache(
    cper_record_t *cper_record,
    const uint64_t *error_records)
{
    arm_processor_error_information_t *arm_proc_error_info =
        &cper_record->arm_process_error_section.error_info.arm_proc_error_info;
    uint64_t misc0_reg = error_records[ARM_RAS_ERROR_REG_INDEX_MISC_0];
    uint64_t status_reg = error_records[ARM_RAS_ERROR_REG_INDEX_STATUS];
    uint8_t unit = (uint8_t)(misc0_reg & 0xF);
    uint8_t transaction_type;

    if (unit_to_transaction_type(unit, &transaction_type)) {
        arm_proc_error_info->cache.bits.validation_bits |=
            0x01; /* Transaction Type Valid */
        arm_proc_error_info->cache.bits.transaction_type = transaction_type;
    }

    if ((unit == PROC_MISC_UNIT_L1_INSTRUCTION_CACHE) ||
        (unit == PROC_MISC_UNIT_L1_DATA_CACHE)) {
        arm_proc_error_info->cache.bits.validation_bits |=
            0x04; /* level Valid */
        arm_proc_error_info->cache.bits.level = 1;
    } else if (unit == PROC_MISC_UNIT_L2_CACHE) {
        arm_proc_error_info->cache.bits.validation_bits |=
            0x04; /* level Valid */
        arm_proc_error_info->cache.bits.level = 2;
    }

    arm_proc_error_info->cache.bits.validation_bits |=
        0x10; /* corrected valid */
    arm_proc_error_info->cache.bits.corrected =
        (((status_reg & PROC_ERR_STATUS_CE_MASK) >> 24) == 0x02);

    arm_proc_error_info->cache.bits.validation_bits |=
        0x40; /* restartable valid */
    arm_proc_error_info->cache.bits.restartable_pc =
        (((status_reg >> 20) & 0x03) >= 0x02);

    return CPER_SUCCESS;
}

static int32_t cper_generate_arm_error_info_tlb(
    cper_record_t *cper_record,
    const uint64_t *error_records)
{
    arm_processor_error_information_t *arm_proc_error_info =
        &cper_record->arm_process_error_section.error_info.arm_proc_error_info;
    uint64_t misc0_reg = error_records[ARM_RAS_ERROR_REG_INDEX_MISC_0];
    uint64_t status_reg = error_records[ARM_RAS_ERROR_REG_INDEX_STATUS];
    uint8_t unit = (uint8_t)(misc0_reg & 0xF);
    uint8_t transaction_type;

    if (unit_to_transaction_type(unit, &transaction_type) &&
        (unit == PROC_MISC_UNIT_L2_TLB)) {
        arm_proc_error_info->tlb.bits.validation_bits |=
            0x01; /* Transaction Type Valid */
        arm_proc_error_info->tlb.bits.transaction_type = transaction_type;
    } else {
        arm_proc_error_info->tlb.bits.transaction_type = 0x02; /* generic */
    }

    if (unit == PROC_MISC_UNIT_L2_TLB) {
        arm_proc_error_info->tlb.bits.validation_bits |= 0x04; /* Level Valid */
        arm_proc_error_info->tlb.bits.level = 2;
    }

    arm_proc_error_info->tlb.bits.validation_bits |= 0x10; /* corrected valid */
    arm_proc_error_info->tlb.bits.corrected =
        (((status_reg & PROC_ERR_STATUS_CE_MASK) >> 24) == 0x02);

    arm_proc_error_info->tlb.bits.validation_bits |=
        0x40; /* restartable valid */
    arm_proc_error_info->tlb.bits.restartable_pc =
        (((status_reg >> 20) & 0x03) >= 0x02);

    return CPER_SUCCESS;
}

static int32_t cper_generate_arm_error_info_bus(
    cper_record_t *cper_record,
    const uint64_t *error_records)
{
    arm_processor_error_information_t *arm_proc_error_info =
        &cper_record->arm_process_error_section.error_info.arm_proc_error_info;
    uint64_t status_reg = error_records[ARM_RAS_ERROR_REG_INDEX_STATUS];

    arm_proc_error_info->bus.bits.validation_bits |=
        0x01; /* Transaction Type Valid */
    arm_proc_error_info->bus.bits.transaction_type = 0x02; /* generic */

    arm_proc_error_info->bus.bits.validation_bits |= 0x10; /* corrected valid */
    arm_proc_error_info->bus.bits.corrected =
        (((status_reg & PROC_ERR_STATUS_CE_MASK) >> 24) == 0x02);

    arm_proc_error_info->bus.bits.validation_bits |=
        0x40; /* restartable valid */
    arm_proc_error_info->bus.bits.restartable_pc =
        (((status_reg >> 20) & 0x03) >= 0x02);

    return CPER_SUCCESS;
}
