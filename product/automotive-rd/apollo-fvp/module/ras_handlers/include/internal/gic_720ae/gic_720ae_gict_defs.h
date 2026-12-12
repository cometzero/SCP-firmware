/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#ifndef GIC_720AE_GICT_DEFS_H
#define GIC_720AE_GICT_DEFS_H

#include <fwk_macros.h>

#include <stddef.h>
#include <stdint.h>

#define GICT_ERR_CTLR_ED  (1ULL << 0)
#define GICT_ERR_CTLR_UI  (1ULL << 2)
#define GICT_ERR_CTLR_FI  (1ULL << 3)
#define GICT_ERR_CTLR_CFI (1ULL << 8)

#define GICT_ERR_STATUS_CE_SHIFT   24U
#define GICT_ERR_STATUS_CE_MASK    (0x3ULL << GICT_ERR_STATUS_CE_SHIFT)
#define GICT_ERR_STATUS_OF         (1ULL << 27)
#define GICT_ERR_STATUS_UR         (1ULL << 29)
#define GICT_ERR_STATUS_V          (1ULL << 30)
#define GICT_ERR_STATUS_IERR_SHIFT 8U
#define GICT_ERR_STATUS_IERR_MASK  0x1FU
#define GICT_ERR_STATUS_IERR(value) \
    (((value) >> GICT_ERR_STATUS_IERR_SHIFT) & GICT_ERR_STATUS_IERR_MASK)

#define NUM_OF_ERROR_RECORDS_MAX 0x40
#define GICT_DEVID_OFFSET        0xFFC8U
#define GICT_DEVID_NUM_MASK      0xFFFFU

struct gict_err_record_regs {
    FWK_R uint64_t ERRXFR;
    FWK_RW uint64_t ERRXCTLR;
    FWK_RW uint64_t ERRXSTATUS;
    FWK_RW uint64_t ERRXADDR;
    FWK_RW uint64_t ERRXMISC0;
    FWK_RW uint64_t ERRXMISC1;
    FWK_R uint8_t reserved[0x10];
};

struct gict_regs {
    struct gict_err_record_regs err_regs[NUM_OF_ERROR_RECORDS_MAX];
    FWK_R uint8_t reserved0
        [0xE000U -
         sizeof(struct gict_err_record_regs) * NUM_OF_ERROR_RECORDS_MAX];
    FWK_R uint64_t ERRGSR;
    FWK_R uint8_t reserved1[0x7F8U];
    FWK_RW uint64_t ERRIRQCR0;
    FWK_RW uint64_t ERRIRQCR1;
};

#endif /* GIC_720AE_GICT_DEFS_H */
