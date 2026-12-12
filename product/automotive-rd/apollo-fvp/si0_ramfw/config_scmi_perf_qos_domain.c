
/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "si0_cfgd_scmi.h"

#include <mod_scmi_perf_qos_domain.h>

#include <fwk_element.h>
#include <fwk_macros.h>
#include <fwk_module.h>

#include <stddef.h>

/*!
 * \brief SCMI Performance QoS capability selector layout.
 *
 * \details
 * - Bit[31]: Type range
 * - Bits[30:24]: Reserved
 * - Bits[23:16]: Type bitmap
 * - Bit[15]: Subtype range
 * - Bits[14:8]: Reserved
 * - Bits[7:0]: Subtype bitmap
 */

/*! QoS capability subtype bitmap mask. */
#define MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_SUBTYPE_MASK UINT32_C(0x000000FF)

/*! QoS capability reserved subtype bits mask. */
#define MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_SUBTYPE_RESERVED_MASK \
    UINT32_C(0x00007F00)

/*! QoS capability subtype range mask. */
#define MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_SUBTYPE_RANGE_MASK \
    UINT32_C(0x00008000)

/*! QoS capability type bitmap mask. */
#define MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_TYPE_MASK UINT32_C(0x00FF0000)

/*! QoS capability reserved type bits mask. */
#define MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_TYPE_RESERVED_MASK \
    UINT32_C(0x7F000000)

/*! QoS capability type range mask. */
#define MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_TYPE_RANGE_MASK UINT32_C(0x80000000)

/*! Relative priority QoS capability type. */
#define MOD_SCMI_PERF_QOS_DOMAIN_TYPE_RELATIVE_PRIORITY UINT32_C(0x00010000)

/*! Proportional priority QoS capability type. */
#define MOD_SCMI_PERF_QOS_DOMAIN_TYPE_PROPORTIONAL_PRIORITY UINT32_C(0x00020000)

/*! Energy distribution priority QoS capability type. */
#define MOD_SCMI_PERF_QOS_DOMAIN_TYPE_EDP UINT32_C(0x00040000)

/*! Operational mode QoS capability type. */
#define MOD_SCMI_PERF_QOS_DOMAIN_TYPE_OPERATIONAL_MODE UINT32_C(0x00080000)

/*! Boost priority subtype. */
#define MOD_SCMI_PERF_QOS_DOMAIN_SUBTYPE_BOOST UINT32_C(1U << 0)

/*! Throttle priority subtype. */
#define MOD_SCMI_PERF_QOS_DOMAIN_SUBTYPE_THROTTLE UINT32_C(1U << 1)

/*! Combined boost-and-throttle priority subtype. */
#define MOD_SCMI_PERF_QOS_DOMAIN_SUBTYPE_BOOST_THROTTLE UINT32_C(1U << 2)

/*! Architected 8-bit EDP subtype. */
#define MOD_SCMI_PERF_QOS_DOMAIN_SUBTYPE_EDP_8BIT UINT32_C(1U << 0)

/*! QoS capability Type/Subtype range. */
enum mod_scmi_perf_qos_domain_capability_range {
    MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_RANGE_ARCHITECTED,
    MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_RANGE_OEM,
};

/*! Construct a full SCMI Performance QoS capability selector. */
// clang-format off
#define MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY( \
    type_range, type, subtype_range, subtype) \
    ((((uint32_t)(type_range)&UINT32_C(0x1)) << 31) | \
     ((uint32_t)(type)&MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_TYPE_MASK) | \
     (((uint32_t)(subtype_range)&UINT32_C(0x1)) << 15) | \
     ((uint32_t)(subtype)&MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_SUBTYPE_MASK))
// clang-format on

enum apollo_fvp_qos_domain_idx {
    APOLLO_FVP_QOS_DOMAIN_IDX_CLUSTER0,
    APOLLO_FVP_QOS_DOMAIN_IDX_CLUSTER1,
    APOLLO_FVP_QOS_DOMAIN_IDX_CLUSTER2,
    APOLLO_FVP_QOS_DOMAIN_IDX_CLUSTER3,
    APOLLO_FVP_QOS_DOMAIN_IDX_CPU_SUBSYSTEM,
    APOLLO_FVP_QOS_DOMAIN_IDX_COUNT,
    APOLLO_FVP_QOS_DOMAIN_IDX_NONE = UINT32_MAX,
};

