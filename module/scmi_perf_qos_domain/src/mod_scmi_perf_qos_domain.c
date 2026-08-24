/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <mod_scmi_perf_qos_domain.h>

#include <fwk_core.h>
#include <fwk_event.h>
#include <fwk_macros.h>
#include <fwk_mm.h>
#include <fwk_module.h>
#include <fwk_module_idx.h>
#include <fwk_status.h>


#define QOS_RELATIVE_PRIORITY_TYPE UINT32_C(0x00010000)
#define QOS_PROPORTIONAL_PRIORITY_TYPE UINT32_C(0x00020000)
#define QOS_EDP_TYPE               UINT32_C(0x00040000)
#define QOS_PRIORITY_BOOST         UINT32_C(0x1)
#define QOS_PRIORITY_THROTTLE      UINT32_C(0x2)
#define QOS_PRIORITY_COMBINED      UINT32_C(0x4)

/*
 * QoS configuration for a single agent within a QoS domain.
 */
struct qos_domain_agent_ctx {
    uint32_t config_values[MOD_SCMI_PERF_QOS_MAX_CAPABILITIES];
};

/*
 * Runtime context for a single QoS domain.
 */
struct qos_domain_ctx {
    /* Identifier of the QoS domain. */
    fwk_id_t id;

    /* QoS domain static configuration data. */
    const struct mod_qos_domain_element_config *domain_config;

    /* Parent QoS domain context. */
    struct qos_domain_ctx *parent;

    /* Per-agent runtime QoS configuration for this domain. */
    struct qos_domain_agent_ctx agent_ctx_table[MOD_SCMI_PERF_QOS_MAX_AGENTS];

    /* Shared power budget represented by this QoS domain. */
    uint64_t power_budget;
};

/*
 * Runtime context for the SCMI Performance QoS Domain module.
 */
struct qos_domain_mod_ctx {
    /* Table of QoS domain contexts. */
    struct qos_domain_ctx *domain_ctx_table;

    /* Number of QoS domains. */
    size_t domain_count;

    /* Number of agents with per-domain QoS runtime state. */
    unsigned int agent_count;
};

struct qos_domain_pending_config {
    bool active;
    fwk_id_t domain_id;
    unsigned int agent_id;
    uint32_t capability;
    uint32_t qos_value;
    enum mod_qos_domain_config_operation operation;
};

static struct qos_domain_mod_ctx qos_domain_ctx;
static struct qos_domain_pending_config pending_config;

static const struct mod_qos_domain_discovery_api qos_domain_discovery_api;
static const struct mod_qos_domain_configuration_api
    qos_domain_configuration_api;

/* Validate and decode PERFORMANCE_QOS_CONFIG_SET flags. */
static int qos_domain_decode_config_flags(
    uint32_t flags,
    enum mod_qos_domain_config_operation *operation)
{
    if (operation == NULL) {
        return FWK_E_PARAM;
    }

    if ((flags & ~SCMI_PERF_QOS_CONFIG_VALID_FLAGS) != 0U) {
        return FWK_E_RANGE;
    }

    if ((flags & SCMI_PERF_QOS_CONFIG_PLATFORM_RESET_FLAG) != 0U) {
        *operation = MOD_QOS_DOMAIN_CONFIG_RESET_PLATFORM;
    } else if ((flags & SCMI_PERF_QOS_CONFIG_SIBLING_RESET_FLAG) != 0U) {
        *operation = MOD_QOS_DOMAIN_CONFIG_RESET_SIBLING;
    } else if ((flags & SCMI_PERF_QOS_CONFIG_DOMAIN_RESET_FLAG) != 0U) {
        *operation = MOD_QOS_DOMAIN_CONFIG_RESET_DOMAIN;
    } else {
        *operation = MOD_QOS_DOMAIN_CONFIG_SET;
    }

    return FWK_SUCCESS;
}
/*
 * Validate the encoding of a QoS capability selector.
 */
static int qos_domain_validate_capability(uint32_t capability)
{
    uint32_t type_bitmap;
    uint32_t subtype_bitmap;

    if ((capability & MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_TYPE_RESERVED_MASK) !=
            0U ||
        (capability &
         MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_SUBTYPE_RESERVED_MASK) != 0U) {
        return FWK_E_RANGE;
    }

    type_bitmap = capability & MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_TYPE_MASK;
    subtype_bitmap =
        capability & MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_SUBTYPE_MASK;

    if ((type_bitmap == 0U) || ((type_bitmap & (type_bitmap - 1U)) != 0U) ||
        ((subtype_bitmap != 0U) &&
         ((subtype_bitmap & (subtype_bitmap - 1U)) != 0U))) {
        return FWK_E_RANGE;
    }

    return FWK_SUCCESS;
}

/*
 * Return the runtime context associated with a QoS domain identifier.
 */
