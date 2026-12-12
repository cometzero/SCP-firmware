/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef R82AE_RAS_REGS_H
#define R82AE_RAS_REGS_H

#include <fwk_macros.h>

#include <stddef.h>
#include <stdint.h>

#define R82AE_RAS_ERR_STATUS_V         (1ULL << 30)
#define R82AE_RAS_ERR_STATUS_UC        (1ULL << 29)
#define R82AE_RAS_ERR_STATUS_UE        R82AE_RAS_ERR_STATUS_UC
#define R82AE_RAS_ERR_STATUS_OF        (1ULL << 27)
#define R82AE_RAS_ERR_STATUS_CE_MASK   (3ULL << 24)
#define R82AE_RAS_ERR_STATUS_CE        (1ULL << 25)
#define R82AE_RAS_ERR_STATUS_DE        (1ULL << 23)
#define R82AE_RAS_ERR_STATUS_UET_SHIFT 20U
#define R82AE_RAS_ERR_STATUS_UET_MASK  (3ULL << R82AE_RAS_ERR_STATUS_UET_SHIFT)

#define R82AE_RAS_ERR_CTLR_ED   (1ULL << 0)
#define R82AE_RAS_ERR_CTLR_UI   (1ULL << 2)
#define R82AE_RAS_ERR_CTLR_FI   (1ULL << 3)
#define R82AE_RAS_ERR_CTLR_CFI  (1ULL << 8)
#define R82AE_RAS_ERR_CTLR_WCFI (1ULL << 9)

#define R82AE_RAS_RECORD_STRIDE 0x40U
#define R82AE_RAS_ERRGSR_OFFSET 0xE00U

#define R82AE_RAS_RECORD_REGS(base, record) \
    ((struct r82ae_ras_record_regs \
          *)((base) + (R82AE_RAS_RECORD_STRIDE * (record))))

struct r82ae_ras_record_regs {
    FWK_R uint64_t ERRXFR;
    FWK_RW uint64_t ERRXCTLR;
    FWK_RW uint64_t ERRXSTATUS;
    FWK_RW uint64_t ERRXADDR;
    FWK_RW uint64_t ERRXMISC0;
    FWK_RW uint64_t ERRXMISC1;
    FWK_RW uint64_t ERRXMISC2;
    FWK_RW uint64_t ERRXMISC3;
};

#endif /* R82AE_RAS_REGS_H */
