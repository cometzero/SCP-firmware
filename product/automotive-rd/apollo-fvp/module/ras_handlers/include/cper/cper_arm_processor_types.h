/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef CPER_ARM_PROCESS_TYPES_H
#define CPER_ARM_PROCESS_TYPES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the structure definitions are based on
 * https://uefi.org/specs/UEFI/2.10/Apx_N_Common_Platform_Error_Record.html */
#define CPER_ARM_PROCESSOR_ERROR_INFO_VERSION         UINT8_C(0x00)
#define CPER_ARM_PROCESSOR_ERROR_INFO_MULTIPLE_SINGLE UINT16_C(0x00)
#define CPER_ARM_PROCESSOR_ERROR_INFO_FLAGS_NONE      UINT8_C(0x00)
#define CPER_ARM_PROCESSOR_ERROR_REGISTERS_COUNT      UINT8_C(0x08)
#define CPER_ARM_PROCESSOR_CONTEXT_INFO_NUM           UINT8_C(0x00)

/* N.2.4.4. ARM Processor Error Section - Validation bits */
typedef enum proc_error_validation_bits {
    PROC_ERROR_VALIDATION_BITS_MPIDR_VALID_BIT = 0x00,
    PROC_ERROR_VALIDATION_BITS_ERROR_AFFINITY_LEVEL_VALID_BIT,
    PROC_ERROR_VALIDATION_BITS_RUNNING_STATE_VALID_BIT,
    PROC_ERROR_VALIDATION_BITS_VENDOR_SPECIFIC_INFO_VALID_BIT
} proc_error_validation_bits_t;

/* N.2.4.4.1. ARM Processor Error Information - Validation bit */
typedef enum error_info_validation_bits {
    ERROR_INFO_VALIDATION_BITS_MULTIPE_ERROR_COUNT_VALID_BIT = 0x00,
    ERROR_INFO_VALIDATION_BITS_FLAGS_VALID_BIT,
    ERROR_INFO_VALIDATION_BITS_ERROR_INFO_VALiD_BIT,
    ERROR_INFO_VALIDATION_BITS_VIRTUAL_FAULT_ADDRESS_BIT,
    ERROR_INFO_VALIDATION_BITS_PHYSICAL_FAULT_ADDRESS_BIT
} error_info_validation_bits_t;

/* N.2.4.4.1. ARM Processor Error Information - Types */
typedef enum proc_error_info_type_bits {
    PROC_ERROR_INFO_TYPE_CACHE_BIT = 0x00,
    PROC_ERROR_INFO_TYPE_TLB_BIT,
    PROC_ERROR_INFO_TYPE_BUS_BIT,
    PROC_ERROR_INFO_TYPE_UARCH_BIT

} proc_error_info_type_bits_t;

typedef enum proc_err_status_serr {
    PROC_ERR_STATUS_SERR_NO_ERROR = 0x00,
    PROC_ERR_STATUS_SERR_INTERNAL_MEM_DATA = 0x02,
    PROC_ERR_STATUS_SERR_ASSOC_MEM_DATA = 0x06,
    PROC_ERR_STATUS_SERR_ASSOC_MEM_ADDR_CTRL = 0x07,
    PROC_ERR_STATUS_SERR_TLB_DATA = 0x08,
    PROC_ERR_STATUS_SERR_TLB_ADDR_CTRL = 0x09,
    PROC_ERR_STATUS_SERR_COMPLETER_ERROR_RESPONSE = 0x12,
    PROC_ERR_STATUS_SERR_DEFERRED_ERROR_PASS_THROUGH = 0x18,
} proc_err_status_serr_t;

