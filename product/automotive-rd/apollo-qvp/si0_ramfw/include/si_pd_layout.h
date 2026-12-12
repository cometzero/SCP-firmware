/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Description:
 *     Platform-specific helpers and definitions for power domain.
 */

#ifndef SI_PD_LAYOUT_H
#define SI_PD_LAYOUT_H

#include <platform_core.h>
#include <si0_cfgd_power_domain.h>
#include <si_scr_info.h>

static inline unsigned int platform_get_systop_pd_element_idx(void)
{
    int ap_pd_count = platform_get_core_count() + platform_get_cluster_count();
    int si_pd_count = (si_cl1_present() ? SI1_TOTAL_ELEMENTS : 0);
    return ap_pd_count + si_pd_count + PD_STATIC_DEV_IDX_SYSTOP;
}

#endif /* SI_PD_LAYOUT_H */
