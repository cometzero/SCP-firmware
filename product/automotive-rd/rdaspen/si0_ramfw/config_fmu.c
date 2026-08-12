/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "si0_fmu_idx.h"
#include "si0_irq.h"
#include "si0_mmap.h"

#include <mod_fmu.h>

#include <fwk_macros.h>
#include <fwk_module.h>

extern struct mod_fmu_impl_api mod_fmu_system_api;
extern struct mod_fmu_impl_api mod_fmu_gic_api;
extern struct mod_fmu_impl_api mod_ni710ae_fmu_api;

/*
 * Hardware routing data
 */
#define FMU_ROUTE(_type, _parent_node)     \
    {                                     \
        .type = MOD_FMU_OUTPUT_##_type,    \
        .parent_node_idx = (_parent_node), \
    }

#define FMU_ROUTING(...)                                                \
    {                                                                   \
        .output_routes =                                                \
            (const struct mod_fmu_output_route[]){ __VA_ARGS__ },       \
        .output_route_count = FWK_ARRAY_SIZE(                           \
            ((const struct mod_fmu_output_route[]){ __VA_ARGS__ })),    \
    }

static const struct mod_fmu_routing_config fmu_routing[SI0_FMU_COUNT] = {
    [SI0_FMU_1] = FMU_ROUTING(FMU_ROUTE(CRI, 0), FMU_ROUTE(FHI, 1)),
    [SI0_FMU_2] = FMU_ROUTING(FMU_ROUTE(CRI, 2), FMU_ROUTE(FHI, 3)),
    [SI0_FMU_3] = FMU_ROUTING(FMU_ROUTE(CRI, 4), FMU_ROUTE(FHI, 5)),
    [SI0_FMU_4] = FMU_ROUTING(FMU_ROUTE(CRI, 6), FMU_ROUTE(FHI, 7)),

    [AP_CL0_NI710AE_FMU] = FMU_ROUTING(FMU_ROUTE(CRI, 3), FMU_ROUTE(FHI, 1), FMU_ROUTE(ERI, 2)),
    [AP_CL1_NI710AE_FMU] = FMU_ROUTING(FMU_ROUTE(CRI, 18), FMU_ROUTE(FHI, 16), FMU_ROUTE(ERI, 17)),
    [AP_CL2_NI710AE_FMU] = FMU_ROUTING(FMU_ROUTE(CRI, 33), FMU_ROUTE(FHI, 31), FMU_ROUTE(ERI, 32)),
    [AP_CL3_NI710AE_FMU] = FMU_ROUTING(FMU_ROUTE(CRI, 48), FMU_ROUTE(FHI, 46), FMU_ROUTE(ERI, 47)),
    [INT_SYS_CTL_NI710AE_FMU] = FMU_ROUTING(FMU_ROUTE(CRI, 68), FMU_ROUTE(FHI, 66), FMU_ROUTE(ERI, 67)),
    [SMB_NI710AE_FMU] = FMU_ROUTING(FMU_ROUTE(CRI, 167), FMU_ROUTE(FHI, 165), FMU_ROUTE(ERI, 166)),

    [AP_GIC_FMU] = FMU_ROUTING(FMU_ROUTE(CRI, 78), FMU_ROUTE(ERI, 77)),
    [SI0_GIC_FMU] = FMU_ROUTING(FMU_ROUTE(CRI, 204), FMU_ROUTE(ERI, 203)),
    [SI0_RSE_CL0_MHU_FMU] = FMU_ROUTING(FMU_ROUTE(CRI, 0), FMU_ROUTE(ERI, 1)),
    [SI0_CL0_RSE_MHU_FMU] = FMU_ROUTING(FMU_ROUTE(CRI, 2), FMU_ROUTE(ERI, 3)),
    [SI0_PC0_CL0_MHU_FMU] = FMU_ROUTING(FMU_ROUTE(CRI, 4), FMU_ROUTE(ERI, 5)),
    [SI0_CL0_PC0_MHU_FMU] = FMU_ROUTING(FMU_ROUTE(CRI, 6), FMU_ROUTE(ERI, 7)),
    [SI0_PC1_CL0_MHU_FMU] = FMU_ROUTING(FMU_ROUTE(CRI, 8), FMU_ROUTE(ERI, 9)),
    [SI0_CL0_PC1_MHU_FMU] = FMU_ROUTING(FMU_ROUTE(CRI, 10), FMU_ROUTE(ERI, 11)),
    [SI0_PC2_CL0_MHU_FMU] = FMU_ROUTING(FMU_ROUTE(CRI, 12), FMU_ROUTE(ERI, 13)),
    [SI0_CL0_PC2_MHU_FMU] = FMU_ROUTING(FMU_ROUTE(CRI, 14), FMU_ROUTE(ERI, 15)),
    [SI0_PC3_CL0_MHU_FMU] = FMU_ROUTING(FMU_ROUTE(CRI, 16), FMU_ROUTE(ERI, 17)),
    [SI0_CL0_PC3_MHU_FMU] = FMU_ROUTING(FMU_ROUTE(CRI, 18), FMU_ROUTE(ERI, 19)),
};

