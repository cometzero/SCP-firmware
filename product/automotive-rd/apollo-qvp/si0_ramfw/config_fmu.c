/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "fmu_rtl_policy.h"
#include "internal/fmu_gic.h"
#include "si0_fmu_idx.h"
#include "si0_irq.h"
#include "si0_mmap.h"

#include <mod_fmu.h>

#include <fwk_macros.h>
#include <fwk_module.h>
#include <fwk_status.h>

extern struct mod_fmu_impl_api mod_fmu_system_api;
extern struct mod_fmu_impl_api mod_fmu_gic_api;
extern struct mod_fmu_impl_api mod_fmu_mhu320_api;
extern struct mod_fmu_impl_api mod_ni710ae_fmu_api;

#define FMU_ROUTE(_type, _parent_node) \
    { \
        .type = MOD_FMU_OUTPUT_##_type, .parent_node_idx = (_parent_node), \
    }

#define FMU_TREE_NODE(_parent) \
    &(const struct mod_fmu_tree_node) \
    { \
        .parent = (_parent), \
    }

#define FMU_API(_base, _api) \
    &(const struct mod_fmu_hw_config) \
    { \
        .base = (_base), .impl_api = (_api), \
        .status_w1c = APOLLO_QVP_PLATFORM_VARIANT != APOLLO_QVP_VARIANT_RTL, \
    }

#define FMU_ROUTING(...) \
    &(const struct mod_fmu_routing_config) \
    { \
        .output_routes = (const struct mod_fmu_output_route[]){ __VA_ARGS__ }, \
        .output_route_count = FWK_ARRAY_SIZE( \
            ((const struct mod_fmu_output_route[]){ __VA_ARGS__ })), \
    }

#define FMU_NO_ROUTING \
    &(const struct mod_fmu_routing_config) \
    { \
        .output_routes = NULL, .output_route_count = 0, \
    }

#define FMU_ELEMENT(_id, _tree, _api, _routing) \
    [_id] = { \
        .name = #_id, \
        .data = \
            &(const struct mod_fmu_dev_config){ \
                .tree_node = (_tree), \
                .hardware = (_api), \
                .routing = (_routing), \
            }, \
    }

