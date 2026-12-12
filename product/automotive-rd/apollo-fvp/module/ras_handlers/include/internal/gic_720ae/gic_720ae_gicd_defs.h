/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#ifndef GIC_720AE_GICD_DEFS_H
#define GIC_720AE_GICD_DEFS_H

#include <fwk_macros.h>

#include <stdint.h>

#define GICD_TYPER_IT_LINES_NUMBER_MASK 0x1FU
#define GICD_TYPER_ESPI                 FWK_BIT(8)
#define GICD_TYPER_MAX_SPI_INTID(typer) \
    ((0x20U * (((typer)&GICD_TYPER_IT_LINES_NUMBER_MASK) + 0x01U)) - 0x01U)
#define GICD_CFGID_VIEW FWK_BIT_64(53)

#define GICD_CTLR_ENABLE_GROUP_0   FWK_BIT(0)
#define GICD_CTLR_ENABLE_GROUP_1NS FWK_BIT(1)
#define GICD_CTLR_ENABLE_GROUP_1S  FWK_BIT(2)
#define GICD_CTLR_RWP              FWK_BIT(31)

#define GICD_SPI_BASE_INTID     32U
#define GICD_NORMAL_SPI_COUNT   960U
#define GICD_EXTENDED_SPI_COUNT 1024U
#define GICD_TOTAL_SPI_COUNT    (GICD_NORMAL_SPI_COUNT + GICD_EXTENDED_SPI_COUNT)

#define GICD_NUM_IGROUPR    32U
#define GICD_NUM_ISENABLER  32U
#define GICD_NUM_ICENABLER  32U
#define GICD_NUM_ICPENDR    32U
#define GICD_NUM_ICACTIVER  32U
#define GICD_NUM_ICFGR      64U
#define GICD_NUM_IGRPMODR   32U
#define GICD_NUM_NSACR      64U
#define GICD_NUM_ERR_STATUS 32U

/* https://developer.arm.com/documentation/102666/0201/Programmers-model-for-GIC-720AE/Distributor-registers--GICD-GICDA--summary?lang=en
 */
struct gicd_regs {
    FWK_RW uint32_t CTLR;
    FWK_R uint32_t TYPER;
    FWK_R uint8_t reserved0[0x0080U - 0x0008U];
    FWK_RW uint32_t IGROUPR[GICD_NUM_IGROUPR];
    FWK_RW uint32_t ISENABLER[GICD_NUM_ISENABLER];
    FWK_RW uint32_t ICENABLER[GICD_NUM_ICENABLER];
    FWK_R uint8_t reserved1[0x0280U - 0x0200U];
    FWK_RW uint32_t ICPENDR[GICD_NUM_ICPENDR];
    FWK_R uint8_t reserved2[0x0380U - 0x0300U];
    FWK_RW uint32_t ICACTIVER[GICD_NUM_ICACTIVER];
    FWK_R uint8_t reserved3[0x0C00U - 0x0400U];
    FWK_RW uint32_t ICFGR[GICD_NUM_ICFGR];
    FWK_RW uint32_t IGRPMODR[GICD_NUM_IGRPMODR];
    FWK_R uint8_t reserved4[0x0E00U - 0x0D80U];
    FWK_RW uint32_t NSACR[GICD_NUM_NSACR];
    FWK_R uint8_t reserved5[0x1000U - 0x0F00U];
    FWK_RW uint32_t IGROUPR_E[GICD_NUM_IGROUPR];
    FWK_R uint8_t reserved6[0x1200U - 0x1080U];
    FWK_RW uint32_t ISENABLER_E[GICD_NUM_ISENABLER];
    FWK_R uint8_t reserved7[0x1400U - 0x1280U];
    FWK_RW uint32_t ICENABLER_E[GICD_NUM_ICENABLER];
    FWK_R uint8_t reserved8[0x1800U - 0x1480U];
    FWK_RW uint32_t ICPENDR_E[GICD_NUM_ICPENDR];
    FWK_R uint8_t reserved9[0x1C00U - 0x1880U];
    FWK_RW uint32_t ICACTIVER_E[GICD_NUM_ICACTIVER];
    FWK_R uint8_t reserved10[0x3000U - 0x1C80U];
    FWK_RW uint32_t ICFGR_E[GICD_NUM_ICFGR];
    FWK_R uint8_t reserved11[0x3400U - 0x3100U];
    FWK_RW uint32_t IGRPMODR_E[GICD_NUM_IGRPMODR];
    FWK_R uint8_t reserved12[0x3600U - 0x3480U];
    FWK_RW uint32_t NSACR_E[GICD_NUM_NSACR];
    FWK_R uint8_t reserved13[0xE100U - 0x3700U];
    FWK_RW uint32_t ICERRR[GICD_NUM_ERR_STATUS];
    FWK_R uint8_t reserved14[0xE400U - 0xE180U];
    FWK_RW uint32_t ICERRR_E[GICD_NUM_ERR_STATUS];
    FWK_R uint8_t reserved15[0xF000U - 0xE480U];
    FWK_R uint64_t CFGID;
};

#endif /* GIC_720AE_GICD_DEFS_H */
