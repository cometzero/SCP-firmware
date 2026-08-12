/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef SI0_FMU_IDX_H
#define SI0_FMU_IDX_H

enum fmu_device {
    SI0_FMU_ROOT,
    SI0_FMU_1,
    SI0_FMU_2,
    SI0_FMU_3,
    SI0_FMU_4,
    SI0_GIC_FMU,
    SI0_RSE_CL0_MHU_FMU,
    SI0_CL0_RSE_MHU_FMU,
    SI0_PC0_CL0_MHU_FMU,
    SI0_CL0_PC0_MHU_FMU,
    SI0_PC1_CL0_MHU_FMU,
    SI0_CL0_PC1_MHU_FMU,
    SI0_PC2_CL0_MHU_FMU,
    SI0_CL0_PC2_MHU_FMU,
    SI0_PC3_CL0_MHU_FMU,
    SI0_CL0_PC3_MHU_FMU,
    AP_CL0_NI710AE_FMU,
    AP_CL1_NI710AE_FMU,
    AP_CL2_NI710AE_FMU,
    AP_CL3_NI710AE_FMU,
    INT_SYS_CTL_NI710AE_FMU,
    SMB_NI710AE_FMU,
    AP_GIC_FMU,
    SI0_FMU_COUNT,
};

#endif /* SI0_FMU_IDX_H */
