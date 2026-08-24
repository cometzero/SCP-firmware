/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef MOD_SCMI_PERF_QOS_DOMAIN_H
#define MOD_SCMI_PERF_QOS_DOMAIN_H

#include <fwk_event.h>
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

/*! Effective QoS configuration operation. */
enum mod_qos_domain_config_operation {
    MOD_QOS_DOMAIN_CONFIG_SET,
    MOD_QOS_DOMAIN_CONFIG_RESET_DOMAIN,
    MOD_QOS_DOMAIN_CONFIG_RESET_SIBLING,
    MOD_QOS_DOMAIN_CONFIG_RESET_PLATFORM,
};

/*! Result of an asynchronous QoS configuration operation. */
struct mod_qos_domain_config_result {
    /*! QoS capability identifier. */
    uint32_t capability;

    /*! Requested QoS value. */
    uint32_t qos_value;

    /*! Effective QoS configuration operation. */
    enum mod_qos_domain_config_operation operation;
};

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

    /*! Whether sustained performance reduction is supported. */
    bool sustained_perf_reduction_support;

    /*! Whether autonomous performance selection is supported. */
    bool autonomous_perf_support;

    /*! Guaranteed performance level, or zero when it is not reported. */
    uint32_t guaranteed_perf_level;

    /*! Bitmap of the QoS capability types supported by the domain. */
    uint32_t qos_capability_types;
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

    /*!
     * Power removed from the sum of child-domain maximum OPP powers when
     * calculating this domain's shared power budget.
     */
    uint32_t power_budget_reduction;
};

/*! QoS domain module configuration. */
struct mod_qos_domain_config {
    /*! Number of agents. */
    unsigned int agent_count;
};

/*! Runtime power information for a performance domain. */
struct mod_qos_domain_power_state {
    /*! QoS domain identifier. */
    fwk_id_t domain_id;

    /*! Power used at the current performance level. */
    uint32_t current_power;

    /*! Power used at the domain's maximum performance level. */
    uint32_t max_power;

    /*! Lowest level permitted by the current limits. */
    uint32_t floor_level;

    /*! Power used at the lowest permitted level. */
    uint32_t floor_power;
};

/*! QoS power-budget decision. */
enum mod_qos_domain_power_action {
    /*! The requested level can be applied immediately. */
    MOD_QOS_DOMAIN_POWER_ADMIT,

    /*! A lower-priority sibling must be throttled first. */
    MOD_QOS_DOMAIN_POWER_THROTTLE,

    /*! The request cannot be satisfied by the available budget. */
    MOD_QOS_DOMAIN_POWER_DENY,
};

/*! Result of a QoS power-budget evaluation. */
struct mod_qos_domain_power_decision {
    /*! Action selected by the QoS policy. */
    enum mod_qos_domain_power_action action;

    /*! QoS domain to throttle for a throttle action. */
    fwk_id_t victim_domain_id;

    /*! Performance level to apply to the victim domain. */
    uint32_t victim_target_level;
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
    /*!
     * Set or reset the QoS configuration for an agent.
     *
     * Synchronous requests are validated and executed before returning.
     * Asynchronous requests are validated, prepared, and queued using the
     * supplied request event before returning successfully.
     */
    int (*set_config)(
        fwk_id_t domain_id,
        unsigned int agent_id,
        uint32_t capability,
        uint32_t qos_value,
        uint32_t flags,
        const struct fwk_event *request_event);

    /*! Execute and consume the pending asynchronous QoS configuration. */
    int (*execute_config)(struct mod_qos_domain_config_result *result);

    /*! Get the QoS configuration for an agent. */
    int (*get_config)(
        fwk_id_t domain_id,
        unsigned int agent_id,
        uint32_t capability,
        uint32_t *qos_value);

    /*! Evaluate a boost request against the shared power budget. */
    int (*evaluate_power_request)(
        fwk_id_t domain_id,
        unsigned int agent_id,
        uint32_t requested_power,
        const struct mod_qos_domain_power_state *domain_states,
        size_t domain_count,
        struct mod_qos_domain_power_decision *decision);
};

#endif /* MOD_SCMI_PERF_QOS_DOMAIN_H */
