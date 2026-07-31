/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "internal/ap_ras_handler.h"
#include "internal/cmn_s3_ras_handler.h"
#include "internal/gic_720ae/gic_720ae_ras_handler.h"
#include "internal/r82ae/r82ae_ras_handler.h"
#include "si0_cfgd_ssu.h"
#include "si0_cfgd_transport.h"
#include "si0_fmu_idx.h"
#include "si0_fmu_idx.h"
#include "si0_mmap.h"

#include <mod_fmu.h>
#include <mod_ras_handlers.h>

#include <fwk_element.h>
#include <fwk_id.h>
#include <fwk_module.h>

/* Add priority for RAS interrupts */
#define RAS_INTR_PRIORITY        (0x10)
#define RAS_DESC_TYPE_ISR          (0U)
#define RAS_DESC_TYPE_NOTIFICATION (1U)

/* SI GIC */
#define SI0_GIC_FMU_DEVICE_IDX   0x04
#define SI0_GIC_FMU_CE_NODE_IDX  0xC9
#define SI0_GIC_FMU_NCE_NODE_IDX 0xCA
#define SI0_GIC_FMU_SM_IDX       0x10

/* AP GIC */
#define AP_GIC_RAS_FAULT_INT 348
#define AP_GIC_RAS_ERROR_INT 349

/* CMN S3(AE) FMU node IDs */
#define CMN_S3_FMU_DEVICE_IDX       0x01U
#define CMN_S3_FMU_ERRS_NODE_IDX    60U
#define CMN_S3_FMU_FAULTS_NODE_IDX  61U
#define CMN_S3_FMU_ERRNS_NODE_IDX   62U
#define CMN_S3_FMU_FAULTNS_NODE_IDX 63U
#define CMN_S3_FMU_SM_IDX           0x10U

/* R82AE FMU RAS notification node and device indexes definitions */
#define SI0_R82AE_FMU_SM_IDX (0x10)

#define SI0_R82AE_CL0_COMPLEX_FHI_NODE_IDX (0x00)
#define SI0_R82AE_CL0_COMPLEX_ERI_NODE_IDX (0x01)
#define SI0_R82AE_CL0_COMPLEX_CRI_NODE_IDX (0x02)
#define SI0_R82AE_CL0_CORE_FHI_NODE_IDX    (0x17)
#define SI0_R82AE_CL0_CORE_ERI_NODE_IDX    (0x18)

/*
 * RAS Components
 */
enum ras_ip_idx {
    CPU_CL0 = 0,
    CPU_CL1,
    CPU_CL2,
    CPU_CL3,
    A720AE_AP_GIC_FAULT,
    A720AE_AP_GIC_ERROR,
    SI_GIC_FMU,
    CMN_S3_FMU_ERR,
    CMN_S3_FMU_FAULT,
    SI_R82AE_CL0_CORE_FHI_FMU,
    SI_R82AE_CL0_CORE_ERI_FMU,
    SI_R82AE_CL0_COMPLEX_FHI_FMU,
    SI_R82AE_CL0_COMPLEX_ERI_FMU,
    SI_R82AE_CL0_COMPLEX_CRI_FMU,
    SI_R82AE_CL1_CORE0_FHI_FMU,
    SI_R82AE_CL1_CORE0_ERI_FMU,
    SI_R82AE_CL1_CORE1_FHI_FMU,
    SI_R82AE_CL1_CORE1_ERI_FMU,
    SI_R82AE_CL1_CORE2_FHI_FMU,
    SI_R82AE_CL1_CORE2_ERI_FMU,
    SI_R82AE_CL1_CORE3_FHI_FMU,
    SI_R82AE_CL1_CORE3_ERI_FMU,
    SI_R82AE_CL1_COMPLEX_FHI_FMU,
    SI_R82AE_CL1_COMPLEX_ERI_FMU,
    SI_R82AE_CL1_COMPLEX_CRI_FMU,
    COMPONENT_END,
};

