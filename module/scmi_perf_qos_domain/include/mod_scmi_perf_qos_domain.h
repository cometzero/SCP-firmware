/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef MOD_SCMI_PERF_QOS_DOMAIN_H
#define MOD_SCMI_PERF_QOS_DOMAIN_H

#include <fwk_id.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*! Maximum number of agents supported by the QoS domain module. */
#define MOD_SCMI_PERF_QOS_MAX_AGENTS UINT32_C(0xFF)
/*! Maximum number of QoS capabilities supported by a domain. */
#define MOD_SCMI_PERF_QOS_MAX_CAPABILITIES UINT32_C(8)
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
/*!
 * \brief SCMI QoS capability type bitmap mask.
 *
 * The QOS_CAPABILITY_SUBTYPES command encodes the requested capability
 * type in bits [7:0].
 */
#define SCMI_PERF_QOS_CAPABILITY_TYPE_BITMAP_MASK UINT32_C(0x000000FF)

/*!
 * \brief SCMI QoS capability type reserved bits mask.
 */
#define SCMI_PERF_QOS_CAPABILITY_TYPE_RESERVED_MASK UINT32_C(0xFFFF7F00)

/*!
 * \brief SCMI QoS capability type range flag mask.
 */
#define SCMI_PERF_QOS_CAPABILITY_TYPE_RANGE_MASK UINT32_C(0x00008000)

/*
 * PERFORMANCE_QOS_CONFIG_SET
 */
#define SCMI_PERF_QOS_CONFIG_IGNORE_DELAYED_RESP_FLAG UINT32_C(0x1)
#define SCMI_PERF_QOS_CONFIG_ASYNC_FLAG               UINT32_C(0x2)
#define SCMI_PERF_QOS_CONFIG_DOMAIN_RESET_FLAG        UINT32_C(0x4)
#define SCMI_PERF_QOS_CONFIG_SIBLING_RESET_FLAG       UINT32_C(0x8)
#define SCMI_PERF_QOS_CONFIG_PLATFORM_RESET_FLAG      UINT32_C(0x10)

#define SCMI_PERF_QOS_CONFIG_RESET_FLAGS \
    (SCMI_PERF_QOS_CONFIG_DOMAIN_RESET_FLAG | \
     SCMI_PERF_QOS_CONFIG_SIBLING_RESET_FLAG | \
     SCMI_PERF_QOS_CONFIG_PLATFORM_RESET_FLAG)

#define SCMI_PERF_QOS_CONFIG_VALID_FLAGS \
    (SCMI_PERF_QOS_CONFIG_IGNORE_DELAYED_RESP_FLAG | \
     SCMI_PERF_QOS_CONFIG_ASYNC_FLAG | SCMI_PERF_QOS_CONFIG_RESET_FLAGS)

/*! QoS capability configuration. */
struct mod_qos_domain_capability {
    /*! Capability identifier. */
    uint32_t capability;
    /*! Capability-specific QoS attribute. */
    uint32_t qos_attribute_1;
    /*! Minimum supported value for the capability-specific QoS attribute. */
    uint32_t qos_attribute_1_min;
    /*! Maximum supported value for the capability-specific QoS attribute. */
    uint32_t qos_attribute_1_max;
    /*! Capability name. */
    const char *name;
};

/*! QoS domain attributes. */
struct mod_qos_domain_attributes {
    /*! Whether asynchronous QoS configuration is supported. */
    bool async_qos_config_support;

    /*! Whether the domain supports QoS configuration only. */
    bool qos_only;
};

/*! QoS domain element configuration. */
struct mod_qos_domain_element_config {
    /*! Parent domain element index. */
    uint32_t parent_idx;

    /*! QoS domain attributes. */
    struct mod_qos_domain_attributes attributes;

    /*! Table of supported QoS capabilities. */
    const struct mod_qos_domain_capability *qos_capabilities;

    /*! Number of entries in the QoS capability table. */
    size_t qos_capability_count;

    /*!
     * Initial QoS configuration values for this domain.
     * One entry per capability in qos_capabilities[].
     */
    const uint32_t *qos_default_values;
};

/*! QoS domain module configuration. */
struct mod_qos_domain_config {
    /*! Number of agents. */
    unsigned int agent_count;
};

/*! Scope of a QoS configuration reset operation. */
enum mod_scmi_perf_qos_reset_scope {
    MOD_SCMI_PERF_QOS_RESET_SCOPE_NONE,
    MOD_SCMI_PERF_QOS_RESET_SCOPE_DOMAIN,
    MOD_SCMI_PERF_QOS_RESET_SCOPE_SIBLING,
    MOD_SCMI_PERF_QOS_RESET_SCOPE_PLATFORM,
};

/*! QoS domain API indices. */
enum mod_scmi_perf_qos_domain_api_idx {
    /*! QoS domain discovery API. */
    MOD_SCMI_PERF_QOS_DOMAIN_API_IDX_DISCOVERY,

    /*! QoS domain configuration API. */
    MOD_SCMI_PERF_QOS_DOMAIN_API_IDX_CONFIGURATION,

    /*! Number of APIs exposed by the module. */
    MOD_SCMI_PERF_QOS_DOMAIN_API_IDX_COUNT,
};

/*! QoS domain discovery API. */
struct mod_qos_domain_discovery_api {
    /*! Get the parent identifier of a QoS domain. */
    int (*get_parent_id)(fwk_id_t domain_id, fwk_id_t *parent_id);

    /*! Get the attributes of a QoS domain. */
    int (*get_attributes)(
        fwk_id_t domain_id,
        struct mod_qos_domain_attributes *attributes);

    /*! Get capability attributes by capability identifier. */
    int (*get_capability_attributes)(
        fwk_id_t domain_id,
        uint32_t capability,
        struct mod_qos_domain_capability *capability_config);

    /*! Get capability attributes by capability index. */
    int (*get_capability_by_idx)(
        fwk_id_t domain_id,
        size_t capability_idx,
        struct mod_qos_domain_capability *capability_config);

    /*! Get the supported subtypes for a QoS capability type. */
    int (*get_capability_subtypes)(
        fwk_id_t domain_id,
        uint32_t capability_type,
        uint32_t *capability_subtypes);
};

/*! QoS domain configuration API. */
struct mod_qos_domain_configuration_api {
    /*! Set the QoS configuration for an agent. */
    int (*set_config)(
        fwk_id_t domain_id,
        unsigned int agent_id,
        uint32_t capability,
        uint32_t qos_value);

    /*! Get the QoS configuration for an agent. */
    int (*get_config)(
        fwk_id_t domain_id,
        unsigned int agent_id,
        uint32_t capability,
        uint32_t *qos_value);

    /*! Reset the QoS configuration for an agent over the selected scope. */
    int (*reset_config)(
        fwk_id_t domain_id,
        unsigned int agent_id,
        uint32_t capability,
        enum mod_scmi_perf_qos_reset_scope scope);
};

#endif /* MOD_SCMI_PERF_QOS_DOMAIN_H */