/*
 * Tree topology
 */
#define FMU_TREE_NODE(_parent) \
    {                          \
        .parent = (_parent),   \
    }

static const struct mod_fmu_tree_node fmu_tree[SI0_FMU_COUNT] = {
    [SI0_FMU_ROOT] = FMU_TREE_NODE(MOD_FMU_PARENT_NONE)

    /* Children of SI0_FMU_ROOT */
    [SI0_FMU_1] = FMU_TREE_NODE(SI0_FMU_ROOT),
    [SI0_FMU_2] = FMU_TREE_NODE(SI0_FMU_ROOT),
    [SI0_FMU_3] = FMU_TREE_NODE(SI0_FMU_ROOT),
    [SI0_FMU_4] = FMU_TREE_NODE(SI0_FMU_ROOT),

    /* Children of SI0_FMU_1 */
    [AP_CL0_NI710AE_FMU] = FMU_TREE_NODE(SI0_FMU_1),
    [AP_CL1_NI710AE_FMU] = FMU_TREE_NODE(SI0_FMU_1),
    [AP_CL2_NI710AE_FMU] = FMU_TREE_NODE(SI0_FMU_1),
    [AP_CL3_NI710AE_FMU] = FMU_TREE_NODE(SI0_FMU_1),
    [INT_SYS_CTL_NI710AE_FMU] = FMU_TREE_NODE(SI0_FMU_1),
    [SMB_NI710AE_FMU] = FMU_TREE_NODE(SI0_FMU_1),
    [AP_GIC_FMU] = FMU_TREE_NODE(SI0_FMU_1),

    /* Children of SI0_FMU_4 */
    [SI0_GIC_FMU] = FMU_TREE_NODE(SI0_FMU_4),
    [SI0_RSE_CL0_MHU_FMU] = FMU_TREE_NODE(SI0_FMU_4),
    [SI0_CL0_RSE_MHU_FMU] = FMU_TREE_NODE(SI0_FMU_4),
    [SI0_PC0_CL0_MHU_FMU] = FMU_TREE_NODE(SI0_FMU_4),
    [SI0_CL0_PC0_MHU_FMU] = FMU_TREE_NODE(SI0_FMU_4),
    [SI0_PC1_CL0_MHU_FMU] = FMU_TREE_NODE(SI0_FMU_4),
    [SI0_CL0_PC1_MHU_FMU] = FMU_TREE_NODE(SI0_FMU_4),
    [SI0_PC2_CL0_MHU_FMU] = FMU_TREE_NODE(SI0_FMU_4),
    [SI0_CL0_PC2_MHU_FMU] = FMU_TREE_NODE(SI0_FMU_4),
    [SI0_PC3_CL0_MHU_FMU] = FMU_TREE_NODE(SI0_FMU_4),
    [SI0_CL0_PC3_MHU_FMU] = FMU_TREE_NODE(SI0_FMU_4),
};

/*
 * Hardware configuration
 */
#define FMU_HARDWARE(_base, _api) \
    {                              \
        .base = (_base),           \
        .impl_api = (_api),        \
    }