static const struct fwk_element fmu_devices[SI0_FMU_COUNT + 1] = {
    FMU_ELEMENT(
        SI0_FMU_ROOT,
        FMU_TREE_NODE(MOD_FMU_PARENT_NONE),
        FMU_API(SI0_FMU0_BASE, &mod_fmu_system_api),
        FMU_NO_ROUTING),

    /* Children of SI0_FMU_ROOT */
    FMU_ELEMENT(
        SI0_FMU_1,
        FMU_TREE_NODE(SI0_FMU_ROOT),
        FMU_API(SI0_FMU1_BASE, &mod_fmu_system_api),
        FMU_ROUTING(FMU_ROUTE(CRI, 0), FMU_ROUTE(FHI, 1))),

    FMU_ELEMENT(
        SI0_FMU_2,
        FMU_TREE_NODE(SI0_FMU_ROOT),
        FMU_API(SI0_FMU2_BASE, &mod_fmu_system_api),
        FMU_ROUTING(FMU_ROUTE(CRI, 2), FMU_ROUTE(FHI, 3))),

    FMU_ELEMENT(
        SI0_FMU_3,
        FMU_TREE_NODE(SI0_FMU_ROOT),
        FMU_API(SI0_FMU3_BASE, &mod_fmu_system_api),
        FMU_ROUTING(FMU_ROUTE(CRI, 4), FMU_ROUTE(FHI, 5))),

    FMU_ELEMENT(
        SI0_FMU_4,
        FMU_TREE_NODE(SI0_FMU_ROOT),
        FMU_API(SI0_FMU4_BASE, &mod_fmu_system_api),
        FMU_ROUTING(FMU_ROUTE(CRI, 6), FMU_ROUTE(FHI, 7))),

    /* Children of SI0_FMU_1 */
    FMU_ELEMENT(
        AP_CL0_NI710AE_FMU,
        FMU_TREE_NODE(SI0_FMU_1),
        FMU_API(SI0_ATW6_NI710AE_CLUSTER0_BASE, &mod_ni710ae_fmu_api),
        FMU_ROUTING(FMU_ROUTE(CRI, 3), FMU_ROUTE(FHI, 1), FMU_ROUTE(ERI, 2))),

    FMU_ELEMENT(
        AP_CL1_NI710AE_FMU,
        FMU_TREE_NODE(SI0_FMU_1),
        FMU_API(SI0_ATW7_NI710AE_CLUSTER1_BASE, &mod_ni710ae_fmu_api),
        FMU_ROUTING(
            FMU_ROUTE(CRI, 18),
            FMU_ROUTE(FHI, 16),
            FMU_ROUTE(ERI, 17))),

    FMU_ELEMENT(
        AP_CL2_NI710AE_FMU,
        FMU_TREE_NODE(SI0_FMU_1),
        FMU_API(SI0_ATW8_NI710AE_CLUSTER2_BASE, &mod_ni710ae_fmu_api),
        FMU_ROUTING(
            FMU_ROUTE(CRI, 33),
            FMU_ROUTE(FHI, 31),
            FMU_ROUTE(ERI, 32))),

    FMU_ELEMENT(
        AP_CL3_NI710AE_FMU,
        FMU_TREE_NODE(SI0_FMU_1),
        FMU_API(SI0_ATW9_NI710AE_CLUSTER3_BASE, &mod_ni710ae_fmu_api),
        FMU_ROUTING(
            FMU_ROUTE(CRI, 48),
            FMU_ROUTE(FHI, 46),
            FMU_ROUTE(ERI, 47))),

    FMU_ELEMENT(
        INT_SYS_CTL_NI710AE_FMU,
        FMU_TREE_NODE(SI0_FMU_1),
        FMU_API(SI0_ATW10_NI710AE_SYS_CTL_BASE, &mod_ni710ae_fmu_api),
        FMU_ROUTING(
            FMU_ROUTE(CRI, 68),
            FMU_ROUTE(FHI, 66),
            FMU_ROUTE(ERI, 67))),

    FMU_ELEMENT(
        SMB_NI710AE_FMU,
        FMU_TREE_NODE(SI0_FMU_1),
        FMU_API(SI0_ATW12_NI710AE_SMB_BASE, &mod_ni710ae_fmu_api),
        FMU_ROUTING(
            FMU_ROUTE(CRI, 167),
            FMU_ROUTE(FHI, 165),
            FMU_ROUTE(ERI, 166))),

    FMU_ELEMENT(
        AP_GIC_FMU,
        FMU_TREE_NODE(SI0_FMU_1),
        FMU_API(SI0_ATW11_NI710AE_FMU_GIC_BASE, &mod_fmu_gic_api),
        FMU_ROUTING(FMU_ROUTE(CRI, 78), FMU_ROUTE(ERI, 77))),

    /* Children of SI0_FMU_3 */
    FMU_ELEMENT(
        SI0_R82AE_CL0_COMPLEX_FHI_FMU,
        FMU_TREE_NODE(SI0_FMU_3),
        FMU_API(SI0_FMU3_BASE, &mod_fmu_system_api),
        FMU_ROUTING(FMU_ROUTE(FHI, SI0_R82AE_CL0_COMPLEX_FHI_NODE_IDX))),

    FMU_ELEMENT(
        SI0_R82AE_CL0_COMPLEX_ERI_FMU,
        FMU_TREE_NODE(SI0_FMU_3),
        FMU_API(SI0_FMU3_BASE, &mod_fmu_system_api),
        FMU_ROUTING(FMU_ROUTE(ERI, SI0_R82AE_CL0_COMPLEX_ERI_NODE_IDX))),

    FMU_ELEMENT(
        SI0_R82AE_CL0_COMPLEX_CRI_FMU,
        FMU_TREE_NODE(SI0_FMU_3),
        FMU_API(SI0_FMU3_BASE, &mod_fmu_system_api),
        FMU_ROUTING(FMU_ROUTE(CRI, SI0_R82AE_CL0_COMPLEX_CRI_NODE_IDX))),

    FMU_ELEMENT(
        SI0_R82AE_CL0_CORE_FHI_FMU,
        FMU_TREE_NODE(SI0_FMU_3),
        FMU_API(SI0_FMU3_BASE, &mod_fmu_system_api),
        FMU_ROUTING(FMU_ROUTE(FHI, SI0_R82AE_CL0_CORE_FHI_NODE_IDX))),

    FMU_ELEMENT(
        SI0_R82AE_CL0_CORE_ERI_FMU,
        FMU_TREE_NODE(SI0_FMU_3),
        FMU_API(SI0_FMU3_BASE, &mod_fmu_system_api),
        FMU_ROUTING(FMU_ROUTE(ERI, SI0_R82AE_CL0_CORE_ERI_NODE_IDX))),

    FMU_ELEMENT(
        SI0_R82AE_CL1_CORE0_FHI_FMU,
        FMU_TREE_NODE(SI0_FMU_3),
        FMU_API(SI0_FMU3_BASE, &mod_fmu_system_api),
        FMU_ROUTING(FMU_ROUTE(FHI, SI0_R82AE_CL1_CORE0_FHI_NODE_IDX))),

    FMU_ELEMENT(
        SI0_R82AE_CL1_CORE0_ERI_FMU,
        FMU_TREE_NODE(SI0_FMU_3),
        FMU_API(SI0_FMU3_BASE, &mod_fmu_system_api),
        FMU_ROUTING(FMU_ROUTE(ERI, SI0_R82AE_CL1_CORE0_ERI_NODE_IDX))),

    FMU_ELEMENT(
        SI0_R82AE_CL1_CORE1_FHI_FMU,
        FMU_TREE_NODE(SI0_FMU_3),
        FMU_API(SI0_FMU3_BASE, &mod_fmu_system_api),
        FMU_ROUTING(FMU_ROUTE(FHI, SI0_R82AE_CL1_CORE1_FHI_NODE_IDX))),

    FMU_ELEMENT(
        SI0_R82AE_CL1_CORE1_ERI_FMU,
        FMU_TREE_NODE(SI0_FMU_3),
        FMU_API(SI0_FMU3_BASE, &mod_fmu_system_api),
        FMU_ROUTING(FMU_ROUTE(ERI, SI0_R82AE_CL1_CORE1_ERI_NODE_IDX))),

    FMU_ELEMENT(
        SI0_R82AE_CL1_CORE2_FHI_FMU,
        FMU_TREE_NODE(SI0_FMU_3),
        FMU_API(SI0_FMU3_BASE, &mod_fmu_system_api),
        FMU_ROUTING(FMU_ROUTE(FHI, SI0_R82AE_CL1_CORE2_FHI_NODE_IDX))),

    FMU_ELEMENT(
        SI0_R82AE_CL1_CORE2_ERI_FMU,
        FMU_TREE_NODE(SI0_FMU_3),
        FMU_API(SI0_FMU3_BASE, &mod_fmu_system_api),
        FMU_ROUTING(FMU_ROUTE(ERI, SI0_R82AE_CL1_CORE2_ERI_NODE_IDX))),

    FMU_ELEMENT(
        SI0_R82AE_CL1_CORE3_FHI_FMU,
        FMU_TREE_NODE(SI0_FMU_3),
        FMU_API(SI0_FMU3_BASE, &mod_fmu_system_api),
        FMU_ROUTING(FMU_ROUTE(FHI, SI0_R82AE_CL1_CORE3_FHI_NODE_IDX))),

    FMU_ELEMENT(
        SI0_R82AE_CL1_CORE3_ERI_FMU,
        FMU_TREE_NODE(SI0_FMU_3),
        FMU_API(SI0_FMU3_BASE, &mod_fmu_system_api),
        FMU_ROUTING(FMU_ROUTE(ERI, SI0_R82AE_CL1_CORE3_ERI_NODE_IDX))),

    FMU_ELEMENT(
        SI0_R82AE_CL1_COMPLEX_FHI_FMU,
        FMU_TREE_NODE(SI0_FMU_3),
        FMU_API(SI0_FMU3_BASE, &mod_fmu_system_api),
        FMU_ROUTING(FMU_ROUTE(FHI, SI0_R82AE_CL1_COMPLEX_FHI_NODE_IDX))),

    FMU_ELEMENT(
        SI0_R82AE_CL1_COMPLEX_ERI_FMU,
        FMU_TREE_NODE(SI0_FMU_3),
        FMU_API(SI0_FMU3_BASE, &mod_fmu_system_api),
        FMU_ROUTING(FMU_ROUTE(ERI, SI0_R82AE_CL1_COMPLEX_ERI_NODE_IDX))),

    FMU_ELEMENT(
        SI0_R82AE_CL1_COMPLEX_CRI_FMU,
        FMU_TREE_NODE(SI0_FMU_3),
        FMU_API(SI0_FMU3_BASE, &mod_fmu_system_api),
        FMU_ROUTING(FMU_ROUTE(CRI, SI0_R82AE_CL1_COMPLEX_CRI_NODE_IDX))),

    /* Children of SI0_FMU_4 */
    FMU_ELEMENT(
        SI0_GIC_FMU,
        FMU_TREE_NODE(SI0_FMU_4),
        FMU_API(SI0_GIC_FMU_BASE, &mod_fmu_gic_api),
        FMU_ROUTING(FMU_ROUTE(CRI, 204), FMU_ROUTE(ERI, 203))),

    FMU_ELEMENT(
        SI0_RSE_CL0_MHU_FMU,
        FMU_TREE_NODE(SI0_FMU_4),
        FMU_API(SI0_RSE_CL0_MHU_FMU_BASE, &mod_fmu_mhu320_api),
        FMU_ROUTING(FMU_ROUTE(CRI, 0), FMU_ROUTE(ERI, 1))),

    FMU_ELEMENT(
        SI0_CL0_RSE_MHU_FMU,
        FMU_TREE_NODE(SI0_FMU_4),
        FMU_API(SI0_CL0_RSE_MHU_FMU_BASE, &mod_fmu_mhu320_api),
        FMU_ROUTING(FMU_ROUTE(CRI, 2), FMU_ROUTE(ERI, 3))),

    FMU_ELEMENT(
        SI0_PC0_CL0_MHU_FMU,
        FMU_TREE_NODE(SI0_FMU_4),
        FMU_API(SI0_PC0_CL0_MHU_FMU_BASE, &mod_fmu_mhu320_api),
        FMU_ROUTING(FMU_ROUTE(CRI, 4), FMU_ROUTE(ERI, 5))),

    FMU_ELEMENT(
        SI0_CL0_PC0_MHU_FMU,
        FMU_TREE_NODE(SI0_FMU_4),
        FMU_API(SI0_CL0_PC0_MHU_FMU_BASE, &mod_fmu_mhu320_api),
        FMU_ROUTING(FMU_ROUTE(CRI, 6), FMU_ROUTE(ERI, 7))),

    FMU_ELEMENT(
        SI0_PC1_CL0_MHU_FMU,
        FMU_TREE_NODE(SI0_FMU_4),
        FMU_API(SI0_PC1_CL0_MHU_FMU_BASE, &mod_fmu_mhu320_api),
        FMU_ROUTING(FMU_ROUTE(CRI, 8), FMU_ROUTE(ERI, 9))),

    FMU_ELEMENT(
        SI0_CL0_PC1_MHU_FMU,
        FMU_TREE_NODE(SI0_FMU_4),
        FMU_API(SI0_CL0_PC1_MHU_FMU_BASE, &mod_fmu_mhu320_api),
        FMU_ROUTING(FMU_ROUTE(CRI, 10), FMU_ROUTE(ERI, 11))),

    FMU_ELEMENT(
        SI0_PC2_CL0_MHU_FMU,
        FMU_TREE_NODE(SI0_FMU_4),
        FMU_API(SI0_PC2_CL0_MHU_FMU_BASE, &mod_fmu_mhu320_api),
        FMU_ROUTING(FMU_ROUTE(CRI, 12), FMU_ROUTE(ERI, 13))),

    FMU_ELEMENT(
        SI0_CL0_PC2_MHU_FMU,
        FMU_TREE_NODE(SI0_FMU_4),
        FMU_API(SI0_CL0_PC2_MHU_FMU_BASE, &mod_fmu_mhu320_api),
        FMU_ROUTING(FMU_ROUTE(CRI, 14), FMU_ROUTE(ERI, 15))),

    FMU_ELEMENT(
        SI0_PC3_CL0_MHU_FMU,
        FMU_TREE_NODE(SI0_FMU_4),
        FMU_API(SI0_PC3_CL0_MHU_FMU_BASE, &mod_fmu_mhu320_api),
        FMU_ROUTING(FMU_ROUTE(CRI, 16), FMU_ROUTE(ERI, 17))),

    FMU_ELEMENT(
        SI0_CL0_PC3_MHU_FMU,
        FMU_TREE_NODE(SI0_FMU_4),
        FMU_API(SI0_CL0_PC3_MHU_FMU_BASE, &mod_fmu_mhu320_api),
        FMU_ROUTING(FMU_ROUTE(CRI, 18), FMU_ROUTE(ERI, 19))),

    [SI0_FMU_COUNT] = { 0 },
};