static int qos_domain_get_ctx(
    fwk_id_t domain_id,
    struct qos_domain_ctx **domain_ctx)
{
    uint32_t domain_idx;

    if (domain_ctx == NULL) {
        return FWK_E_PARAM;
    }

    if (!fwk_id_is_type(domain_id, FWK_ID_TYPE_ELEMENT) ||
        (fwk_id_get_module_idx(domain_id) !=
         FWK_MODULE_IDX_SCMI_PERF_QOS_DOMAIN)) {
        return FWK_E_PARAM;
    }

    domain_idx = fwk_id_get_element_idx(domain_id);

    if (domain_idx >= qos_domain_ctx.domain_count) {
        return FWK_E_PARAM;
    }

    *domain_ctx = &qos_domain_ctx.domain_ctx_table[domain_idx];

    return FWK_SUCCESS;
}

/*
 * Find a capability in a QoS domain and return its table index.
 */
static int qos_domain_find_capability_idx(
    const struct qos_domain_ctx *domain_ctx,
    uint32_t capability,
    size_t *capability_idx)
{
    size_t idx;

    if ((domain_ctx == NULL) || (capability_idx == NULL)) {
        return FWK_E_PARAM;
    }

    for (idx = 0; idx < domain_ctx->domain_config->qos_capability_count;
         idx++) {
        if (domain_ctx->domain_config->qos_capabilities[idx].capability ==
            capability) {
            *capability_idx = idx;
            return FWK_SUCCESS;
        }
    }

    return FWK_E_SUPPORT;
}

/* Initialize the QoS domain module context. */
static int qos_domain_init(
    fwk_id_t module_id,
    unsigned int element_count,
    const void *data)
{
    const struct mod_qos_domain_config *config = data;

    (void)module_id;

    if (config == NULL) {
        return FWK_E_PARAM;
    }

    if (config->agent_count > MOD_SCMI_PERF_QOS_MAX_AGENTS) {
        return FWK_E_RANGE;
    }

    qos_domain_ctx.domain_ctx_table =
        fwk_mm_calloc(element_count, sizeof(*qos_domain_ctx.domain_ctx_table));

    if (qos_domain_ctx.domain_ctx_table == NULL) {
        return FWK_E_NOMEM;
    }

    qos_domain_ctx.domain_count = element_count;
    qos_domain_ctx.agent_count = config->agent_count;

    return FWK_SUCCESS;
}

/* Initialize a single QoS domain element. */
static int qos_domain_element_init(
    fwk_id_t element_id,
    unsigned int sub_element_count,
    const void *data)
{
    unsigned int element_idx;
    unsigned int agent_idx;
    size_t capability_idx;
    struct qos_domain_ctx *domain_ctx;
    const struct mod_qos_domain_element_config *domain_config = data;

    (void)sub_element_count;

    if (domain_config == NULL) {
        return FWK_E_PARAM;
    }

    element_idx = fwk_id_get_element_idx(element_id);

    if (element_idx >= qos_domain_ctx.domain_count) {
        return FWK_E_PARAM;
    }

    if ((domain_config->qos_capability_count > 0) &&
        (domain_config->qos_capabilities == NULL)) {
        return FWK_E_PARAM;
    }

    if ((domain_config->qos_capability_count > 0) &&
        (domain_config->qos_default_values == NULL)) {
        return FWK_E_PARAM;
    }

    if (domain_config->qos_capability_count >
        MOD_SCMI_PERF_QOS_MAX_CAPABILITIES) {
        return FWK_E_RANGE;
    }

    domain_ctx = &qos_domain_ctx.domain_ctx_table[element_idx];

    domain_ctx->id = element_id;
    domain_ctx->domain_config = domain_config;
    /*
     * A topology-only domain, such as QOS_CPU_SUBSYSTEM, has no
     * capabilities and therefore does not require per-agent storage.
     */
    if ((domain_config->qos_capability_count == 0) ||
        (qos_domain_ctx.agent_count == 0)) {
        return FWK_SUCCESS;
    }

    /*
     * Validate each product-defined initial value against the corresponding
     * capability range before copying it into the runtime state.
     */
    for (capability_idx = 0;
         capability_idx < domain_config->qos_capability_count;
         capability_idx++) {
        uint32_t default_value =
            domain_config->qos_default_values[capability_idx];

        const struct mod_qos_domain_capability *capability_config =
            &domain_config->qos_capabilities[capability_idx];

        if ((default_value < capability_config->qos_attribute_1_min) ||
            (default_value > capability_config->qos_attribute_1_max)) {
            return FWK_E_RANGE;
        }
    }

    for (agent_idx = 0; agent_idx < qos_domain_ctx.agent_count; agent_idx++) {
        for (capability_idx = 0;
             capability_idx < domain_config->qos_capability_count;
             capability_idx++) {
            domain_ctx->agent_ctx_table[agent_idx]
                .config_values[capability_idx] =
                domain_config->qos_default_values[capability_idx];
        }
    }

    return FWK_SUCCESS;
}

