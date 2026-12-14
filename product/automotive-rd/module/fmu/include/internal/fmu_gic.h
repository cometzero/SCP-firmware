/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef FMU_GIC_H
#define FMU_GIC_H

#include <mod_fmu.h>

#include <stddef.h>
#include <stdint.h>

#define GIC_FMU_ERROR_RECORD_COUNT 12U
#define GIC_FMU_KEY_UNLOCK         0xBE

struct gic_fmu_error_record {
    uint64_t feature;
    uint32_t control;
    uint32_t reserved_00c;
    uint64_t status;
    uint8_t reserved_018[0x28];
};
struct gic_fmu_reg {
    struct gic_fmu_error_record error_record[GIC_FMU_ERROR_RECORD_COUNT];
    uint8_t reserved_300[0xB00];
    uint64_t errgsr;
    uint8_t reserved_e08[0xF8];
    uint32_t smen;
    uint32_t smerr;
    uint32_t smcr;
    uint8_t reserved_f0c[0x10];
    uint32_t status;
    uint32_t key;
    uint32_t reserved_f24;
    uint32_t errupdate;
};

#endif /* FMU_GIC_H */
