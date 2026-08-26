/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef FMU_SYSTEM_H
#define FMU_SYSTEM_H

#include <stddef.h>
#include <stdint.h>

#define SYSTEM_FMU_ERROR_RECORD_COUNT 384U
#define SYSTEM_FMU_ERRGSR_COUNT       6U
#define SYSTEM_FMU_KEY_UNLOCK         0xBE

struct system_fmu_error_record {
    uint8_t reserved_000[0x8];
    uint32_t control;
    uint32_t reserved_00c;
    uint32_t status;
    uint8_t reserved_014[0x2C];
};

struct system_fmu_impdef_record {
    uint32_t value;
    uint32_t reserved;
};

struct system_fmu_reg64 {
    uint32_t low;
    uint32_t high;
};

union system_fmu_impdef_block {
    struct system_fmu_impdef_record
        error_record[SYSTEM_FMU_ERROR_RECORD_COUNT];
    struct {
        uint8_t reserved_8000[0xBFC];
        uint32_t key;
    };
};

struct system_fmu_reg {
    struct system_fmu_error_record
        error_record[SYSTEM_FMU_ERROR_RECORD_COUNT];
    uint8_t reserved_6000[0x2000];
    union system_fmu_impdef_block impdef;
    uint8_t reserved_8c00[0x5400];
    struct system_fmu_reg64 errgsr[SYSTEM_FMU_ERRGSR_COUNT];
};

#endif /* FMU_SYSTEM_H */
