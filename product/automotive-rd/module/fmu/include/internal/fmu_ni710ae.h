/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef FMU_NI710AE_H
#define FMU_NI710AE_H

#include <stddef.h>
#include <stdint.h>

#define NI710AE_FMU_ERROR_RECORD_COUNT 64U
#define NI710AE_FMU_KEY_UNLOCK         0xBE

struct ni710ae_fmu_reg64 {
    uint32_t low;
    uint32_t high;
};

struct ni710ae_fmu_error_record {
    struct ni710ae_fmu_reg64 status;
    uint8_t reserved_018[0x8];
    struct ni710ae_fmu_reg64 misc0;
    uint8_t reserved_028[0x18];
    struct ni710ae_fmu_reg64 feature;
    struct ni710ae_fmu_reg64 control;
};

struct ni710ae_fmu_reg {
    struct ni710ae_fmu_reg64 err_fr_0;
    struct ni710ae_fmu_reg64 err_ctlr_0;
    struct ni710ae_fmu_error_record
        error_record[NI710AE_FMU_ERROR_RECORD_COUNT];
    uint8_t reserved_1010[0xCFF0];
    struct ni710ae_fmu_reg64 errgsr;
    uint8_t reserved_e008[0xF8];
    uint32_t erriidr;
    uint8_t reserved_e104[0xFC];
    uint32_t key;
    uint32_t smen;
    uint32_t sminjerr;
    uint32_t reserved_e20c;
    struct ni710ae_fmu_reg64 sminfo;
    uint8_t reserved_e218[0x1DA4];
    uint32_t errdevarch;
    uint8_t reserved_ffc0[0x8];
    uint32_t errdevid;
    uint32_t reserved_ffcc;
    uint32_t errpidr4;
    uint8_t reserved_ffd4[0xC];
    uint32_t errpidr0;
    uint32_t errpidr1;
    uint32_t errpidr2;
    uint32_t errpidr3;
    uint32_t errcidr0;
    uint32_t errcidr1;
    uint32_t errcidr2;
    uint32_t errcidr3;
};

#endif /* FMU_NI710AE_H */
