/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <mod_fmu.h>

#include <fwk_id.h>
#include <fwk_macros.h>
#include <fwk_module.h>
#include <fwk_module_idx.h>

#define MOD_FMU_SM_SYSTEM_INPUT_ERROR        FWK_BIT(4)

enum fmu_device {
    SCP_FMU_ROOT,
    SCP_FMU_1,
    SCP_FMU_2,
    SCP_FMU_COUNT,
};
extern struct mod_fmu_impl_api mod_fmu_system_api;

static uint8_t fmu_reg[SCP_FMU_COUNT][64 * FWK_KIB] = { 0 };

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

static const struct mod_fmu_hw_config fmu_hardware[SCP_FMU_COUNT] = {
    [SCP_FMU_ROOT] = {
        .base = (uintptr_t)fmu_reg[SCP_FMU_ROOT],
        .impl_api = &mod_fmu_system_api,
    },
    [SCP_FMU_1] = {
        .base = (uintptr_t)fmu_reg[SCP_FMU_1],
        .impl_api = &mod_fmu_system_api,
    },
    [SCP_FMU_2] = {
        .base = (uintptr_t)fmu_reg[SCP_FMU_2],
        .impl_api = &mod_fmu_system_api,
    },
};

static const struct mod_fmu_tree_node fmu_tree[SCP_FMU_COUNT] = {
    [SCP_FMU_ROOT] = {
        .parent = MOD_FMU_PARENT_NONE,
    },
    [SCP_FMU_1] = {
        .parent = SCP_FMU_ROOT,
    },
    [SCP_FMU_2] = {
        .parent = SCP_FMU_ROOT,
    },
};

static const struct mod_fmu_routing_config fmu_routing[SCP_FMU_COUNT] = {
    [SCP_FMU_1] = FMU_ROUTING(
        FMU_ROUTE(CRI, 0), FMU_ROUTE(FHI, 1)),
    [SCP_FMU_2] = FMU_ROUTING(
        FMU_ROUTE(CRI, 2), FMU_ROUTE(FHI, 3), FMU_ROUTE(ERI, 4)),
};

#define FMU_ELEMENT(_id)                       \
    [_id] = {                                  \
        .name = #_id,                          \
        .data = &((struct mod_fmu_dev_config){ \
            .hardware = &fmu_hardware[_id],    \
            .tree_node = &fmu_tree[_id],       \
            .routing = &fmu_routing[_id],      \
        }),                                    \
    }

static const struct fwk_element fmu_devices[SCP_FMU_COUNT + 1] = {
    FMU_ELEMENT(SCP_FMU_ROOT),
    FMU_ELEMENT(SCP_FMU_1),
    FMU_ELEMENT(SCP_FMU_2),
    [SCP_FMU_COUNT] = {0},
};

struct fwk_module_config config_fmu = {
    .data =
        &(struct mod_fmu_config){
            .irq_critical = 12,
            .irq_non_critical = 13,
        },
    .elements = FWK_MODULE_STATIC_ELEMENTS_PTR(fmu_devices),
};
