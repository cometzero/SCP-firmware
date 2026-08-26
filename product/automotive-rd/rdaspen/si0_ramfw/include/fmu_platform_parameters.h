/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef FMU_PLATFORM_PARAMETERS
#define FMU_PLATFORM_PARAMETERS

#define GIC_FMU_BLOCK_TYPE_WAKE       1
#define MHU_FMU_BLOCK_TYPE_FMU        2
#define NI710AE_CLUSTER_NODE_IDX      0xb
#define NI710AE_SYS_CTL_NODE_IDX      0x14
#define NI710AE_SMB_NODE_IDX          0x1a
#define NI710AE_NON_CRITICAL_CR_SMID  14
#define NI710AE_NON_CRITICAL_UCR_SMID 13
#define NI710AE_CRITICAL_SMID         2

/* System FMU safety mechanism IDs used by integration tests. */
#define MOD_FMU_SM_SYSTEM_INPUT_ERROR 16U

#define NI710AE_CL0_CR_INT     3
#define NI710AE_CL1_CR_INT     18
#define NI710AE_CL2_CR_INT     33
#define NI710AE_CL3_CR_INT     48
#define NI710AE_SYS_CTL_CR_INT 68
#define NI710AE_SMB_CR_INT     167

#define AP_GIC_FMU_BLOCK_TYPE_GICD             0U
#define AP_GIC_FMU_GICD_SGI_DED_SMID           50U
#define AP_GIC_FMU_GICD_VTGTVRES_DED_SECD_SMID 51U
#define AP_GIC_FMU_CR_INT                      78U

#endif /* FMU_PLATFORM_PARAMETERS */