/* Build the parent-child topology for the QoS domains. */
static int qos_domain_bind(fwk_id_t id, unsigned int round)
{
    unsigned int domain_idx;
    uint32_t parent_idx;
    struct qos_domain_ctx *domain_ctx;

    /*
     * Build the topology only during the module-level bind call and only
     * during the first bind round.
     */
    if (!fwk_id_is_type(id, FWK_ID_TYPE_MODULE) || (round != 0)) {
        return FWK_SUCCESS;
    }

    for (domain_idx = 0; domain_idx < qos_domain_ctx.domain_count;
         domain_idx++) {
        domain_ctx = &qos_domain_ctx.domain_ctx_table[domain_idx];
        parent_idx = domain_ctx->domain_config->parent_idx;

        /*
         * UINT32_MAX represents a root QoS domain, which has no parent.
         */
        if (parent_idx == UINT32_MAX) {
            domain_ctx->parent = NULL;
            continue;
        }

        if (parent_idx >= qos_domain_ctx.domain_count) {
            return FWK_E_PARAM;
        }

        domain_ctx->parent = &qos_domain_ctx.domain_ctx_table[parent_idx];
    }

    return FWK_SUCCESS;
}

/* Return the parent domain identifier for a QoS domain. */
static int qos_domain_get_parent_id(fwk_id_t domain_id, fwk_id_t *parent_id)
{
    int status;
    struct qos_domain_ctx *domain_ctx;

    if (parent_id == NULL) {
        return FWK_E_PARAM;
    }

    status = qos_domain_get_ctx(domain_id, &domain_ctx);
    if (status != FWK_SUCCESS) {
        return status;
    }

    /*
     * A root domain has no parent.
     */
    if (domain_ctx->parent == NULL) {
        return FWK_E_SUPPORT;
    }

    *parent_id = domain_ctx->parent->id;

    return FWK_SUCCESS;
}

/* Return the attributes configured for a QoS domain. */
static int qos_domain_get_attributes(
    fwk_id_t domain_id,
    struct mod_qos_domain_attributes *attributes)
{
    int status;
    size_t capability_idx;
    uint32_t capability;
    uint32_t capability_type;
    struct qos_domain_ctx *domain_ctx;

    if (attributes == NULL) {
        return FWK_E_PARAM;
    }

    if (fwk_id_is_type(domain_id, FWK_ID_TYPE_NONE)) {
        return FWK_E_SUPPORT;
    }

    status = qos_domain_get_ctx(domain_id, &domain_ctx);
    if (status != FWK_SUCCESS) {
        return status;
    }

    *attributes = domain_ctx->domain_config->attributes;
    attributes->qos_capability_types = 0U;

    for (capability_idx = 0U;
         capability_idx < domain_ctx->domain_config->qos_capability_count;
         capability_idx++) {
        capability =
            domain_ctx->domain_config->qos_capabilities[capability_idx]
                .capability;
        capability_type =
            (capability & MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_TYPE_MASK) >> 16;

        if ((capability &
             MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_TYPE_RANGE_MASK) != 0U) {
            attributes->qos_capability_types |= capability_type << 16;
        } else {
            attributes->qos_capability_types |= capability_type;
        }
    }

    return FWK_SUCCESS;
}

/* Return capability configuration by capability identifier. */
static int qos_domain_get_capability_attributes(
    fwk_id_t domain_id,
    uint32_t capability,
    struct mod_qos_domain_capability *capability_config)
{
    int status;
    size_t capability_idx;
    struct qos_domain_ctx *domain_ctx;

    if (capability_config == NULL) {
        return FWK_E_PARAM;
    }

    status = qos_domain_get_ctx(domain_id, &domain_ctx);
    if (status != FWK_SUCCESS) {
        return status;
    }

    status = qos_domain_validate_capability(capability);
    if (status != FWK_SUCCESS) {
        return status;
    }

    status =
        qos_domain_find_capability_idx(domain_ctx, capability, &capability_idx);
    if (status != FWK_SUCCESS) {
        return status;
    }

    *capability_config =
        domain_ctx->domain_config->qos_capabilities[capability_idx];

    return FWK_SUCCESS;
}

/* Return capability configuration by capability table index. */
static int qos_domain_get_capability_by_idx(
    fwk_id_t domain_id,
    size_t capability_idx,
    struct mod_qos_domain_capability *capability_config)
{
    int status;
    struct qos_domain_ctx *domain_ctx;

    if (capability_config == NULL) {
        return FWK_E_PARAM;
    }

    status = qos_domain_get_ctx(domain_id, &domain_ctx);
    if (status != FWK_SUCCESS) {
        return status;
    }

