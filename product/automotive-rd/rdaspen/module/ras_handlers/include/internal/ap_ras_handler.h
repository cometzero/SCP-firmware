/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#ifndef AP_RAS_HANDLER_H
#define AP_RAS_HANDLER_H

#include "mod_ras_handlers.h"

#include <stdint.h>

/* https://developer.arm.com/documentation/109798/0000/External-registers/
 *       Registers-accessed-over-the-utility-bus/External-cluster-PPU-registers-summary/PPU-PWSR--Power-Status-Register
 *   0x008  PPU_PWSR 32-bit Power Status Register */
#define PPU_PWSR_REG_OFFSET (sizeof(uint32_t) * 0x02)

// clang-format off
struct ext_cpu_ras_cluster_regs {
    FWK_R   uint64_t  ERRXFR;
    FWK_RW  uint64_t  ERRXCTLR;
    FWK_RW  uint64_t  ERRXSTATUS;
    FWK_RW  uint64_t  ERRXADDR;
    FWK_RW  uint64_t  ERRXMISC0;
    FWK_RW  uint64_t  ERRXMISC1;
    FWK_RW  uint64_t  ERRXMISC2;
    FWK_RW  uint64_t  ERRXMISC3;
};

_Static_assert(offsetof(struct ext_cpu_ras_cluster_regs, ERRXFR) == 0x00, "ERRXFR offset");
_Static_assert(offsetof(struct ext_cpu_ras_cluster_regs, ERRXCTLR) == 0x08, "ERRXCTLR offset");
_Static_assert(offsetof(struct ext_cpu_ras_cluster_regs, ERRXSTATUS) == 0x10, "ERRXSTATUS offset");
_Static_assert(offsetof(struct ext_cpu_ras_cluster_regs, ERRXADDR) == 0x18, "ERRXADDR offset");
_Static_assert(offsetof(struct ext_cpu_ras_cluster_regs, ERRXMISC0) == 0x20, "ERRXMISC0 offset");
_Static_assert(offsetof(struct ext_cpu_ras_cluster_regs, ERRXMISC1) == 0x28, "ERRXMISC1 offset");
_Static_assert(offsetof(struct ext_cpu_ras_cluster_regs, ERRXMISC2) == 0x30, "ERRXMISC2 offset");
_Static_assert(offsetof(struct ext_cpu_ras_cluster_regs, ERRXMISC3) == 0x38, "ERRXMISC3 offset");
// clang-format on

/*!
 * \brief initialize ap cpu ras module .
 *
 * \param[in] ras_ctx provides the ras context
 * \retval FWK_SUCCESS on success
 * \retval < 0 on failure
 */
int32_t ap_cpu_ras_init(struct ras_context *ras_ctx);

/* \brief handle ap cpu interrupt
 *
 * \param[in] desc descriptor of the relevant interrupt
 * \retval FWK_SUCCESS on success
 * \retval < 0 on failure
 */
int32_t ap_cpu_intr_handler(const struct mod_ras_isr_desc *desc);

#endif /* AP_RAS_HANDLER_H */