typedef enum proc_err_status_ierr {
    PROC_ERR_STATUS_IERR_DSIDE = 0x00,
    PROC_ERR_STATUS_IERR_VECTOR_UNIT = 0x01,
    PROC_ERR_STATUS_IERR_MMU = 0x02,
    PROC_ERR_STATUS_IERR_LEVEL_2 = 0x03,
    PROC_ERR_STATUS_IERR_GIC_CPU_INTERFACE = 0x04,
    PROC_ERR_STATUS_IERR_DEBUG_TRACE = 0x05,
    PROC_ERR_STATUS_IERR_ISIDE = 0x06,
    PROC_ERR_STATUS_IERR_DECODE = 0x07,
    PROC_ERR_STATUS_IERR_RENAME = 0x08,
    PROC_ERR_STATUS_IERR_COMMIT = 0x09,
    PROC_ERR_STATUS_IERR_ISSUE = 0x0A,
    PROC_ERR_STATUS_IERR_IEXECUTE = 0x0B,
    PROC_ERR_STATUS_IERR_AXIS_BRIDGE = 0x0C,
} proc_err_status_ierr_t;

#define PROC_ERR_STATUS_SERR_TFP   UINT8_C(0x1A)
#define PROC_ERR_STATUS_IERR_MASK  UINT64_C(0x1F)
#define PROC_ERR_STATUS_SERR_MASK  UINT64_C(0x1F)
#define PROC_ERR_STATUS_IERR_SHIFT UINT8_C(0x08)
#define PROC_ERR_STATUS_DE_MASK    (UINT64_C(0x1) << 23)
#define PROC_ERR_STATUS_CE_MASK    (UINT64_C(0x3) << 24)
#define PROC_ERR_STATUS_UC_MASK    (UINT64_C(0x1) << 29)

#define PROC_ERR_STATUS_IERR(status) \
    (((status) >> PROC_ERR_STATUS_IERR_SHIFT) & PROC_ERR_STATUS_IERR_MASK)

#define PROC_ERR_STATUS_SERR(status) ((status)&PROC_ERR_STATUS_SERR_MASK)

typedef enum proc_misc_unit {
    PROC_MISC_UNIT_INVALID = 0x00,
    PROC_MISC_UNIT_L1_INSTRUCTION_CACHE = 0x01,
    PROC_MISC_UNIT_L2_TLB = 0x02,
    PROC_MISC_UNIT_L1_DATA_CACHE = 0x04,
    PROC_MISC_UNIT_L2_CACHE = 0x08,
} proc_misc_unit_t;

/* https://developer.arm.com/documentation/109798/0000/External-registers/R
    egisters-accessed-over-the-utility-bus/External-cluster-PPU-registers-summary/PPU-PWSR--Power-Status-Register
 */
#define PROC_PPU_POWER_STATUS_OFF     0x00
#define PROC_PPU_POWER_STATUS_EMU_OFF 0x01
#define PROC_PPU_POWER_STATUS_ON      0x08

#pragma pack(push, 1)

/* UEFI Appendix N.2.4.4 */
typedef union arm_cache_error_structure {
    uint64_t raw; /* offset 0 */
    struct {
        uint64_t validation_bits : 16; /* bits 15:0 */
        uint64_t transaction_type : 2; /* bits 17:16 */
        uint64_t operation : 4; /* bits 21:18 */
        uint64_t level : 3; /* bits 24:22 */
        uint64_t processor_context_corrupt : 1; /* bit 25 */
        uint64_t corrected : 1; /* bit 26 */
        uint64_t precise_pc : 1; /* bit 27 */
        uint64_t restartable_pc : 1; /* bit 28 */
        uint64_t reserved : 35; /* bits 63:29 */
    } bits;
} arm_cache_error_structure_t;

/* UEFI Appendix N.2.4.4.1. */
typedef union arm_tlb_error_structure {
    uint64_t raw; /* offset 0 */
    struct {
        uint64_t validation_bits : 16; /* bits 15:0 */
        uint64_t transaction_type : 2; /* bits 17:16 */
        uint64_t operation : 4; /* bits 21:18 */
        uint64_t level : 3; /* bits 24:22 */
        uint64_t processor_context_corrupt : 1; /* bit 25 */
        uint64_t corrected : 1; /* bit 26 */
        uint64_t precise_pc : 1; /* bit 27 */
        uint64_t restartable_pc : 1; /* bit 28 */
        uint64_t reserved : 35; /* bits 63:29 */
    } bits;
} arm_tlb_error_structure_t;