/*
 * Reserve enough power that the initial shared budget is equivalent to four
 * CPU clusters operating at the representative 2 GHz sustained OPP.
 */
#define APOLLO_FVP_QOS_CPU_SUBSYSTEM_POWER_BUDGET_REDUCTION UINT32_C(1604)

/*
 * QoS capabilities supported by each Apollo FVP CPU cluster.
 *
 * Each entry contains a packed SCMI Performance QoS capability selector,
 * its supported configuration range, and a descriptive name.
 */
static const struct mod_qos_domain_capability cluster_qos_capabilities[] = {
    {
        /*
         * Architected Relative Priority capability using the Boost subtype.
         */
        .capability = MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY(
            MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_RANGE_ARCHITECTED,
            MOD_SCMI_PERF_QOS_DOMAIN_TYPE_RELATIVE_PRIORITY,
            MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_RANGE_ARCHITECTED,
            MOD_SCMI_PERF_QOS_DOMAIN_SUBTYPE_BOOST),
        .qos_attribute_1 = 3,
        .qos_attribute_1_min = 0,
        .qos_attribute_1_max = 3,
        .name = "Boost",
    },
    {
        /*
         * Architected Relative Priority capability using the Throttle subtype.
         */
        .capability = MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY(
            MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_RANGE_ARCHITECTED,
            MOD_SCMI_PERF_QOS_DOMAIN_TYPE_RELATIVE_PRIORITY,
            MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_RANGE_ARCHITECTED,
            MOD_SCMI_PERF_QOS_DOMAIN_SUBTYPE_THROTTLE),
        .qos_attribute_1 = 3,
        .qos_attribute_1_min = 0,
        .qos_attribute_1_max = 3,
        .name = "Throttle",
    },
    {
        /*
         * Architected Relative Priority capability using the combined
         * Boost-and-Throttle subtype.
         */
        .capability = MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY(
            MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_RANGE_ARCHITECTED,
            MOD_SCMI_PERF_QOS_DOMAIN_TYPE_RELATIVE_PRIORITY,
            MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_RANGE_ARCHITECTED,
            MOD_SCMI_PERF_QOS_DOMAIN_SUBTYPE_BOOST_THROTTLE),
        .qos_attribute_1 = 3,
        .qos_attribute_1_min = 0,
        .qos_attribute_1_max = 3,
        .name = "Boost+Throttle",
    },
    {
        /*
         * Architected Proportional Priority capability using the Boost
         * subtype.
         */
        .capability = MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY(
            MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_RANGE_ARCHITECTED,
            MOD_SCMI_PERF_QOS_DOMAIN_TYPE_PROPORTIONAL_PRIORITY,
            MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_RANGE_ARCHITECTED,
            MOD_SCMI_PERF_QOS_DOMAIN_SUBTYPE_BOOST),
        .qos_attribute_1 = 100,
        .qos_attribute_1_min = 1,
        .qos_attribute_1_max = 100,
        .name = "Boost",
    },
    {
        /*
         * Architected Proportional Priority capability using the Throttle
         * subtype.
         */
        .capability = MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY(
            MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_RANGE_ARCHITECTED,
            MOD_SCMI_PERF_QOS_DOMAIN_TYPE_PROPORTIONAL_PRIORITY,
            MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_RANGE_ARCHITECTED,
            MOD_SCMI_PERF_QOS_DOMAIN_SUBTYPE_THROTTLE),
        .qos_attribute_1 = 100,
        .qos_attribute_1_min = 1,
        .qos_attribute_1_max = 100,
        .name = "Throttle",
    },
    {
        /*
         * Architected Proportional Priority capability using the combined
         * Boost-and-Throttle subtype.
         */
        .capability = MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY(
            MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_RANGE_ARCHITECTED,
            MOD_SCMI_PERF_QOS_DOMAIN_TYPE_PROPORTIONAL_PRIORITY,
            MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_RANGE_ARCHITECTED,
            MOD_SCMI_PERF_QOS_DOMAIN_SUBTYPE_BOOST_THROTTLE),
        .qos_attribute_1 = 100,
        .qos_attribute_1_min = 1,
        .qos_attribute_1_max = 100,
        .name = "Boost+Throttle",
    },
    {
        /*
         * Architected Energy Distribution Priority capability using the
         * 8-bit EDP subtype.
         */
        .capability = MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY(
            MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_RANGE_ARCHITECTED,
            MOD_SCMI_PERF_QOS_DOMAIN_TYPE_EDP,
            MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_RANGE_ARCHITECTED,
            MOD_SCMI_PERF_QOS_DOMAIN_SUBTYPE_EDP_8BIT),
        .qos_attribute_1 = 255,
        .qos_attribute_1_min = 0,
        .qos_attribute_1_max = 255,
        .name = "8-bit EDP",
    },
    {
        /*
         * Architected Operational Mode capability.
         *
         * Operational Mode does not use an architected subtype, so the
         * subtype bitmap is zero.
         */
        .capability = MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY(
            MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_RANGE_ARCHITECTED,
            MOD_SCMI_PERF_QOS_DOMAIN_TYPE_OPERATIONAL_MODE,
            MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_RANGE_ARCHITECTED,
            0),
        .qos_attribute_1 = 2,
        .qos_attribute_1_min = 0,
        .qos_attribute_1_max = 2,
        .name = "op-mode",
    },
};

