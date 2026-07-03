/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#ifndef GIC_720AE_GICR_DEFS_H
#define GIC_720AE_GICR_DEFS_H

#include <fwk_macros.h>

#include <stdint.h>

#define GICR_SGI_FRAME_OFFSET    0x10000U
#define GICR_TYPER_OFFSET        0x0008U
#define GICR_TYPER_PPI_NUM_SHIFT 27U
#define GICR_TYPER_PPI_NUM_MASK  0x1FULL
#define GICR_IGROUPR0_OFFSET     0x0080U
#define GICR_ISENABLER0_OFFSET   0x0100U
#define GICR_ICENABLER0_OFFSET   0x0180U
#define GICR_IPRIORITYR_OFFSET   0x0400U
#define GICR_IPRIORITYR_COUNT    8U
#define GICR_IPRIORITYR_E_OFFSET 0x0420U
#define GICR_IGRPMODR0_OFFSET    0x0D00U
#define GICR_NSACR_OFFSET        0x0E00U
#define GICR_ICDERRR_OFFSET      0xC008U
#define GICR_ICERRR0_OFFSET      0xC100U
#define GICR_ICERRR1E_OFFSET     0xC104U
#define GICR_ISERRR0_OFFSET      0xC180U
#define GICR_ISERRR1E_OFFSET     0xC184U
#define GICR_SGI_ERROR_MASK      0xFFFFU
#define GICR_PPI_ERROR_MASK      0xFFFF0000U

struct gicr_rd_regs {
    FWK_R uint8_t reserved0[GICR_TYPER_OFFSET];
    FWK_R uint64_t TYPER;
};
/*
 * https://developer.arm.com/documentation/102666/0201/Programmers-model-for-GIC-720AE/Redistributor-registers-for-SGIs-and-PPIs-summary?lang=en
 * Minimal SGI/PPI Redistributor register view used by the SGI RAM error
 * recovery flow. This is intentionally not a complete GICR SGI/PPI frame
 * definition; only registers read or written by the recovery sequence are
 * modeled here.
 */
struct gicr_sgi_regs {
    FWK_R uint8_t reserved0[GICR_IGROUPR0_OFFSET];
    FWK_RW uint32_t IGROUPR0;
    FWK_R uint8_t reserved1
        [GICR_ISENABLER0_OFFSET - (GICR_IGROUPR0_OFFSET + sizeof(uint32_t))];
    FWK_RW uint32_t ISENABLER0;
    FWK_R uint8_t reserved2
        [GICR_ICENABLER0_OFFSET - (GICR_ISENABLER0_OFFSET + sizeof(uint32_t))];
    FWK_RW uint32_t ICENABLER0;
    FWK_R uint8_t reserved3
        [GICR_IPRIORITYR_OFFSET - (GICR_ICENABLER0_OFFSET + sizeof(uint32_t))];
    FWK_RW uint32_t IPRIORITYR[GICR_IPRIORITYR_COUNT];
    FWK_R uint8_t reserved4
        [GICR_IPRIORITYR_E_OFFSET -
         (GICR_IPRIORITYR_OFFSET + (sizeof(uint32_t) * GICR_IPRIORITYR_COUNT))];
    FWK_RW uint32_t IPRIORITYR_E;
    FWK_R uint8_t reserved5
        [GICR_IGRPMODR0_OFFSET - (GICR_IPRIORITYR_E_OFFSET + sizeof(uint32_t))];
    FWK_RW uint32_t IGRPMODR0;
    FWK_R uint8_t reserved6
        [GICR_NSACR_OFFSET - (GICR_IGRPMODR0_OFFSET + sizeof(uint32_t))];
    FWK_RW uint32_t NSACR;
    FWK_R uint8_t
        reserved7[GICR_ICDERRR_OFFSET - (GICR_NSACR_OFFSET + sizeof(uint32_t))];
    FWK_RW uint32_t ICDERRR;
    FWK_R uint8_t reserved8
        [GICR_ICERRR0_OFFSET - (GICR_ICDERRR_OFFSET + sizeof(uint32_t))];
    FWK_RW uint32_t ICERRR0;
    FWK_RW uint32_t ICERRR1E;
    FWK_R uint8_t reserved9
        [GICR_ISERRR0_OFFSET - (GICR_ICERRR1E_OFFSET + sizeof(uint32_t))];
    FWK_RW uint32_t ISERRR0;
    FWK_RW uint32_t ISERRR1E;
};

#define GICR_SGI_REGS(base) \
    ((struct gicr_sgi_regs *)((base) + GICR_SGI_FRAME_OFFSET))

#define GICR_RD_REGS(base) ((struct gicr_rd_regs *)(base))

#endif /* GIC_720AE_GICR_DEFS_H */
