/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "mod_gicx00_multiview.h"
#include "si0_irq.h"
#include "si0_mmap.h"
#include "smd_scr_info.h"

#include <mod_sid.h>

#include <fwk_module.h>

#define AP_CMN_PMU_IRQ               49
#define AP_NS_TIMER_IRQ              81
#define AP_NS_WDOG_IRQ               82
#define AP_NS_UART_IRQ               84
#define AP_CPU_RAS_FFH_IRQ           89
#define AP_SCP_RAS_FFH_IRQ           90
#define AP_SMMU_PMCG_NS_COMBINED_IRQ 96
#define AP_SMMU_NS_COMBINED_IRQ      100
#define AP_MHU3_AP2SI0_NS_IRQ        144
#define AP_MHU3_SI02AP_NS_IRQ        145
#define AP_MHU3_AP2SI1_NS_IRQ        152
#define AP_MHU3_SI12AP_NS_IRQ        153
#define AP_CLUSTER0_DSU_PMU_IRQ      216
#define AP_CLUSTER1_DSU_PMU_IRQ      217
#define AP_CLUSTER2_DSU_PMU_IRQ      218
#define AP_CLUSTER3_DSU_PMU_IRQ      219
#define AP_VIRTIO_BLOCK_0_IRQ        289
#define AP_VIRTIO_BLOCK_1_IRQ        290
#define AP_VIRTIO_BLOCK_2_IRQ        291
#define AP_VIRTIO_BLOCK_3_IRQ        292
#define AP_VIRTIO_NET_IRQ            293
#define AP_VIRTIO_RNG_IRQ            295
#define AP_RTC_IRQ                   300
#define VC_GPU_TCU_EVENTQ_IRQ        454
#define VC_GPU_TCU_CMDSYNC_IRQ       455
#define VC_GPU_TCU_GLOBAL_IRQ        456
#define VC_GPU_IRQSYS0_IRQ           578
#define VC_GPU_RG0_IRQ               582
#define VC_GPU_RG1_IRQ               581
#define VC_GPU_RG2_IRQ               580
#define VC_GPU_RG3_IRQ               579
#define VC_GPU_PC0_IRQ               590
#define VC_GPU_PC1_IRQ               589
#define VC_GPU_PC2_IRQ               588
#define VC_GPU_PC3_IRQ               587
#define VC_GPU_AW0_IRQ               591
#define VC_ISP0_IRQ                  621

/* Safety Island Cluster redistributor to view mapping table */
static const struct mod_gicx00_multiview_redistributor_map
    si_redistributor_map[] = {
        { SI0_GICR_BASE_VIEW0_0_0, MOD_GICX00_MULTIVIEW_VIEW_1 },
        { SI0_GICR_BASE_VIEW0_1_0, MOD_GICX00_MULTIVIEW_VIEW_2 },
        { SI0_GICR_BASE_VIEW0_1_1, MOD_GICX00_MULTIVIEW_VIEW_2 },
        { SI0_GICR_BASE_VIEW0_1_2, MOD_GICX00_MULTIVIEW_VIEW_2 },
        { SI0_GICR_BASE_VIEW0_1_3, MOD_GICX00_MULTIVIEW_VIEW_2 },
    };

