/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef CPER_TYPES_H
#define CPER_TYPES_H

#include "cper_arm_processor_types.h"
#include "cper_arm_ras_node_types.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the values are based on
https://confluence.arm.com/display/~rajreg01/Definition+of+Common+Platform+Error+Record+(CPER)+in+compliance+with+OCP's+RAS+API+specification*/
#define CPER_HEADER_SIGNATURE_START        UINT32_C(0x43504552)
#define CPER_HEADER_SIGNATURE_END          UINT32_C(0xFFFFFFFF)
#define CPER_ARM_RAS_NODE_SECTION_REVISION UINT32_C(0x00000001)
#define CPER_REVISION_MINOR                UINT8_C(0x01)
#define CPER_REVISION_MAJOR                UINT8_C(0x01)
#define CPER_REVISION \
    ((uint16_t)((CPER_REVISION_MAJOR << 8) | CPER_REVISION_MINOR))

#define CPER_SECTION_MAX \
    UINT8_C(1) /* Currently only one section is supported per CPER record */
#define CPER_UUID_SIZE     UINT8_C(16)
#define CPER_FRU_TEXT_SIZE UINT8_C(20)

/* error status register error bits */

#define ARM_ERROR_STATUS_UET_BIT  20
#define ARM_ERROR_STATUS_UET_MASK (0x3 << ARM_ERROR_STATUS_UET_BIT)

#define ARM_ERROR_STATUS_DE_BIT  23
#define ARM_ERROR_STATUS_DE_MASK (0x1 << ARM_ERROR_STATUS_DE_BIT)

#define ARM_ERROR_STATUS_CE_BIT  24
#define ARM_ERROR_STATUS_CE_MASK (0x3 << ARM_ERROR_STATUS_CE_BIT)

#define ARM_ERROR_STATUS_UE_BIT  29
#define ARM_ERROR_STATUS_UE_MASK (0x1 << ARM_ERROR_STATUS_UE_BIT)

#define ARM_ERROR_STATUS_CE_NONE 0x00
#define ARM_ERROR_STATUS_CE_SOME 0x02

/* error status register values */
#define ARM_ERROR_STATUS_DE_DEFERRED  0x00
#define ARM_ERROR_STATUS_UE_CORRECTED 0x00
#define ARM_ERROR_STATUS_UET_UC       0x00
#define ARM_ERROR_STATUS_UET_UEU      0x01
#define ARM_ERROR_STATUS_UET_UEO      0x02
#define ARM_ERROR_STATUS_UET_UER      0x03

/* notification types
 * https://uefi.org/specs/UEFI/2.10/Apx_N_Common_Platform_Error_Record.html -
 * N.2.1.1 */
static const uint8_t cper_notify_type_cmc[CPER_UUID_SIZE] = {
    0xB1, 0x8B, 0xCE, 0x2D, 0xD7, 0xBD, 0x0E, 0x45,
    0xB9, 0xAD, 0x9C, 0xF4, 0xEB, 0xD4, 0xF8, 0x90
};
static const uint8_t cper_notify_type_cpe[CPER_UUID_SIZE] = {
    0x96, 0x2F, 0x29, 0x4E, 0x43, 0xD8, 0x55, 0x4A,
    0xA8, 0xC2, 0xD4, 0x81, 0xF2, 0x7E, 0xBE, 0xEE
};
static const uint8_t cper_notify_type_mce[CPER_UUID_SIZE] = {
    0xFE, 0x6F, 0xF5, 0xE8, 0x9C, 0x91, 0xC5, 0x4C,
    0xBA, 0x88, 0x65, 0xAB, 0xE1, 0x49, 0x13, 0xBB
};
static const uint8_t cper_notify_type_pcie[CPER_UUID_SIZE] = {
    0x1F, 0xC0, 0x93, 0xCF, 0x16, 0x1A, 0xFC, 0x4D,
    0xB8, 0xBC, 0x9C, 0x4D, 0xAF, 0x67, 0xC1, 0x04
};
static const uint8_t cper_notify_type_init[CPER_UUID_SIZE] = {
    0xE8, 0x63, 0x52, 0xCC, 0x08, 0x93, 0x4A, 0x45,
    0x89, 0xD0, 0x34, 0x0B, 0xD3, 0x9B, 0xC9, 0x8E
};
static const uint8_t cper_notify_type_nmi[CPER_UUID_SIZE] = {
    0xFF, 0x89, 0xAD, 0x5B, 0xE6, 0xB7, 0xC9, 0x42,
    0x81, 0x4A, 0xCF, 0x24, 0x85, 0xD6, 0xE9, 0x8A
};
static const uint8_t cper_notify_type_boot[CPER_UUID_SIZE] = {
    0x66, 0xA4, 0x61, 0x3D, 0x40, 0xAB, 0x9A, 0x40,
    0xA6, 0x98, 0xF3, 0x62, 0xD4, 0x64, 0xB3, 0x8F
};
static const uint8_t cper_notify_type_dmar[CPER_UUID_SIZE] = {
    0x91, 0xD7, 0x7D, 0x66, 0xB3, 0xC6, 0x27, 0x4C,
    0x8A, 0x6B, 0x0F, 0x8E, 0x72, 0x2D, 0xEB, 0x41
};
static const uint8_t cper_notify_type_sea[CPER_UUID_SIZE] = {
    0x8A, 0x78, 0x78, 0x9A, 0xE8, 0xBB, 0xE4, 0x11,
    0x80, 0x9E, 0x67, 0x61, 0x1E, 0x5D, 0x46, 0xB0
};
static const uint8_t cper_notify_type_sei[CPER_UUID_SIZE] = {
    0x81, 0x4C, 0x28, 0x5C, 0xAE, 0xB0, 0x87, 0x4E,
    0xA3, 0x22, 0xB0, 0x4C, 0x85, 0x62, 0x43, 0x23
};
static const uint8_t cper_notify_type_pei[CPER_UUID_SIZE] = {
    0xAC, 0xD5, 0xA9, 0x09, 0x04, 0x52, 0x14, 0x42,
    0x96, 0xE5, 0x94, 0x99, 0x2E, 0x75, 0x2B, 0xCD
};
static const uint8_t cper_notify_type_cxl[CPER_UUID_SIZE] = {
    0xC9, 0x3B, 0x29, 0x69, 0xDF, 0x41, 0xA3, 0x49,
    0xB4, 0xBD, 0x4F, 0xB0, 0xDB, 0x30, 0x41, 0xF6
};