    if (capability_idx >= domain_ctx->domain_config->qos_capability_count) {
        return FWK_E_RANGE;
    }

    *capability_config =
        domain_ctx->domain_config->qos_capabilities[capability_idx];

    return FWK_SUCCESS;
}

/* Return the supported subtypes for a QoS capability type. */
static int qos_domain_get_capability_subtypes(
    fwk_id_t domain_id,
    uint32_t capability_type,
    uint32_t *capability_subtypes)
{
    int status;
    size_t capability_idx;
    uint32_t stored_type;
    struct qos_domain_ctx *domain_ctx;

    if (capability_subtypes == NULL) {
        return FWK_E_PARAM;
    }

    status = qos_domain_get_ctx(domain_id, &domain_ctx);
    if (status != FWK_SUCCESS) {
        return status;
    }

    if (((capability_type & SCMI_PERF_QOS_CAPABILITY_TYPE_RESERVED_MASK) !=
         0U) ||
        ((capability_type & SCMI_PERF_QOS_CAPABILITY_TYPE_RANGE_MASK) != 0U)) {
        return FWK_E_RANGE;
    }

    capability_type &= SCMI_PERF_QOS_CAPABILITY_TYPE_BITMAP_MASK;
    if ((capability_type == 0U) ||
        ((capability_type & (capability_type - 1U)) != 0U)) {
        return FWK_E_RANGE;
    }

    *capability_subtypes = 0U;
    status = FWK_E_SUPPORT;

    for (capability_idx = 0U;
         capability_idx < domain_ctx->domain_config->qos_capability_count;
         capability_idx++) {
        stored_type =
            domain_ctx->domain_config->qos_capabilities[capability_idx]
                .capability &
            MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_TYPE_MASK;
        stored_type >>= 16;

        if (stored_type != capability_type) {
            continue;
        }

        *capability_subtypes |=
            domain_ctx->domain_config->qos_capabilities[capability_idx]
                .capability &
            MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_SUBTYPE_MASK;
        status = FWK_SUCCESS;
    }

    return (status == FWK_SUCCESS) ? FWK_SUCCESS : FWK_E_SUPPORT;
}

/* Store the QoS configuration value for an agent and capability. */
static int qos_domain_set_value(
    fwk_id_t domain_id,
    unsigned int agent_id,
    uint32_t capability,
    uint32_t qos_value)
{
    int status;
    size_t capability_idx;
    struct qos_domain_ctx *domain_ctx;
    const struct mod_qos_domain_capability *capability_config;

    status = qos_domain_get_ctx(domain_id, &domain_ctx);
    if (status != FWK_SUCCESS) {
        return status;
    }

    if (agent_id >= qos_domain_ctx.agent_count) {
        return FWK_E_RANGE;
    }

    status = qos_domain_validate_capability(capability);
    if (status != FWK_SUCCESS) {
        return status;
    }

    status =
        qos_domain_find_capability_idx(domain_ctx, capability, &capability_idx);
    if (status != FWK_SUCCESS) {
        return status;
    }

    capability_config =
        &domain_ctx->domain_config->qos_capabilities[capability_idx];

    if (qos_value < capability_config->qos_attribute_1_min) {
        return FWK_E_RANGE;
    }

    if (qos_value > capability_config->qos_attribute_1_max) {
        uint32_t capability_type =
            capability & MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_TYPE_MASK;

        if ((qos_value == UINT32_MAX) ||
            ((capability_type != QOS_RELATIVE_PRIORITY_TYPE) &&
             (capability_type != QOS_PROPORTIONAL_PRIORITY_TYPE))) {
            return FWK_E_RANGE;
        }

        qos_value = capability_config->qos_attribute_1_max;
    }

    domain_ctx->agent_ctx_table[agent_id].config_values[capability_idx] =
        qos_value;

    return FWK_SUCCESS;
}

/* Restore one capability to its platform default for an agent and domain. */
static int qos_domain_reset_capability(
    struct qos_domain_ctx *domain_ctx,
    unsigned int agent_id,
    uint32_t capability)
{
    int status;
    size_t capability_idx;

    status =
        qos_domain_find_capability_idx(domain_ctx, capability, &capability_idx);
    if (status != FWK_SUCCESS) {
        return status;
    }

    domain_ctx->agent_ctx_table[agent_id].config_values[capability_idx] =
        domain_ctx->domain_config->qos_default_values[capability_idx];

    return FWK_SUCCESS;
}

/* Restore a capability to its platform default over the requested scope. */
static int qos_domain_reset_config(
    fwk_id_t domain_id,
    unsigned int agent_id,
    uint32_t capability,
    enum mod_qos_domain_config_operation operation)
{
    int status;
    size_t capability_idx;
    size_t domain_idx;
    bool capability_found = false;
    struct qos_domain_ctx *domain_ctx;
    struct qos_domain_ctx *target_ctx = NULL;