/* Safety Island Cluster SPI to view mapping table */
static const struct mod_gicx00_multiview_spi_map si_spi_map[] = {
    /* Safety Island CL0 SPI for view 1 */
    { CL0_SYSTEM_TIMER_IRQ, MOD_GICX00_MULTIVIEW_VIEW_1 },
    { CL0_SYSTEM_WDT_IRQ, MOD_GICX00_MULTIVIEW_VIEW_1 },
    { CL0_UART_IRQ, MOD_GICX00_MULTIVIEW_VIEW_1 },
    { CL0_MHU3_AP2SI0_NS_IRQ, MOD_GICX00_MULTIVIEW_VIEW_1 },
    { CL0_MHU3_AP2SI0_DOMAIN1_S_IRQ, MOD_GICX00_MULTIVIEW_VIEW_1 },
    { CL0_MHU3_AP2SI0_DOMAIN3_S_IRQ, MOD_GICX00_MULTIVIEW_VIEW_1 },
    { CL0_MHU3_CL12CL0_IRQ, MOD_GICX00_MULTIVIEW_VIEW_1 },
    { CL0_MHU3_RSE2SI0_IRQ, MOD_GICX00_MULTIVIEW_VIEW_1 },
    { CL0_FMU_CRITICAL, MOD_GICX00_MULTIVIEW_VIEW_1 },
    { CL0_FMU_NON_CRITICAL, MOD_GICX00_MULTIVIEW_VIEW_1 },
    { CL0_AP_NS_WDOG_WS1_IRQ, MOD_GICX00_MULTIVIEW_VIEW_1 },
    { CL0_AP_ERR_CLUSTER0_IRQ, MOD_GICX00_MULTIVIEW_VIEW_1 },
    { CL0_AP_ERR_CLUSTER1_IRQ, MOD_GICX00_MULTIVIEW_VIEW_1 },
    { CL0_AP_ERR_CLUSTER2_IRQ, MOD_GICX00_MULTIVIEW_VIEW_1 },
    { CL0_AP_ERR_CLUSTER3_IRQ, MOD_GICX00_MULTIVIEW_VIEW_1 },
    { CL0_AP_GIC_FAULT_IRQ, MOD_GICX00_MULTIVIEW_VIEW_1 },
    { CL0_AP_GIC_ERROR_IRQ, MOD_GICX00_MULTIVIEW_VIEW_1 },
    { CL0_SMCF_SMD_MGI_IRQ_OUT, MOD_GICX00_MULTIVIEW_VIEW_1 },
    { CL0_SMCF_AP_MGI_CLUSTER_0_IRQ_OUT, MOD_GICX00_MULTIVIEW_VIEW_1 },
    { CL0_SMCF_AP_MGI_CLUSTER_1_IRQ_OUT, MOD_GICX00_MULTIVIEW_VIEW_1 },
    { CL0_SMCF_AP_MGI_CLUSTER_2_IRQ_OUT, MOD_GICX00_MULTIVIEW_VIEW_1 },
    { CL0_SMCF_AP_MGI_CLUSTER_3_IRQ_OUT, MOD_GICX00_MULTIVIEW_VIEW_1 },

    /* Safety Island CL1 SPI for view 2 */
    { CL1_SYSTEM_TIMER_IRQ, MOD_GICX00_MULTIVIEW_VIEW_2 },
    { CL1_SYSTEM_WDT_IRQ, MOD_GICX00_MULTIVIEW_VIEW_2 },
    { CL1_UART_IRQ, MOD_GICX00_MULTIVIEW_VIEW_2 },
    { CL1_MHU3_CL1_PC_TX_IRQ, MOD_GICX00_MULTIVIEW_VIEW_2 },
    { CL1_MHU3_PC_CL1_RX_IRQ, MOD_GICX00_MULTIVIEW_VIEW_2 },
    { CL1_MHU3_CL1_CL0_TX_IRQ, MOD_GICX00_MULTIVIEW_VIEW_2 },
};

/* Application Processor redistributor to view mapping table */
static const struct mod_gicx00_multiview_redistributor_map
    ap_redistributor_map[] = {
        { AP_GICR_BASE_VIEW0_0_0, MOD_GICX00_MULTIVIEW_VIEW_1 },
        { AP_GICR_BASE_VIEW0_0_1, MOD_GICX00_MULTIVIEW_VIEW_1 },
        { AP_GICR_BASE_VIEW0_0_2, MOD_GICX00_MULTIVIEW_VIEW_1 },
        { AP_GICR_BASE_VIEW0_0_3, MOD_GICX00_MULTIVIEW_VIEW_1 },
        { AP_GICR_BASE_VIEW0_1_0, MOD_GICX00_MULTIVIEW_VIEW_1 },
        { AP_GICR_BASE_VIEW0_1_1, MOD_GICX00_MULTIVIEW_VIEW_1 },
        { AP_GICR_BASE_VIEW0_1_2, MOD_GICX00_MULTIVIEW_VIEW_1 },
        { AP_GICR_BASE_VIEW0_1_3, MOD_GICX00_MULTIVIEW_VIEW_1 },
        { AP_GICR_BASE_VIEW0_2_0, MOD_GICX00_MULTIVIEW_VIEW_1 },
        { AP_GICR_BASE_VIEW0_2_1, MOD_GICX00_MULTIVIEW_VIEW_1 },
        { AP_GICR_BASE_VIEW0_2_2, MOD_GICX00_MULTIVIEW_VIEW_1 },
        { AP_GICR_BASE_VIEW0_2_3, MOD_GICX00_MULTIVIEW_VIEW_1 },
        { AP_GICR_BASE_VIEW0_3_0, MOD_GICX00_MULTIVIEW_VIEW_1 },
        { AP_GICR_BASE_VIEW0_3_1, MOD_GICX00_MULTIVIEW_VIEW_1 },
        { AP_GICR_BASE_VIEW0_3_2, MOD_GICX00_MULTIVIEW_VIEW_1 },
        { AP_GICR_BASE_VIEW0_3_3, MOD_GICX00_MULTIVIEW_VIEW_1 },
    };