static const struct fwk_element ras_config_table[] = {
    [CPU_CL0] = {
        .name = "Cluster0 Fault IRQ",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_ISR,
            .isr_desc = {
                .interrupt_no = CLUSTER0_ERR_INT,
                .ip_type  = TYPE_CPU_IP,
                .interrupt_trigger_type = GIC_LEVEL_TRIGGER_INTR,
                .interrupt_priority = RAS_INTR_PRIORITY,
                .intr_func = ap_cpu_intr_handler,
                .init_func = ap_cpu_ras_init,
                .cpu = {
                    .pe_ids = ap_cpu_cluster_data[0].pe_ids,
                    .pe_count = FWK_ARRAY_SIZE(ap_cpu_cluster_data[0].pe_ids),
                    .err_records_base = ap_cpu_cluster_data[0].error_records,
                    .err_record_count = FWK_ARRAY_SIZE(ap_cpu_cluster_data[0].error_records),
                    .ppu_base = ap_cpu_cluster_data[0].ppu_regs,
                    .ppu_count = FWK_ARRAY_SIZE(ap_cpu_cluster_data[0].ppu_regs),
                },
            },
        }),
    },
    [CPU_CL1] = {
        .name = "Cluster1 Fault IRQ",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_ISR,
            .isr_desc = {
                .interrupt_no = CLUSTER1_ERR_INT,
                .ip_type  = TYPE_CPU_IP,
                .interrupt_trigger_type = GIC_LEVEL_TRIGGER_INTR,
                .interrupt_priority = RAS_INTR_PRIORITY,
                .intr_func = ap_cpu_intr_handler,
                .init_func = ap_cpu_ras_init,
                .cpu = {
                    .pe_ids = ap_cpu_cluster_data[1].pe_ids,
                    .pe_count = FWK_ARRAY_SIZE(ap_cpu_cluster_data[1].pe_ids),
                    .err_records_base = ap_cpu_cluster_data[1].error_records,
                    .err_record_count = FWK_ARRAY_SIZE(ap_cpu_cluster_data[1].error_records),
                    .ppu_base = ap_cpu_cluster_data[1].ppu_regs,
                    .ppu_count = FWK_ARRAY_SIZE(ap_cpu_cluster_data[1].ppu_regs),
                },
            },
        }),
    },
    [CPU_CL2] = {
        .name = "Cluster2 Fault IRQ",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_ISR,
            .isr_desc = {
                .interrupt_no = CLUSTER2_ERR_INT,
                .ip_type  = TYPE_CPU_IP,
                .interrupt_trigger_type = GIC_LEVEL_TRIGGER_INTR,
                .interrupt_priority = RAS_INTR_PRIORITY,
                .intr_func = ap_cpu_intr_handler,
                .init_func = ap_cpu_ras_init,
                .cpu = {
                    .pe_ids = ap_cpu_cluster_data[2].pe_ids,
                    .pe_count = FWK_ARRAY_SIZE(ap_cpu_cluster_data[2].pe_ids),
                    .err_records_base = ap_cpu_cluster_data[2].error_records,
                    .err_record_count = FWK_ARRAY_SIZE(ap_cpu_cluster_data[2].error_records),
                    .ppu_base = ap_cpu_cluster_data[2].ppu_regs,
                    .ppu_count = FWK_ARRAY_SIZE(ap_cpu_cluster_data[2].ppu_regs),
                },
            },
        }),
    },
    [CPU_CL3] = {
        .name = "Cluster3 Fault IRQ",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_ISR,
            .isr_desc = {
                .interrupt_no = CLUSTER3_ERR_INT,
                .ip_type  = TYPE_CPU_IP,
                .interrupt_trigger_type = GIC_LEVEL_TRIGGER_INTR,
                .interrupt_priority = RAS_INTR_PRIORITY,
                .intr_func = ap_cpu_intr_handler,
                .init_func = ap_cpu_ras_init,
                .cpu = {
                    .pe_ids = ap_cpu_cluster_data[3].pe_ids,
                    .pe_count = FWK_ARRAY_SIZE(ap_cpu_cluster_data[3].pe_ids),
                    .err_records_base = ap_cpu_cluster_data[3].error_records,
                    .err_record_count = FWK_ARRAY_SIZE(ap_cpu_cluster_data[3].error_records),
                    .ppu_base = ap_cpu_cluster_data[3].ppu_regs,
                    .ppu_count = FWK_ARRAY_SIZE(ap_cpu_cluster_data[3].ppu_regs),
                },
            },
        }),
    },
        [A720AE_AP_GIC_FAULT] = {
        .name = "A720AE_AP_GIC_FAULT_IRQ",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_ISR,
            .isr_desc = {
                .interrupt_no = AP_GIC_RAS_FAULT_INT,
                .ip_type  = TYPE_GIC_IP,
                .interrupt_trigger_type = GIC_LEVEL_TRIGGER_INTR,
                .interrupt_priority = RAS_INTR_PRIORITY,
                .intr_func = gic_720ae_ras_interrupt_handler,
                .init_func = gic_720ae_ras_init,
                .start_func = gic_720ae_ras_start,
                .ras_handle = NULL,
                .gic = {
                    .base = SI0_ATW6_AP_GIC_BASE,
                },
            },
        }),
    },
    [A720AE_AP_GIC_ERROR] = {
        .name = "A720AE_AP_GIC_ERROR_IRQ",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_ISR,
            .isr_desc = {
                .interrupt_no = AP_GIC_RAS_ERROR_INT,
                .ip_type  = TYPE_GIC_IP,
                .interrupt_trigger_type = GIC_LEVEL_TRIGGER_INTR,
                .interrupt_priority = RAS_INTR_PRIORITY,
                .intr_func = gic_720ae_ras_interrupt_handler,
                .init_func = gic_720ae_ras_init,
                .start_func = gic_720ae_ras_start,
                .ras_handle = NULL,
                .gic = {
                    .base = SI0_ATW6_AP_GIC_BASE,
                },
            },
        }),
    },
    [SI_GIC_FMU] = {
        .name = "SI GIC FMU",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_NOTIFICATION,
            .notify_desc = {
                .device_idx = SI0_GIC_FMU_DEVICE_IDX,
                .node_ce_idx = SI0_GIC_FMU_CE_NODE_IDX,
                .node_nce_idx = SI0_GIC_FMU_NCE_NODE_IDX,
                .sm_idx = SI0_GIC_FMU_SM_IDX,
                .notify_func = gic_720ae_fmu_notify_handler,
                .snapshot_func = gic_720ae_take_snapshot_and_clear_status,
                .init_func = gic_720ae_ras_init,
                .start_func = gic_720ae_ras_start,
                .base = SI0_GIC_BASE,
            },
        }),
    },
    [CMN_S3_FMU_ERR] = {
        .name = "CMN S3(AE) FMU ERR",
        .data = &((struct mod_ras_desc) {
            .type = MOD_RAS_DESC_TYPE_NOTIFICATION,
            .notify_desc = {
                .device_idx = CMN_S3_FMU_DEVICE_IDX,
                .node_ce_idx = CMN_S3_FMU_ERRS_NODE_IDX,
                .node_nce_idx = CMN_S3_FMU_ERRNS_NODE_IDX,
                .sm_idx = CMN_S3_FMU_SM_IDX,
                .notify_func = cmn_s3_ras_fmu_notify_handler,
                .snapshot_func = cmn_s3_ras_take_snapshot_and_clear_status,
                .init_func = cmn_s3_ras_start,
                .base = SI0_CMN_BASE,
            },
        }),
    },
    [CMN_S3_FMU_FAULT] = {
        .name = "CMN S3(AE) FMU FAULT",
        .data = &((struct mod_ras_desc) {
            .type = MOD_RAS_DESC_TYPE_NOTIFICATION,
            .notify_desc = {
                .device_idx = CMN_S3_FMU_DEVICE_IDX,
                .node_ce_idx = CMN_S3_FMU_FAULTS_NODE_IDX,
                .node_nce_idx = CMN_S3_FMU_FAULTNS_NODE_IDX,
                .sm_idx = CMN_S3_FMU_SM_IDX,
                .notify_func = cmn_s3_ras_fmu_notify_handler,
                .snapshot_func = cmn_s3_ras_take_snapshot_and_clear_status,
                .init_func = cmn_s3_ras_start,
                .base = SI0_CMN_BASE,
            },
        }),
    },
    [SI_R82AE_CL0_CORE_FHI_FMU] = {
        .name = "SI CL0 R82AE CORE FHI FMU",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_NOTIFICATION,
            .notify_desc = {
                .device_idx = SI0_R82AE_CL0_CORE_FHI_FMU,
                .node_ce_idx = SI0_R82AE_CL0_CORE_FHI_NODE_IDX,
                .node_nce_idx = SI0_R82AE_CL0_CORE_FHI_NODE_IDX,
                .sm_idx = SI0_R82AE_FMU_SM_IDX,
                .notify_func = r82ae_notify_handler,
                .snapshot_func = r82ae_take_snapshot_and_clear_status,
                .init_func = r82ae_ras_init,
                .start_func = r82ae_ras_start,
                .start_mode = MOD_RAS_START_MODE_IMMEDIATE,
                .base = SI0_CL0_CORE0_RAS_BASE,
            },
        }),
    },
    [SI_R82AE_CL0_CORE_ERI_FMU] = {
        .name = "SI CL0 R82AE CORE ERI FMU",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_NOTIFICATION,
            .notify_desc = {
                .device_idx = SI0_R82AE_CL0_CORE_ERI_FMU,
                .node_ce_idx = SI0_R82AE_CL0_CORE_ERI_NODE_IDX,
                .node_nce_idx = SI0_R82AE_CL0_CORE_ERI_NODE_IDX,
                .sm_idx = SI0_R82AE_FMU_SM_IDX,
                .notify_func = r82ae_notify_handler,
                .snapshot_func = r82ae_take_snapshot_and_clear_status,
                .init_func = r82ae_ras_init,
                .start_func = r82ae_ras_start,
                .start_mode = MOD_RAS_START_MODE_IMMEDIATE,
                .base = SI0_CL0_CORE0_RAS_BASE,
            },
        }),
    },
    [SI_R82AE_CL0_COMPLEX_FHI_FMU] = {
        .name = "SI CL0 R82AE complex FHI FMU",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_NOTIFICATION,
            .notify_desc = {
                .device_idx = SI0_R82AE_CL0_COMPLEX_FHI_FMU,
                .node_ce_idx = SI0_R82AE_CL0_COMPLEX_FHI_NODE_IDX,
                .node_nce_idx = SI0_R82AE_CL0_COMPLEX_FHI_NODE_IDX,
                .sm_idx = SI0_R82AE_FMU_SM_IDX,
                .notify_func = r82ae_notify_handler,
                .snapshot_func = r82ae_take_snapshot_and_clear_status,
                .init_func = r82ae_ras_init,
                .start_func = r82ae_ras_start,
                .start_mode = MOD_RAS_START_MODE_IMMEDIATE,
                .base = SI0_CL0_CORE0_RAS_BASE,
            },
        }),
    },
    [SI_R82AE_CL0_COMPLEX_ERI_FMU] = {
        .name = "SI CL0 R82AE complex ERI FMU",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_NOTIFICATION,
            .notify_desc = {
                .device_idx = SI0_R82AE_CL0_COMPLEX_ERI_FMU,
                .node_ce_idx = SI0_R82AE_CL0_COMPLEX_ERI_NODE_IDX,
                .node_nce_idx = SI0_R82AE_CL0_COMPLEX_ERI_NODE_IDX,
                .sm_idx = SI0_R82AE_FMU_SM_IDX,
                .notify_func = r82ae_notify_handler,
                .snapshot_func = r82ae_take_snapshot_and_clear_status,
                .init_func = r82ae_ras_init,
                .start_func = r82ae_ras_start,
                .start_mode = MOD_RAS_START_MODE_IMMEDIATE,
                .base = SI0_CL0_CORE0_RAS_BASE,
            },
        }),
    },
    [SI_R82AE_CL0_COMPLEX_CRI_FMU] = {
        .name = "SI CL0 R82AE complex CRI FMU",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_NOTIFICATION,
            .notify_desc = {
                .device_idx = SI0_R82AE_CL0_COMPLEX_CRI_FMU,
                .node_ce_idx = SI0_R82AE_CL0_COMPLEX_CRI_NODE_IDX,
                .node_nce_idx = SI0_R82AE_CL0_COMPLEX_CRI_NODE_IDX,
                .sm_idx = SI0_R82AE_FMU_SM_IDX,
                .notify_func = r82ae_notify_handler,
                .snapshot_func = r82ae_take_snapshot_and_clear_status,
                .init_func = r82ae_ras_init,
                .start_func = r82ae_ras_start,
                .start_mode = MOD_RAS_START_MODE_IMMEDIATE,
                .base = SI0_CL0_CORE0_RAS_BASE,
            },
        }),
    },
    [SI_R82AE_CL1_CORE0_FHI_FMU] = {
        .name = "SI CL1 R82AE CORE0 FHI FMU",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_NOTIFICATION,
            .notify_desc = {
                .device_idx = SI0_R82AE_CL1_CORE0_FHI_FMU,
                .node_ce_idx = SI0_R82AE_CL1_CORE0_FHI_NODE_IDX,
                .node_nce_idx = SI0_R82AE_CL1_CORE0_FHI_NODE_IDX,
                .sm_idx = SI0_R82AE_FMU_SM_IDX,
                .notify_func = r82ae_notify_handler,
                .snapshot_func = r82ae_take_snapshot_and_clear_status,
                .init_func = r82ae_ras_init,
                .start_func = r82ae_ras_start,
                .start_mode = MOD_RAS_START_MODE_ON_EVENT,
                .base = SI0_CL1_CORE0_RAS_BASE,
            },
        }),
    },
    [SI_R82AE_CL1_CORE0_ERI_FMU] = {
        .name = "SI CL1 R82AE CORE0 ERI FMU",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_NOTIFICATION,
            .notify_desc = {
                .device_idx = SI0_R82AE_CL1_CORE0_ERI_FMU,
                .node_ce_idx = SI0_R82AE_CL1_CORE0_ERI_NODE_IDX,
                .node_nce_idx = SI0_R82AE_CL1_CORE0_ERI_NODE_IDX,
                .sm_idx = SI0_R82AE_FMU_SM_IDX,
                .notify_func = r82ae_notify_handler,
                .snapshot_func = r82ae_take_snapshot_and_clear_status,
                .init_func = r82ae_ras_init,
                .start_func = r82ae_ras_start,
                .start_mode = MOD_RAS_START_MODE_ON_EVENT,
                .base = SI0_CL1_CORE0_RAS_BASE,
            },
        }),
    },
    [SI_R82AE_CL1_CORE1_FHI_FMU] = {
        .name = "SI CL1 R82AE CORE1 FHI FMU",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_NOTIFICATION,
            .notify_desc = {
                .device_idx = SI0_R82AE_CL1_CORE1_FHI_FMU,
                .node_ce_idx = SI0_R82AE_CL1_CORE1_FHI_NODE_IDX,
                .node_nce_idx = SI0_R82AE_CL1_CORE1_FHI_NODE_IDX,
                .sm_idx = SI0_R82AE_FMU_SM_IDX,
                .notify_func = r82ae_notify_handler,
                .snapshot_func = r82ae_take_snapshot_and_clear_status,
                .init_func = r82ae_ras_init,
                .start_func = r82ae_ras_start,
                .start_mode = MOD_RAS_START_MODE_ON_EVENT,
                .base = SI0_CL1_CORE1_RAS_BASE,
            },
        }),
    },
    [SI_R82AE_CL1_CORE1_ERI_FMU] = {
        .name = "SI CL1 R82AE CORE1 ERI FMU",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_NOTIFICATION,
            .notify_desc = {
                .device_idx = SI0_R82AE_CL1_CORE1_ERI_FMU,
                .node_ce_idx = SI0_R82AE_CL1_CORE1_ERI_NODE_IDX,
                .node_nce_idx = SI0_R82AE_CL1_CORE1_ERI_NODE_IDX,
                .sm_idx = SI0_R82AE_FMU_SM_IDX,
                .notify_func = r82ae_notify_handler,
                .snapshot_func = r82ae_take_snapshot_and_clear_status,
                .init_func = r82ae_ras_init,
                .start_func = r82ae_ras_start,
                .start_mode = MOD_RAS_START_MODE_ON_EVENT,
                .base = SI0_CL1_CORE1_RAS_BASE,
            },
        }),
    },
    [SI_R82AE_CL1_CORE2_FHI_FMU] = {
        .name = "SI CL1 R82AE CORE2 FHI FMU",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_NOTIFICATION,
            .notify_desc = {
                .device_idx = SI0_R82AE_CL1_CORE2_FHI_FMU,
                .node_ce_idx = SI0_R82AE_CL1_CORE2_FHI_NODE_IDX,
                .node_nce_idx = SI0_R82AE_CL1_CORE2_FHI_NODE_IDX,
                .sm_idx = SI0_R82AE_FMU_SM_IDX,
                .notify_func = r82ae_notify_handler,
                .snapshot_func = r82ae_take_snapshot_and_clear_status,
                .init_func = r82ae_ras_init,
                .start_func = r82ae_ras_start,
                .start_mode = MOD_RAS_START_MODE_ON_EVENT,
                .base = SI0_CL1_CORE2_RAS_BASE,
            },
        }),
    },
    [SI_R82AE_CL1_CORE2_ERI_FMU] = {
        .name = "SI CL1 R82AE CORE2 ERI FMU",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_NOTIFICATION,
            .notify_desc = {
                .device_idx = SI0_R82AE_CL1_CORE2_ERI_FMU,
                .node_ce_idx = SI0_R82AE_CL1_CORE2_ERI_NODE_IDX,
                .node_nce_idx = SI0_R82AE_CL1_CORE2_ERI_NODE_IDX,
                .sm_idx = SI0_R82AE_FMU_SM_IDX,
                .notify_func = r82ae_notify_handler,
                .snapshot_func = r82ae_take_snapshot_and_clear_status,
                .init_func = r82ae_ras_init,
                .start_func = r82ae_ras_start,
                .start_mode = MOD_RAS_START_MODE_ON_EVENT,
                .base = SI0_CL1_CORE2_RAS_BASE,
            },
        }),
    },
    [SI_R82AE_CL1_CORE3_FHI_FMU] = {
        .name = "SI CL1 R82AE CORE3 FHI FMU",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_NOTIFICATION,
            .notify_desc = {
                .device_idx = SI0_R82AE_CL1_CORE3_FHI_FMU,
                .node_ce_idx = SI0_R82AE_CL1_CORE3_FHI_NODE_IDX,
                .node_nce_idx = SI0_R82AE_CL1_CORE3_FHI_NODE_IDX,
                .sm_idx = SI0_R82AE_FMU_SM_IDX,
                .notify_func = r82ae_notify_handler,
                .snapshot_func = r82ae_take_snapshot_and_clear_status,
                .init_func = r82ae_ras_init,
                .start_func = r82ae_ras_start,
                .start_mode = MOD_RAS_START_MODE_ON_EVENT,
                .base = SI0_CL1_CORE3_RAS_BASE,
            },
        }),
    },
    [SI_R82AE_CL1_CORE3_ERI_FMU] = {
        .name = "SI CL1 R82AE CORE3 ERI FMU",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_NOTIFICATION,
            .notify_desc = {
                .device_idx = SI0_R82AE_CL1_CORE3_ERI_FMU,
                .node_ce_idx = SI0_R82AE_CL1_CORE3_ERI_NODE_IDX,
                .node_nce_idx = SI0_R82AE_CL1_CORE3_ERI_NODE_IDX,
                .sm_idx = SI0_R82AE_FMU_SM_IDX,
                .notify_func = r82ae_notify_handler,
                .snapshot_func = r82ae_take_snapshot_and_clear_status,
                .init_func = r82ae_ras_init,
                .start_func = r82ae_ras_start,
                .start_mode = MOD_RAS_START_MODE_ON_EVENT,
                .base = SI0_CL1_CORE3_RAS_BASE,
            },
        }),
    },
    [SI_R82AE_CL1_COMPLEX_FHI_FMU] = {
        .name = "SI CL1 R82AE complex FHI FMU",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_NOTIFICATION,
            .notify_desc = {
                .device_idx = SI0_R82AE_CL1_COMPLEX_FHI_FMU,
                .node_ce_idx = SI0_R82AE_CL1_COMPLEX_FHI_NODE_IDX,
                .node_nce_idx = SI0_R82AE_CL1_COMPLEX_FHI_NODE_IDX,
                .sm_idx = SI0_R82AE_FMU_SM_IDX,
                .notify_func = r82ae_notify_handler,
                .snapshot_func = r82ae_take_snapshot_and_clear_status,
                .init_func = r82ae_ras_init,
                .start_func = r82ae_ras_start,
                .start_mode = MOD_RAS_START_MODE_ON_EVENT,
                .base = SI0_CL1_CORE0_RAS_BASE,
            },
        }),
    },
    [SI_R82AE_CL1_COMPLEX_ERI_FMU] = {
        .name = "SI CL1 R82AE complex ERI FMU",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_NOTIFICATION,
            .notify_desc = {
                .device_idx = SI0_R82AE_CL1_COMPLEX_ERI_FMU,
                .node_ce_idx = SI0_R82AE_CL1_COMPLEX_ERI_NODE_IDX,
                .node_nce_idx = SI0_R82AE_CL1_COMPLEX_ERI_NODE_IDX,
                .sm_idx = SI0_R82AE_FMU_SM_IDX,
                .notify_func = r82ae_notify_handler,
                .snapshot_func = r82ae_take_snapshot_and_clear_status,
                .init_func = r82ae_ras_init,
                .start_func = r82ae_ras_start,
                .start_mode = MOD_RAS_START_MODE_ON_EVENT,
                .base = SI0_CL1_CORE0_RAS_BASE,
            },
        }),
    },
    [SI_R82AE_CL1_COMPLEX_CRI_FMU] = {
        .name = "SI CL1 R82AE complex CRI FMU",
        .data = &((struct mod_ras_desc) {
            .type = RAS_DESC_TYPE_NOTIFICATION,
            .notify_desc = {
                .device_idx = SI0_R82AE_CL1_COMPLEX_CRI_FMU,
                .node_ce_idx = SI0_R82AE_CL1_COMPLEX_CRI_NODE_IDX,
                .node_nce_idx = SI0_R82AE_CL1_COMPLEX_CRI_NODE_IDX,
                .sm_idx = SI0_R82AE_FMU_SM_IDX,
                .notify_func = r82ae_notify_handler,
                .snapshot_func = r82ae_take_snapshot_and_clear_status,
                .init_func = r82ae_ras_init,
                .start_func = r82ae_ras_start,
                .start_mode = MOD_RAS_START_MODE_ON_EVENT,
                .base = SI0_CL1_CORE0_RAS_BASE,
            },
        }),
    },
    [COMPONENT_END]={0},
};

const struct fwk_module_config config_ras_handlers = {
    .data = &((struct mod_ras_config){
        .ssu_sys_elem_id =
            FWK_ID_ELEMENT(FWK_MODULE_IDX_SSU, CONFIG_SSU_ELEMENT_IDX),
    }),
    .elements = FWK_MODULE_STATIC_ELEMENTS_PTR(ras_config_table),
};