    if (agent_id >= qos_domain_ctx.agent_count) {
        return FWK_E_RANGE;
    }

    status = qos_domain_validate_capability(capability);
    if (status != FWK_SUCCESS) {
        return status;
    }

    if (operation != MOD_QOS_DOMAIN_CONFIG_RESET_PLATFORM) {
        status = qos_domain_get_ctx(domain_id, &target_ctx);
        if (status != FWK_SUCCESS) {
            return status;
        }

        if (operation == MOD_QOS_DOMAIN_CONFIG_RESET_DOMAIN) {
            return qos_domain_reset_capability(
                target_ctx, agent_id, capability);
        }

        if (operation != MOD_QOS_DOMAIN_CONFIG_RESET_SIBLING) {
            return FWK_E_PARAM;
        }

        if (target_ctx->parent == NULL) {
            return qos_domain_reset_capability(
                target_ctx, agent_id, capability);
        }

        /* The requested domain itself must expose the selected capability. */
        status = qos_domain_find_capability_idx(
            target_ctx, capability, &capability_idx);
        if (status != FWK_SUCCESS) {
            return status;
        }
    }

    for (domain_idx = 0; domain_idx < qos_domain_ctx.domain_count;
         domain_idx++) {
        domain_ctx = &qos_domain_ctx.domain_ctx_table[domain_idx];
        if ((operation == MOD_QOS_DOMAIN_CONFIG_RESET_SIBLING) &&
            (domain_ctx->parent != target_ctx->parent)) {
            continue;
        }

        status = qos_domain_reset_capability(domain_ctx, agent_id, capability);
        if (status == FWK_SUCCESS) {
            capability_found = true;
        } else if (status != FWK_E_SUPPORT) {
            return status;
        }
    }

    return capability_found ? FWK_SUCCESS : FWK_E_SUPPORT;
}

static int qos_domain_validate_config(
    fwk_id_t domain_id,
    unsigned int agent_id,
    uint32_t capability,
    uint32_t *qos_value,
    enum mod_qos_domain_config_operation operation,
    bool asynchronous)
{
    int status;
    size_t capability_idx;
    size_t domain_idx;
    bool capability_found = false;
    struct qos_domain_ctx *domain_ctx;
    struct mod_qos_domain_attributes attributes;
    const struct mod_qos_domain_capability *capability_config;

    if (qos_value == NULL) {
        return FWK_E_PARAM;
    }

    if (agent_id >= qos_domain_ctx.agent_count) {
        return FWK_E_RANGE;
    }

    status = qos_domain_validate_capability(capability);
    if (status != FWK_SUCCESS) {
        return status;
    }

    if (operation == MOD_QOS_DOMAIN_CONFIG_RESET_PLATFORM) {
        /*
         * Platform reset has no selected domain. Every domain affected by an
         * asynchronous capability reset must support asynchronous QoS.
         */
        for (domain_idx = 0; domain_idx < qos_domain_ctx.domain_count;
             domain_idx++) {
            domain_ctx = &qos_domain_ctx.domain_ctx_table[domain_idx];
            status = qos_domain_find_capability_idx(
                domain_ctx, capability, &capability_idx);
            if (status == FWK_SUCCESS) {
                capability_found = true;
                if (asynchronous &&
                    !domain_ctx->domain_config->attributes
                         .async_qos_config_support) {
                    return FWK_E_STATE;
                }
                continue;
            }
            if (status != FWK_E_SUPPORT) {
                return status;
            }
        }

        return capability_found ? FWK_SUCCESS : FWK_E_SUPPORT;
    }

    status = qos_domain_get_attributes(domain_id, &attributes);
    if (status != FWK_SUCCESS) {
        return status;
    }

    if (asynchronous && !attributes.async_qos_config_support) {
        return FWK_E_STATE;
    }

    status = qos_domain_get_ctx(domain_id, &domain_ctx);
    if (status != FWK_SUCCESS) {
        return status;
    }

    status =
        qos_domain_find_capability_idx(domain_ctx, capability, &capability_idx);
    if (status != FWK_SUCCESS) {
        return status;
    }

    if (operation != MOD_QOS_DOMAIN_CONFIG_SET) {
        return FWK_SUCCESS;
    }

    capability_config =
        &domain_ctx->domain_config->qos_capabilities[capability_idx];
    if (*qos_value < capability_config->qos_attribute_1_min) {
        return FWK_E_RANGE;
    }

    if (*qos_value > capability_config->qos_attribute_1_max) {
        uint32_t capability_type =
            capability & MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_TYPE_MASK;

        if ((*qos_value == UINT32_MAX) ||
            ((capability_type != QOS_RELATIVE_PRIORITY_TYPE) &&
             (capability_type != QOS_PROPORTIONAL_PRIORITY_TYPE))) {
            return FWK_E_RANGE;
        }

        *qos_value = capability_config->qos_attribute_1_max;
    }

    return FWK_SUCCESS;
}

