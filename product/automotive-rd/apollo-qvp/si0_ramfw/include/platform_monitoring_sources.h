/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Description:
 *     Apollo QVP platform monitoring source identifiers.
 */

#ifndef PLATFORM_MONITORING_SOURCES_H
#define PLATFORM_MONITORING_SOURCES_H

/*!
 * \brief Product-specific monitoring source identifiers.
 *
 * \details These IDs identify SMCF-provided platform monitoring sources for
 *      consumers. They deliberately do not expose SMCF MGI/MLI topology or
 *      service-internal cache indexes.
 */
enum platform_monitoring_source_id {
    /*! SMD expansion sensor source. */
    PLATFORM_MONITORING_SOURCE_SMD_SENSOR,

    /*! AP Cluster 0 AMU counter source. */
    PLATFORM_MONITORING_SOURCE_AP_CL0_AMU,

    /*! AP Cluster 1 AMU counter source. */
    PLATFORM_MONITORING_SOURCE_AP_CL1_AMU,

    /*! AP Cluster 2 AMU counter source. */
    PLATFORM_MONITORING_SOURCE_AP_CL2_AMU,

    /*! AP Cluster 3 AMU counter source. */
    PLATFORM_MONITORING_SOURCE_AP_CL3_AMU,

    /*! Number of platform monitoring source identifiers. */
    PLATFORM_MONITORING_SOURCE_COUNT,
};

#endif /* PLATFORM_MONITORING_SOURCES_H */