/* UEFI Appendix N.2.4.4.1. */
typedef union arm_bus_error_structure {
    uint64_t raw; /* offset 0 */
    struct {
        uint64_t validation_bits : 16; /* bits 15:0 */
        uint64_t transaction_type : 2; /* bits 17:16 */
        uint64_t operation : 4; /* bits 21:18 */
        uint64_t level : 3; /* bits 24:22 */
        uint64_t processor_context_corrupt : 1; /* bit 25 */
        uint64_t corrected : 1; /* bit 26 */
        uint64_t precise_pc : 1; /* bit 27 */
        uint64_t restartable_pc : 1; /* bit 28 */
        uint64_t participation_type : 2; /* bits 30:29 */
        uint64_t timeout : 1; /* bit 31 */
        uint64_t address_space : 2; /* bits 33:32 */
        uint64_t memory_attributes : 9; /* bits 42:34 */
        uint64_t access_mode : 1; /* bit 43 */
        uint64_t reserved : 20; /* bits 63:44 */
    } bits;
} arm_bus_error_structure_t;

typedef union arm_processor_error_information {
    uint64_t raw; /* offset 0 */
    arm_cache_error_structure_t cache; /* offset 8 */
    arm_tlb_error_structure_t
        tlb; /* offset 8 + sizeof(arm_cache_error_structure_t) */
    arm_bus_error_structure_t bus; /* offset 0 */
} arm_processor_error_information_t;

typedef struct arm_processor_error_info {
    uint8_t version; /* offset 0 */
    uint8_t length; /* offset 1 */
    uint16_t validation_bits; /* offset 2 */
    uint8_t type; /* offset 4 */
    uint16_t multiple_error; /* offset 5 */
    uint8_t flags; /* offset 7 */
    arm_processor_error_information_t arm_proc_error_info; /* offset 8 */
    uint64_t virtual_fault_address; /* offset 16 */
    uint64_t physical_fault_address; /* offset 24 */
} arm_processor_error_info_t;

typedef struct armv8_aarch64_gprs {
    uint64_t x0; /* offset 0 */
    uint64_t x1; /* offset 8 */
    uint64_t x2; /* offset 16 */
    uint64_t x3; /* offset 24 */
    uint64_t x4; /* offset 32 */
    uint64_t x5; /* offset 40 */
    uint64_t x6; /* offset 48 */
    uint64_t x7; /* offset 56 */
    uint64_t x8; /* offset 64 */
    uint64_t x9; /* offset 72 */
    uint64_t x10; /* offset 80 */
    uint64_t x11; /* offset 88 */
    uint64_t x12; /* offset 96 */
    uint64_t x13; /* offset 104 */
    uint64_t x14; /* offset 112 */
    uint64_t x15; /* offset 120 */
    uint64_t x16; /* offset 128 */
    uint64_t x17; /* offset 136 */
    uint64_t x18; /* offset 144 */
    uint64_t x19; /* offset 152 */
    uint64_t x20; /* offset 160 */
    uint64_t x21; /* offset 168 */
    uint64_t x22; /* offset 176 */
    uint64_t x23; /* offset 184 */
    uint64_t x24; /* offset 192 */
    uint64_t x25; /* offset 200 */
    uint64_t x26; /* offset 208 */
    uint64_t x27; /* offset 216 */
    uint64_t x28; /* offset 224 */
    uint64_t x29; /* offset 232 */
    uint64_t x30; /* offset 240 */
    uint64_t sp; /* offset 248 */
} armv8_aarch64_gprs_t;