static int qos_domain_apply_config(
    fwk_id_t domain_id,
    unsigned int agent_id,
    uint32_t capability,
    uint32_t qos_value,
    enum mod_qos_domain_config_operation operation)
{
    if (operation == MOD_QOS_DOMAIN_CONFIG_SET) {
        return qos_domain_set_value(domain_id, agent_id, capability, qos_value);
    }

    return qos_domain_reset_config(domain_id, agent_id, capability, operation);
}

static int qos_domain_execute_config(
    struct mod_qos_domain_config_result *result)
{
    int status;

    if ((result == NULL) || !pending_config.active) {
        return FWK_E_PARAM;
    }

    *result = (struct mod_qos_domain_config_result){
        .capability = pending_config.capability,
        .qos_value = pending_config.qos_value,
        .operation = pending_config.operation,
    };

    status = qos_domain_apply_config(
        pending_config.domain_id,
        pending_config.agent_id,
        pending_config.capability,
        pending_config.qos_value,
        pending_config.operation);

    pending_config = (struct qos_domain_pending_config){ 0 };

    return status;
}

/* Apply a QoS CONFIG_SET operation. */
static int qos_domain_set_config(
    fwk_id_t domain_id,
    unsigned int agent_id,
    uint32_t capability,
    uint32_t qos_value,
    uint32_t flags,
    const struct fwk_event *request_event)
{
    int status;
    enum mod_qos_domain_config_operation decoded_operation;
    bool asynchronous;
    struct fwk_event event;

    status = qos_domain_decode_config_flags(flags, &decoded_operation);
    if (status != FWK_SUCCESS) {
        return status;
    }

    asynchronous = (flags & SCMI_PERF_QOS_CONFIG_ASYNC_FLAG) != 0U;
    status = qos_domain_validate_config(
        domain_id,
        agent_id,
        capability,
        &qos_value,
        decoded_operation,
        asynchronous);
    if (status != FWK_SUCCESS) {
        return status;
    }

    if (asynchronous) {
        if (request_event == NULL) {
            return FWK_E_PARAM;
        }

        if (pending_config.active) {
            return FWK_E_BUSY;
        }

        pending_config = (struct qos_domain_pending_config){
            .active = true,
            .domain_id = domain_id,
            .agent_id = agent_id,
            .capability = capability,
            .qos_value = qos_value,
            .operation = decoded_operation,
        };

        event = *request_event;
        status = fwk_put_event(&event);
        if (status != FWK_SUCCESS) {
            pending_config = (struct qos_domain_pending_config){ 0 };
        }
    } else {
        status = qos_domain_apply_config(
            domain_id, agent_id, capability, qos_value, decoded_operation);
    }

    return status;
}

/* Return the QoS configuration value for an agent and capability. */
static int qos_domain_get_config(
    fwk_id_t domain_id,
    unsigned int agent_id,
    uint32_t capability,
    uint32_t *qos_value)
{
    int status;
    size_t capability_idx;
    struct qos_domain_ctx *domain_ctx;

    if (qos_value == NULL) {
        return FWK_E_PARAM;
    }

    status = qos_domain_get_ctx(domain_id, &domain_ctx);
    if (status != FWK_SUCCESS) {
        return status;
    }

    if (agent_id >= qos_domain_ctx.agent_count) {
        return FWK_E_PARAM;
    }

    status = qos_domain_validate_capability(capability);
    if (status != FWK_SUCCESS) {
        return status;
    }

    status =
        qos_domain_find_capability_idx(domain_ctx, capability, &capability_idx);
    if (status != FWK_SUCCESS) {
        return status;
    }

    *qos_value =
        domain_ctx->agent_ctx_table[agent_id].config_values[capability_idx];

    return FWK_SUCCESS;
}

static void qos_domain_get_priority(
    const struct qos_domain_ctx *domain_ctx,
    unsigned int agent_id,
    uint32_t priority_type,
    uint32_t *boost,
    uint32_t *throttle)
{
    size_t idx;
    uint32_t capability;
    uint32_t subtype;
    uint32_t value;

    *boost = 0U;
    *throttle = 0U;

    for (idx = 0U; idx < domain_ctx->domain_config->qos_capability_count;
         idx++) {
        capability =
            domain_ctx->domain_config->qos_capabilities[idx].capability;
        if ((capability & MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_TYPE_MASK) !=
            priority_type) {
            continue;
        }

        subtype =
            capability & MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_SUBTYPE_MASK;
        value = domain_ctx->agent_ctx_table[agent_id].config_values[idx];
        if (subtype == QOS_PRIORITY_BOOST) {
            *boost = value;
        } else if (subtype == QOS_PRIORITY_THROTTLE) {
            *throttle = value;
        } else if (
            (subtype == QOS_PRIORITY_COMBINED) &&
            (value != domain_ctx->domain_config->qos_default_values[idx])) {
            *boost = value;
            *throttle = value;
        }
    }
}