enum ap_spi_map_idx {
    MOD_GICX00_IDX_AP_CMN_PMU,
    MOD_GICX00_IDX_AP_NS_TIMER,
    MOD_GICX00_IDX_AP_NS_WDOG,
    MOD_GICX00_IDX_AP_NS_UART,
    MOD_GICX00_IDX_AP_CPU_RAS_FFH_IRQ,
    MOD_GICX00_IDX_AP_SCP_RAS_FFH_IRQ,
    MOD_GICX00_IDX_AP_SMMU_PMCG_NS_COMBINED_IRQ,
    MOD_GICX00_IDX_AP_SMMU_NS_COMBINED_IRQ,
    MOD_GICX00_IDX_AP_MHU3_AP2SI0_NS,
    MOD_GICX00_IDX_AP_MHU3_SI02AP_NS,
    MOD_GICX00_IDX_AP_CLUSTER0_DSU_PMU,
    MOD_GICX00_IDX_AP_CLUSTER1_DSU_PMU,
    MOD_GICX00_IDX_AP_CLUSTER2_DSU_PMU,
    MOD_GICX00_IDX_AP_CLUSTER3_DSU_PMU,
    MOD_GICX00_IDX_AP_VIRTIO_BLOCK_0,
    MOD_GICX00_IDX_AP_VIRTIO_BLOCK_1,
    MOD_GICX00_IDX_AP_VIRTIO_BLOCK_2,
    MOD_GICX00_IDX_AP_VIRTIO_BLOCK_3,
    MOD_GICX00_IDX_AP_VIRTIO_NET,
    MOD_GICX00_IDX_AP_VIRTIO_RNG,
    MOD_GICX00_IDX_AP_RTC,
    MOD_GICX00_IDX_AP_MHU3_AP2SI1_NS,
    MOD_GICX00_IDX_AP_MHU3_SI12AP_NS,
    MOD_GICX00_IDX_BASE_COUNT, /* End of base config */
    MOD_GICX00_IDX_VC_GPU_TCU_EVENTQ = MOD_GICX00_IDX_BASE_COUNT,
    MOD_GICX00_IDX_VC_GPU_TCU_CMDSYNC,
    MOD_GICX00_IDX_VC_GPU_TCU_GLOBAL,
    MOD_GICX00_IDX_VC_GPU_IRQSYS0,
    MOD_GICX00_IDX_VC_GPU_RG0,
    MOD_GICX00_IDX_VC_GPU_RG1,
    MOD_GICX00_IDX_VC_GPU_RG2,
    MOD_GICX00_IDX_VC_GPU_RG3,
    MOD_GICX00_IDX_VC_GPU_PC0,
    MOD_GICX00_IDX_VC_GPU_PC1,
    MOD_GICX00_IDX_VC_GPU_PC2,
    MOD_GICX00_IDX_VC_GPU_PC3,
    MOD_GICX00_IDX_VC_GPU_AW0,
    MOD_GICX00_IDX_VC_ISP0,
    MOD_GICX00_IDX_COUNT,
};