typedef struct armv8_aarch64_el1 {
    uint64_t elr_el1; /* offset 0 */
    uint64_t esr_el1; /* offset 8 */
    uint64_t far_el1; /* offset 16 */
    uint64_t isr_el1; /* offset 24 */
    uint64_t mair_el1; /* offset 32 */
    uint64_t midr_el1; /* offset 40 */
    uint64_t mpidr_el1; /* offset 48 */
    uint64_t sctlr_el1; /* offset 56 */
    uint64_t sp_el0; /* offset 64 */
    uint64_t sp_el1; /* offset 72 */
    uint64_t spsr_el1; /* offset 80 */
    uint64_t tcr_el1; /* offset 88 */
    uint64_t tpidr_el0; /* offset 96 */
    uint64_t tpidr_el1; /* offset 104 */
    uint64_t tpidrro_el0; /* offset 112 */
    uint64_t ttbr0_el1; /* offset 120 */
    uint64_t ttbr1_el1; /* offset 128 */
} armv8_aarch64_el1_t;

typedef struct armv8_aarch64_el2 {
    uint64_t elr_el2; /* offset 0 */
    uint64_t esr_el2; /* offset 8 */
    uint64_t far_el2; /* offset 16 */
    uint64_t hacr_el2; /* offset 24 */
    uint64_t hcr_el2; /* offset 32 */
    uint64_t hpfar_el2; /* offset 40 */
    uint64_t mair_el2; /* offset 48 */
    uint64_t sctlr_el2; /* offset 56 */
    uint64_t sp_el2; /* offset 64 */
    uint64_t spsr_el2; /* offset 72 */
    uint64_t tcr_el2; /* offset 80 */
    uint64_t tpidr_el2; /* offset 88 */
    uint64_t ttbr0_el2; /* offset 96 */
    uint64_t vtcr_el2; /* offset 104 */
    uint64_t vttbr_el2; /* offset 112 */
} armv8_aarch64_el2_t;

typedef struct armv8_aarch64_el3 {
    uint64_t elr_el3; /* offset 0 */
    uint64_t esr_el3; /* offset 8 */
    uint64_t far_el3; /* offset 16 */
    uint64_t mair_el3; /* offset 24 */
    uint64_t sctlr_el3; /* offset 32 */
    uint64_t sp_el3; /* offset 40 */
    uint64_t spsr_el3; /* offset 48 */
    uint64_t tcr_el3; /* offset 56 */
    uint64_t tpidr_el3; /* offset 64 */
    uint64_t ttbr0_el3; /* offset 72 */
} armv8_aarch64_el3_t;

typedef struct arm_misc_context_register {
    uint16_t mrs_encoding; /* offset 0 */
    uint64_t value; /* offset 2 */
} arm_misc_context_register_t;

typedef union arm_processor_context_register_array {
    armv8_aarch64_gprs_t aarch64_gprs; /* type 4 */
    armv8_aarch64_el1_t aarch64_el1; /* type 5 */
    armv8_aarch64_el2_t aarch64_el2; /* type 6 */
    armv8_aarch64_el3_t aarch64_el3; /* type 7 */
    arm_misc_context_register_t amisc[1]; /* type 8 */
} arm_processor_context_register_array_t;

/* UEFI Appending N.2.4.4.2 - Currently not supported in the implementation ,
 * will be set to 0 */
typedef struct arm_processor_context_info {
    uint16_t version; /* offset 0 */
    uint16_t register_context_type; /* offset 2 */
    uint32_t register_array_size; /* offset 4 */
    arm_processor_context_register_array_t regs[1]; /* offset 8 */
} arm_processor_context_info_t;

typedef struct arm_process_error_section {
    uint32_t validation_bits; /* offset 0 */
    uint16_t err_info_num; /* offset 4 */
    uint16_t context_info_num; /* offset 6 */
    uint32_t section_length; /* offset 8 */
    uint8_t error_affinity_level; /* offset 12 */
    uint8_t reserved[3]; /* offset 13 */
    uint64_t mpidr_el1; /* offset 16 */
    uint64_t midr_el1; /* offset 24 */
    uint32_t running_state; /* offset 32 */
    uint32_t psci_state; /* offset 36 */
    arm_processor_error_info_t error_info; /* offset 40 */
    arm_processor_context_info_t context;
    /* vendor specific error info */
} arm_process_error_section_t;

#pragma pack(pop)

#ifdef __cplusplus
}
#endif

#endif /* CPER_ARM_PROCESS_TYPES_H */