/* https://confluence.arm.com/display/~rajreg01/Definition+of+Common+Platform+Error+Record+(CPER)+in+compliance+with+OCP's+RAS+API+specification
 */
static const uint8_t cper_section_type_arm_cpu[CPER_UUID_SIZE] = {
    0x16, 0x3D, 0x9E, 0xE1, 0x11, 0xBC, 0xE4, 0x11,
    0x9C, 0xAA, 0xC2, 0x05, 0x1D, 0x5D, 0x46, 0xB0
};
static const uint8_t cper_section_type_platform_memory[CPER_UUID_SIZE] = {
    0x14, 0x11, 0xBC, 0xA5, 0x64, 0x6F, 0xDE, 0x4E,
    0xB8, 0x63, 0x3E, 0x83, 0xED, 0x7C, 0x83, 0xB1
};
static const uint8_t cper_section_type_arm_system_ip[CPER_UUID_SIZE] = {
    0xD5, 0xD4, 0x32, 0xBF, 0x27, 0xB4, 0x25, 0x40,
    0x84, 0x95, 0x8A, 0x9E, 0x5D, 0x40, 0x30, 0xE4
};

#pragma pack(push, 1)
/* UEFI v2.10 sec N.2.1 */
typedef struct cper_record_header {
    uint32_t signature; /* offset 0 */
    uint16_t revision; /* offset 4 */
    uint32_t signature_end; /* offset 6 */
    uint16_t section_count; /* offset 10 */
    uint32_t error_severity; /* offset 12 */
    uint32_t validation_bits; /* offset 16 */
    uint32_t record_length; /* offset 20 */
    uint64_t timestamp; /* offset 24 */
    uint8_t platform_id[CPER_UUID_SIZE]; /* offset 32 */
    uint8_t partition_id[CPER_UUID_SIZE]; /* offset 48 */
    uint8_t creator_id[CPER_UUID_SIZE]; /* offset 64 */
    uint8_t notify_type[CPER_UUID_SIZE]; /* offset 80 */
    uint64_t record_id; /* offset 96 */
    uint32_t flags; /* offset 104 */
    uint64_t persistence_info; /* offset 108 */
    uint8_t reserved[12]; /* offset 116 */
} cper_record_header_t;

typedef struct cper_section_descriptor {
    uint32_t section_offset; /* offset 0 */
    uint32_t section_length; /* offset 4 */
    uint16_t revision; /* offset 8 */
    uint8_t validation_bits; /* offset 10 */
    uint8_t reserved; /* offset 11 */
    uint32_t flags; /* offset 12 */
    uint8_t section_type[CPER_UUID_SIZE]; /* offset 16 */
    uint8_t fru_id[CPER_UUID_SIZE]; /* offset 32 */
    uint32_t section_severity; /* offset 48 */
    uint8_t fru_text[CPER_FRU_TEXT_SIZE]; /* offset 52 */
} cper_section_descriptor_t;

typedef struct cper_header {
    cper_record_header_t record_header;
    cper_section_descriptor_t
        section_desc[CPER_SECTION_MAX]; /* Currently only one is supported */
} cper_header_t;

typedef struct cper_record {
    cper_header_t cper_header;
    union {
        arm_ras_node_section_t arm_node_section;
        arm_process_error_section_t arm_process_error_section;
    };
} cper_record_t;
#pragma pack(pop)

#ifdef __cplusplus
}
#endif

#endif /* CPER_TYPES_H */