static const struct mod_fmu_interrupt_config fmu_interrupts[] = {
    {
        .irq = CL0_FMU_CRITICAL,
        .signal_type = MOD_FMU_OUTPUT_CRI,
    },
    {
        .irq = CL0_FMU_NON_CRITICAL,
        .signal_type = MOD_FMU_OUTPUT_FHI,
    },
};

#if (APOLLO_QVP_PLATFORM_VARIANT != APOLLO_QVP_VARIANT_RTL)
static int32_t prepare_gic_fmu(void)
{
    volatile struct gic_fmu_reg *gic =
        (volatile struct gic_fmu_reg *)SI0_ATW11_NI710AE_FMU_GIC_BASE;

    /* Even records signal CRI, odd records signal ERI. */
    for (unsigned int i = 0; i < GIC_FMU_ERROR_RECORD_COUNT; ++i) {
        volatile uint32_t *ctlr = &gic->error_record[i].control;
        uint32_t value = *ctlr | ((i & 1) ? FWK_BIT(2) : FWK_BIT(13));

        gic->key = GIC_FMU_KEY_UNLOCK;
        *ctlr = value;
    }

    return FWK_SUCCESS;
}
#endif

struct fwk_module_config config_fmu = {
    .data =
        &(struct mod_fmu_config){
            .interrupts = fmu_interrupts,
            .interrupt_count = FWK_ARRAY_SIZE(fmu_interrupts),
            .timer_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_TIMER, 0),
#if (APOLLO_QVP_PLATFORM_VARIANT == APOLLO_QVP_VARIANT_RTL)
            .prepare_hardware = apollo_qvp_fmu_prepare_rtl,
            .is_fault_masked = apollo_qvp_fmu_is_fault_masked,
#else
            .prepare_hardware = prepare_gic_fmu,
#endif
        },
    .elements = FWK_MODULE_STATIC_ELEMENTS_PTR(fmu_devices),
};