/* Application Processor SPI to view mapping table */
static const struct mod_gicx00_multiview_spi_map
    ap_spi_map[MOD_GICX00_IDX_COUNT] = {
        /* Application Processor SPI for view 1 */
        [MOD_GICX00_IDX_AP_CMN_PMU] = { AP_CMN_PMU_IRQ,
                                        MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_AP_NS_TIMER] = { AP_NS_TIMER_IRQ,
                                         MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_AP_NS_WDOG] = { AP_NS_WDOG_IRQ,
                                        MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_AP_NS_UART] = { AP_NS_UART_IRQ,
                                        MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_AP_CPU_RAS_FFH_IRQ] = { AP_CPU_RAS_FFH_IRQ,
                                                MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_AP_SCP_RAS_FFH_IRQ] = { AP_SCP_RAS_FFH_IRQ,
                                                MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_AP_SMMU_PMCG_NS_COMBINED_IRQ] = {
            AP_SMMU_PMCG_NS_COMBINED_IRQ,
            MOD_GICX00_MULTIVIEW_VIEW_1,
        },
        [MOD_GICX00_IDX_AP_SMMU_NS_COMBINED_IRQ] = { AP_SMMU_NS_COMBINED_IRQ,
                                                     MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_AP_MHU3_AP2SI0_NS] = { AP_MHU3_AP2SI0_NS_IRQ,
                                               MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_AP_MHU3_SI02AP_NS] = { AP_MHU3_SI02AP_NS_IRQ,
                                               MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_AP_CLUSTER0_DSU_PMU] = { AP_CLUSTER0_DSU_PMU_IRQ,
                                                 MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_AP_CLUSTER1_DSU_PMU] = { AP_CLUSTER1_DSU_PMU_IRQ,
                                                 MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_AP_CLUSTER2_DSU_PMU] = { AP_CLUSTER2_DSU_PMU_IRQ,
                                                 MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_AP_CLUSTER3_DSU_PMU] = { AP_CLUSTER3_DSU_PMU_IRQ,
                                                 MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_AP_VIRTIO_BLOCK_0] = { AP_VIRTIO_BLOCK_0_IRQ,
                                               MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_AP_VIRTIO_BLOCK_1] = { AP_VIRTIO_BLOCK_1_IRQ,
                                               MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_AP_VIRTIO_BLOCK_2] = { AP_VIRTIO_BLOCK_2_IRQ,
                                               MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_AP_VIRTIO_BLOCK_3] = { AP_VIRTIO_BLOCK_3_IRQ,
                                               MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_AP_VIRTIO_NET] = { AP_VIRTIO_NET_IRQ,
                                           MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_AP_VIRTIO_RNG] = { AP_VIRTIO_RNG_IRQ,
                                           MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_AP_RTC] = { AP_RTC_IRQ, MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_AP_MHU3_AP2SI1_NS] = { AP_MHU3_AP2SI1_NS_IRQ,
                                               MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_AP_MHU3_SI12AP_NS] = { AP_MHU3_SI12AP_NS_IRQ,
                                               MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_VC_GPU_TCU_EVENTQ] = { VC_GPU_TCU_EVENTQ_IRQ,
                                               MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_VC_GPU_TCU_CMDSYNC] = { VC_GPU_TCU_CMDSYNC_IRQ,
                                                MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_VC_GPU_TCU_GLOBAL] = { VC_GPU_TCU_GLOBAL_IRQ,
                                               MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_VC_GPU_IRQSYS0] = { VC_GPU_IRQSYS0_IRQ,
                                            MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_VC_GPU_RG0] = { VC_GPU_RG0_IRQ,
                                        MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_VC_GPU_RG1] = { VC_GPU_RG1_IRQ,
                                        MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_VC_GPU_RG2] = { VC_GPU_RG2_IRQ,
                                        MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_VC_GPU_RG3] = { VC_GPU_RG3_IRQ,
                                        MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_VC_GPU_PC0] = { VC_GPU_PC0_IRQ,
                                        MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_VC_GPU_PC1] = { VC_GPU_PC1_IRQ,
                                        MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_VC_GPU_PC2] = { VC_GPU_PC2_IRQ,
                                        MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_VC_GPU_PC3] = { VC_GPU_PC3_IRQ,
                                        MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_VC_GPU_AW0] = { VC_GPU_AW0_IRQ,
                                        MOD_GICX00_MULTIVIEW_VIEW_1 },
        [MOD_GICX00_IDX_VC_ISP0] = { VC_ISP0_IRQ, MOD_GICX00_MULTIVIEW_VIEW_1 },
    };

static const struct mod_gicx00_multiview_config si_config_data = {
    .gicd_base = SI0_GICD_BASE_VIEW0,
    .redistributor_map = si_redistributor_map,
    .redistributor_map_count = FWK_ARRAY_SIZE(si_redistributor_map),
    .spi_map = si_spi_map,
    .spi_map_count = FWK_ARRAY_SIZE(si_spi_map),
    .delayed = false,
};

static struct mod_gicx00_multiview_config ap_config_data = {
    .gicd_base = AP_GICD_BASE_VIEW0,
    .redistributor_map = ap_redistributor_map,
    .redistributor_map_count = FWK_ARRAY_SIZE(ap_redistributor_map),
    .spi_map = ap_spi_map,
    .spi_map_count = FWK_ARRAY_SIZE(ap_spi_map),
    /* AP GIC multiview needs to be configured after the CMN configuration */
    .delayed = true,
};

static const struct fwk_element gic_multiview_table[] = {
    [0] = {
        .name = "SI",
        .data = &si_config_data,
    },
    [1] = {
        .name = "AP",
        .data = &ap_config_data,
    },
    [2] = { 0 },
};

static const struct fwk_element *gic_multiview_get_table(fwk_id_t module_id)
{
    int status;
    const struct mod_sid_info *system_info;

    status = mod_sid_get_system_info(&system_info);
    fwk_assert(status == FWK_SUCCESS);

    /* Set the map size according to the system configuration */
    if ((system_info->config_number & SID_SYSTEM_CFG_VC_PRESENT_MASK) == 0) {
        ap_config_data.spi_map_count = MOD_GICX00_IDX_BASE_COUNT;
    }

    return gic_multiview_table;
}

const struct fwk_module_config config_gicx00_multiview = {
    .elements = FWK_MODULE_DYNAMIC_ELEMENTS(gic_multiview_get_table),
};