static const struct mod_fmu_hw_config fmu_hardware[SI0_FMU_COUNT] = {
    [SI0_FMU_ROOT] = FMU_HARDWARE(SI0_FMU0_BASE, &mod_fmu_system_api),
    [SI0_FMU_1] = FMU_HARDWARE(SI0_FMU1_BASE, &mod_fmu_system_api),
    [SI0_FMU_2] = FMU_HARDWARE(SI0_FMU2_BASE, &mod_fmu_system_api),
    [SI0_FMU_3] = FMU_HARDWARE(SI0_FMU3_BASE, &mod_fmu_system_api),
    [SI0_FMU_4] = FMU_HARDWARE(SI0_FMU4_BASE, &mod_fmu_system_api),
    [SI0_GIC_FMU] = FMU_HARDWARE(SI0_GIC_FMU_BASE, &mod_fmu_gic_api),
    [SI0_RSE_CL0_MHU_FMU] = FMU_HARDWARE(SI0_RSE_CL0_MHU_FMU_BASE, &mod_fmu_gic_api),
    [SI0_CL0_RSE_MHU_FMU] = FMU_HARDWARE(SI0_CL0_RSE_MHU_FMU_BASE, &mod_fmu_gic_api),
    [SI0_PC0_CL0_MHU_FMU] = FMU_HARDWARE(SI0_PC0_CL0_MHU_FMU_BASE, &mod_fmu_gic_api),
    [SI0_CL0_PC0_MHU_FMU] = FMU_HARDWARE(SI0_CL0_PC0_MHU_FMU_BASE, &mod_fmu_gic_api),
    [SI0_PC1_CL0_MHU_FMU] = FMU_HARDWARE(SI0_PC1_CL0_MHU_FMU_BASE, &mod_fmu_gic_api),
    [SI0_CL0_PC1_MHU_FMU] = FMU_HARDWARE(SI0_CL0_PC1_MHU_FMU_BASE, &mod_fmu_gic_api),
    [SI0_PC2_CL0_MHU_FMU] = FMU_HARDWARE(SI0_PC2_CL0_MHU_FMU_BASE, &mod_fmu_gic_api),
    [SI0_CL0_PC2_MHU_FMU] = FMU_HARDWARE(SI0_CL0_PC2_MHU_FMU_BASE, &mod_fmu_gic_api),
    [SI0_PC3_CL0_MHU_FMU] = FMU_HARDWARE(SI0_PC3_CL0_MHU_FMU_BASE, &mod_fmu_gic_api),
    [SI0_CL0_PC3_MHU_FMU] = FMU_HARDWARE(SI0_CL0_PC3_MHU_FMU_BASE, &mod_fmu_gic_api),
    [AP_CL0_NI710AE_FMU] = FMU_HARDWARE(SI0_ATW6_NI710AE_CLUSTER0_BASE, &mod_ni710ae_fmu_api),
    [AP_CL1_NI710AE_FMU] = FMU_HARDWARE(SI0_ATW7_NI710AE_CLUSTER1_BASE, &mod_ni710ae_fmu_api),
    [AP_CL2_NI710AE_FMU] = FMU_HARDWARE(SI0_ATW8_NI710AE_CLUSTER2_BASE, &mod_ni710ae_fmu_api),
    [AP_CL3_NI710AE_FMU] = FMU_HARDWARE(SI0_ATW9_NI710AE_CLUSTER3_BASE, &mod_ni710ae_fmu_api),
    [INT_SYS_CTL_NI710AE_FMU] = FMU_HARDWARE(SI0_ATW10_NI710AE_SYS_CTL_BASE, &mod_ni710ae_fmu_api),
    [SMB_NI710AE_FMU] = FMU_HARDWARE(SI0_ATW12_NI710AE_SMB_BASE, &mod_ni710ae_fmu_api),
    [AP_GIC_FMU] = FMU_HARDWARE(SI0_ATW11_NI710AE_FMU_GIC_BASE, &mod_fmu_gic_api),
};

/*
 * Framework boilerplate
 */
#define FMU_ELEMENT(_id)                                        \
    [_id] = {                                                   \
        .name = #_id,                                           \
        .data = &((struct mod_fmu_dev_config){                  \
            .hardware = &fmu_hardware[_id],                     \
            .tree_node = &fmu_tree[_id],                        \
            .routing = &fmu_routing[_id],                       \
        }),                                                     \
    }

static const struct fwk_element fmu_devices[SI0_FMU_COUNT + 1] = {
    FMU_ELEMENT(SI0_FMU_ROOT),
    FMU_ELEMENT(SI0_FMU_1),
    FMU_ELEMENT(SI0_FMU_2),
    FMU_ELEMENT(SI0_FMU_3),
    FMU_ELEMENT(SI0_FMU_4),
    FMU_ELEMENT(SI0_GIC_FMU),
    FMU_ELEMENT(SI0_RSE_CL0_MHU_FMU),
    FMU_ELEMENT(SI0_CL0_RSE_MHU_FMU),
    FMU_ELEMENT(SI0_PC0_CL0_MHU_FMU),
    FMU_ELEMENT(SI0_CL0_PC0_MHU_FMU),
    FMU_ELEMENT(SI0_PC1_CL0_MHU_FMU),
    FMU_ELEMENT(SI0_CL0_PC1_MHU_FMU),
    FMU_ELEMENT(SI0_PC2_CL0_MHU_FMU),
    FMU_ELEMENT(SI0_CL0_PC2_MHU_FMU),
    FMU_ELEMENT(SI0_PC3_CL0_MHU_FMU),
    FMU_ELEMENT(SI0_CL0_PC3_MHU_FMU),
    FMU_ELEMENT(AP_CL0_NI710AE_FMU),
    FMU_ELEMENT(AP_CL1_NI710AE_FMU),
    FMU_ELEMENT(AP_CL2_NI710AE_FMU),
    FMU_ELEMENT(AP_CL3_NI710AE_FMU),
    FMU_ELEMENT(INT_SYS_CTL_NI710AE_FMU),
    FMU_ELEMENT(SMB_NI710AE_FMU),
    FMU_ELEMENT(AP_GIC_FMU),
    [SI0_FMU_COUNT] = { 0 },
};

struct fwk_module_config config_fmu = {
    .data =
        &(struct mod_fmu_config){
            .irq_critical = CL0_FMU_CRITICAL,
            .irq_non_critical = CL0_FMU_NON_CRITICAL,
            .timer_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_TIMER, 0),
        },
    .elements = FWK_MODULE_STATIC_ELEMENTS_PTR(fmu_devices),
};