/*
 * Initial QoS values for each Apollo FVP CPU cluster.
 *
 * The entry order matches cluster_qos_capabilities[]. Separate tables allow
 * the platform policy to assign different initial values to each cluster
 * without duplicating the shared capability metadata.
 *
 * Relative priorities order the clusters from cluster 0 (highest priority) to
 * cluster 3 (lowest priority). They can be tuned by the platform or an agent.
 */
static const uint32_t qos_cluster0_default_values[] = {
    0, /* Relative Priority - Boost */
    0, /* Relative Priority - Throttle */
    0, /* Relative Priority - Boost and Throttle */
    1, /* Proportional Priority - Boost */
    1, /* Proportional Priority - Throttle */
    1, /* Proportional Priority - Boost and Throttle */
    0, /* EDP 8-bit */
    0, /* Operational Mode */
};

static const uint32_t qos_cluster1_default_values[] = {
    1, /* Relative Priority - Boost */
    1, /* Relative Priority - Throttle */
    1, /* Relative Priority - Boost and Throttle */
    1, /* Proportional Priority - Boost */
    1, /* Proportional Priority - Throttle */
    1, /* Proportional Priority - Boost and Throttle */
    0, /* EDP 8-bit */
    0, /* Operational Mode */
};

static const uint32_t qos_cluster2_default_values[] = {
    2, /* Relative Priority - Boost */
    2, /* Relative Priority - Throttle */
    2, /* Relative Priority - Boost and Throttle */
    1, /* Proportional Priority - Boost */
    1, /* Proportional Priority - Throttle */
    1, /* Proportional Priority - Boost and Throttle */
    0, /* EDP 8-bit */
    0, /* Operational Mode */
};

static const uint32_t qos_cluster3_default_values[] = {
    3, /* Relative Priority - Boost */
    3, /* Relative Priority - Throttle */
    3, /* Relative Priority - Boost and Throttle */
    1, /* Proportional Priority - Boost */
    1, /* Proportional Priority - Throttle */
    1, /* Proportional Priority - Boost and Throttle */
    0, /* EDP 8-bit */
    0, /* Operational Mode */
};

/*
 * Common QoS configuration shared by all Apollo FVP CPU-cluster domains.
 *
 * Each cluster belongs to the CPU subsystem and supports the same
 * capability table.
 */
/*
 * Each CPU cluster has its own element configuration so that its initial QoS
 * values can be selected independently by the Apollo FVP platform policy.
 */
static const struct mod_qos_domain_element_config qos_cluster0_config = {
    .parent_idx = APOLLO_FVP_QOS_DOMAIN_IDX_CPU_SUBSYSTEM,
    .attributes = {
        .async_qos_config_support = true,
        .qos_only = false,
    },
    .qos_capabilities = cluster_qos_capabilities,
    .qos_capability_count = FWK_ARRAY_SIZE(cluster_qos_capabilities),
    .qos_default_values = qos_cluster0_default_values,
};