static uint32_t qos_domain_get_edp(
    const struct qos_domain_ctx *domain_ctx,
    unsigned int agent_id)
{
    size_t idx;
    uint32_t capability;

    for (idx = 0U; idx < domain_ctx->domain_config->qos_capability_count;
         idx++) {
        capability =
            domain_ctx->domain_config->qos_capabilities[idx].capability;
        if ((capability & MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_TYPE_MASK) ==
            QOS_EDP_TYPE) {
            return domain_ctx->agent_ctx_table[agent_id].config_values[idx];
        }
    }

    return 0U;
}

static bool qos_domain_is_preferred_victim(
    uint32_t priority_type,
    uint32_t candidate_priority,
    uint32_t candidate_edp,
    uint32_t candidate_reclaim,
    uint32_t victim_priority,
    uint32_t victim_edp,
    uint32_t victim_reclaim)
{
    if (candidate_priority != victim_priority) {
        return (priority_type == QOS_RELATIVE_PRIORITY_TYPE) ?
            (candidate_priority > victim_priority) :
            (candidate_priority < victim_priority);
    }

    return (candidate_edp > victim_edp) ||
        ((candidate_edp == victim_edp) &&
         (candidate_reclaim > victim_reclaim));
}

static bool qos_domain_uses_proportional_priority(
    const struct qos_domain_ctx *requester_ctx,
    unsigned int agent_id)
{
    size_t domain_idx;
    size_t capability_idx;
    struct qos_domain_ctx *domain_ctx;
    uint32_t capability;

    for (domain_idx = 0U; domain_idx < qos_domain_ctx.domain_count;
         domain_idx++) {
        domain_ctx = &qos_domain_ctx.domain_ctx_table[domain_idx];
        if (domain_ctx->parent != requester_ctx->parent) {
            continue;
        }

        for (capability_idx = 0U;
             capability_idx <
             domain_ctx->domain_config->qos_capability_count;
             capability_idx++) {
            capability = domain_ctx->domain_config
                             ->qos_capabilities[capability_idx]
                             .capability;
            if (((capability &
                  MOD_SCMI_PERF_QOS_DOMAIN_CAPABILITY_TYPE_MASK) ==
                 QOS_PROPORTIONAL_PRIORITY_TYPE) &&
                (domain_ctx->agent_ctx_table[agent_id]
                     .config_values[capability_idx] !=
                 domain_ctx->domain_config
                     ->qos_default_values[capability_idx])) {
                return true;
            }
        }
    }

    return false;
}

static int qos_domain_evaluate_power_request(
    fwk_id_t domain_id,
    unsigned int agent_id,
    uint32_t requested_power,
    const struct mod_qos_domain_power_state *domain_states,
    size_t domain_count,
    struct mod_qos_domain_power_decision *decision)
{
    int status;
    size_t idx;
    uint64_t budget = 0U;
    uint64_t used = 0U;
    uint64_t required;
    uint64_t reclaimable = 0U;
    uint64_t shortfall = 0U;
    uint32_t requester_power = 0U;
    uint32_t requester_priority;
    uint32_t candidate_priority;
    uint32_t candidate_edp;
    uint32_t victim_edp = 0U;
    uint32_t victim_priority = 0U;
    uint32_t priority_type;
    uint32_t unused;
    bool requester_found = false;
    struct qos_domain_ctx *budget_ctx;
    struct qos_domain_ctx *requester_ctx;
    struct qos_domain_ctx *candidate_ctx;
    const struct mod_qos_domain_power_state *state;
    const struct mod_qos_domain_power_state *victim = NULL;

    if ((domain_states == NULL) || (domain_count == 0U) ||
        (decision == NULL)) {
        return FWK_E_PARAM;
    }

    status = qos_domain_get_ctx(domain_id, &requester_ctx);
    if ((status != FWK_SUCCESS) || (agent_id >= qos_domain_ctx.agent_count)) {
        return (status != FWK_SUCCESS) ? status : FWK_E_PARAM;
    }

    budget_ctx = (requester_ctx->parent != NULL) ? requester_ctx->parent :
                                                   requester_ctx;

    priority_type = qos_domain_uses_proportional_priority(
                        requester_ctx, agent_id) ?
        QOS_PROPORTIONAL_PRIORITY_TYPE :
        QOS_RELATIVE_PRIORITY_TYPE;
    qos_domain_get_priority(
        requester_ctx,
        agent_id,
        priority_type,
        &requester_priority,
        &unused);

