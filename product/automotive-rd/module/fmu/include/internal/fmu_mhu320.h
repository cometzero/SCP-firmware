/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef FMU_MHU320_H
#define FMU_MHU320_H

#include <mod_fmu.h>

#include <stddef.h>
#include <stdint.h>

#define MHU320_FMU_ERROR_RECORD_COUNT 6U
#define MHU320_FMU_KEY_UNLOCK         0xBE

struct mhu320_fmu_error_record {
    uint64_t status;
    uint8_t reserved_018[0x38];
};
struct mhu320_fmu_reg {
    uint8_t reserved_000[0x10];
    struct mhu320_fmu_error_record
        error_record[MHU320_FMU_ERROR_RECORD_COUNT];
    uint8_t reserved_190[0xC70];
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

int fmu_mhu320_wait_busy(const struct mod_fmu_dev_config *config);

#endif /* FMU_MHU320_H */