static const struct mod_qos_domain_element_config qos_cluster1_config = {
    .parent_idx = APOLLO_FVP_QOS_DOMAIN_IDX_CPU_SUBSYSTEM,
    .attributes = {
        .async_qos_config_support = true,
        .qos_only = false,
    },
    .qos_capabilities = cluster_qos_capabilities,
    .qos_capability_count = FWK_ARRAY_SIZE(cluster_qos_capabilities),
    .qos_default_values = qos_cluster1_default_values,
};

static const struct mod_qos_domain_element_config qos_cluster2_config = {
    .parent_idx = APOLLO_FVP_QOS_DOMAIN_IDX_CPU_SUBSYSTEM,
    .attributes = {
        .async_qos_config_support = true,
        .qos_only = false,
    },
    .qos_capabilities = cluster_qos_capabilities,
    .qos_capability_count = FWK_ARRAY_SIZE(cluster_qos_capabilities),
    .qos_default_values = qos_cluster2_default_values,
};

static const struct mod_qos_domain_element_config qos_cluster3_config = {
    .parent_idx = APOLLO_FVP_QOS_DOMAIN_IDX_CPU_SUBSYSTEM,
    .attributes = {
        .async_qos_config_support = true,
        .qos_only = false,
    },
    .qos_capabilities = cluster_qos_capabilities,
    .qos_capability_count = FWK_ARRAY_SIZE(cluster_qos_capabilities),
    .qos_default_values = qos_cluster3_default_values,
};

/*
 * QoS configuration for the CPU subsystem domain.
 *
 * This is the root of the QoS domain hierarchy, so it has no parent.
 * It is currently used only to represent the topology and does not expose
 * its own QoS capabilities.
 */
static const struct mod_qos_domain_element_config qos_cpu_subsystem_config = {
    .parent_idx = APOLLO_FVP_QOS_DOMAIN_IDX_NONE,
    .attributes = {
        .async_qos_config_support = false,
        .qos_only = true,
    },
    .qos_capabilities = NULL,
    .qos_capability_count = 0,
    .qos_default_values = NULL,
    .power_budget_reduction =
        APOLLO_FVP_QOS_CPU_SUBSYSTEM_POWER_BUDGET_REDUCTION,
};

/*
 * QoS domain elements exposed to the SCP framework.
 *
 * The four CPU clusters share capability metadata but use independent element
 *  configurations so their initial QoS values can differ.
 */
static const struct fwk_element qos_domain_elements[] = {
    [APOLLO_FVP_QOS_DOMAIN_IDX_CLUSTER0] = {
        .name = "QOS_CLUSTER0",
        .data = &qos_cluster0_config,
    },
    [APOLLO_FVP_QOS_DOMAIN_IDX_CLUSTER1] = {
        .name = "QOS_CLUSTER1",
        .data = &qos_cluster1_config,
    },
    [APOLLO_FVP_QOS_DOMAIN_IDX_CLUSTER2] = {
        .name = "QOS_CLUSTER2",
        .data = &qos_cluster2_config,
    },
    [APOLLO_FVP_QOS_DOMAIN_IDX_CLUSTER3] = {
        .name = "QOS_CLUSTER3",
        .data = &qos_cluster3_config,
    },
    [APOLLO_FVP_QOS_DOMAIN_IDX_CPU_SUBSYSTEM] = {
        .name = "QOS_CPU_SUBSYSTEM",
        .data = &qos_cpu_subsystem_config,
    },
    { 0 },
};

/*
 * Return the platform QoS element table to the SCP framework.
 */
static const struct fwk_element *qos_domain_get_element_table(
    fwk_id_t module_id)
{
    (void)module_id;

    return qos_domain_elements;
}

/*
 * Module-wide QoS configuration.
 *
 * Runtime QoS state is maintained separately for all SCMI agents configured
 * by the Apollo FVP platform.
 */
static const struct mod_qos_domain_config qos_domain_config = {
    .agent_count = SI0_SCMI_AGENT_IDX_COUNT,
};

/*
 * Framework-facing configuration for the SCMI Performance QoS domain
 * module.
 */
const struct fwk_module_config config_scmi_perf_qos_domain = {
    .data = &qos_domain_config,
    .elements = FWK_MODULE_DYNAMIC_ELEMENTS(qos_domain_get_element_table),
};