    *decision = (struct mod_qos_domain_power_decision){
        .action = MOD_QOS_DOMAIN_POWER_DENY,
    };

    for (idx = 0U; idx < domain_count; idx++) {
        state = &domain_states[idx];
        status = qos_domain_get_ctx(state->domain_id, &candidate_ctx);
        if (status != FWK_SUCCESS) {
            return status;
        }
        if ((candidate_ctx != requester_ctx) &&
            (candidate_ctx->parent != requester_ctx->parent)) {
            continue;
        }

        budget += state->max_power;
        used += state->current_power;
        if (candidate_ctx == requester_ctx) {
            requester_power = state->current_power;
            requester_found = true;
            continue;
        }

        qos_domain_get_priority(
            candidate_ctx,
            agent_id,
            priority_type,
            &unused,
            &candidate_priority);
        candidate_edp = qos_domain_get_edp(candidate_ctx, agent_id);

        if ((((priority_type == QOS_RELATIVE_PRIORITY_TYPE) &&
              (candidate_priority > requester_priority)) ||
             ((priority_type == QOS_PROPORTIONAL_PRIORITY_TYPE) &&
              (candidate_priority < requester_priority))) &&
            (state->current_power > state->floor_power)) {
            reclaimable += state->current_power - state->floor_power;
            if ((victim != NULL) &&
                !qos_domain_is_preferred_victim(
                    priority_type,
                    candidate_priority,
                    candidate_edp,
                    state->current_power - state->floor_power,
                    victim_priority,
                    victim_edp,
                    victim->current_power - victim->floor_power)) {
                continue;
            }

            victim = state;
            victim_priority = candidate_priority;
            victim_edp = candidate_edp;
        }
    }

    if (!requester_found) {
        return FWK_E_DATA;
    }

    if (budget <= budget_ctx->domain_config->power_budget_reduction) {
        budget = 0U;
    } else {
        budget -= budget_ctx->domain_config->power_budget_reduction;
    }
    budget_ctx->power_budget = budget;

    required = (requested_power > requester_power) ?
        (uint64_t)requested_power - requester_power :
        0U;
    if ((used <= budget) && (required <= (budget - used))) {
        decision->action = MOD_QOS_DOMAIN_POWER_ADMIT;
    } else {
        shortfall = (used + required) - budget;
    }

    if ((decision->action != MOD_QOS_DOMAIN_POWER_ADMIT) && (victim != NULL) &&
        (reclaimable >= shortfall)) {
        decision->action = MOD_QOS_DOMAIN_POWER_THROTTLE;
        decision->victim_domain_id = victim->domain_id;
        decision->victim_target_level = victim->floor_level;
    }

    return FWK_SUCCESS;
}

/* Provide the QoS domain API to modules binding to this service. */
static int qos_domain_process_bind_request(
    fwk_id_t source_id,
    fwk_id_t target_id,
    fwk_id_t api_id,
    const void **api)
{
    enum mod_scmi_perf_qos_domain_api_idx api_idx =
        (enum mod_scmi_perf_qos_domain_api_idx)fwk_id_get_api_idx(api_id);

    (void)source_id;

    if (api == NULL) {
        return FWK_E_PARAM;
    }

    if (!fwk_id_is_type(target_id, FWK_ID_TYPE_MODULE)) {
        return FWK_E_SUPPORT;
    }

    switch (api_idx) {
    case MOD_SCMI_PERF_QOS_DOMAIN_API_IDX_DISCOVERY:
        *api = &qos_domain_discovery_api;
        break;

    case MOD_SCMI_PERF_QOS_DOMAIN_API_IDX_CONFIGURATION:
        *api = &qos_domain_configuration_api;
        break;

    default:
        return FWK_E_SUPPORT;
    }

    return FWK_SUCCESS;
}

static const struct mod_qos_domain_discovery_api qos_domain_discovery_api = {
    .get_parent_id = qos_domain_get_parent_id,
    .get_attributes = qos_domain_get_attributes,
    .get_capability_attributes = qos_domain_get_capability_attributes,
    .get_capability_by_idx = qos_domain_get_capability_by_idx,
    .get_capability_subtypes = qos_domain_get_capability_subtypes,
};

static const struct mod_qos_domain_configuration_api
    qos_domain_configuration_api = {
        .set_config = qos_domain_set_config,
        .execute_config = qos_domain_execute_config,
        .get_config = qos_domain_get_config,
        .evaluate_power_request = qos_domain_evaluate_power_request,
    };

const struct fwk_module module_scmi_perf_qos_domain = {
    .type = FWK_MODULE_TYPE_SERVICE,
    .api_count = MOD_SCMI_PERF_QOS_DOMAIN_API_IDX_COUNT,
    .init = qos_domain_init,
    .element_init = qos_domain_element_init,
    .bind = qos_domain_bind,
    .process_bind_request = qos_domain_process_bind_request,
};
