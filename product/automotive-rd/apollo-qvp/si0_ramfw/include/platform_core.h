/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Description:
 *     Platform generic definitions.
 */

#ifndef PLATFORM_CORE_H
#define PLATFORM_CORE_H

#include <fwk_assert.h>

#define CORES_PER_CLUSTER  4
#define NUMBER_OF_CLUSTERS 4

#ifndef PC_CONFIGURED_CORES_COUNT
#    error "PC_CONFIGURED_CORES_COUNT must be defined"
#endif

/* Safety Island Cluster1 info */

#define SI_CL1_ID          0U
#define SI1_CORE_COUNT     4U
#define SI1_CLUSTER_COUNT  1U
#define SI1_TOTAL_ELEMENTS (SI1_CORE_COUNT + SI1_CLUSTER_COUNT)
#define SI_CL1_CORE_OFS    0U

static inline unsigned int platform_get_cluster_count(void)
{
    return NUMBER_OF_CLUSTERS;
}

static inline unsigned int platform_get_core_per_cluster_count(
    unsigned int cluster)
{
    fwk_assert(cluster < platform_get_cluster_count());

    return CORES_PER_CLUSTER;
}

static inline unsigned int platform_get_core_count(void)
{
    return platform_get_core_per_cluster_count(0) *
        platform_get_cluster_count();
}

static inline unsigned int platform_get_configured_core_count(void)
{
    return PC_CONFIGURED_CORES_COUNT;
}

#endif /* PLATFORM_CORE_H */
