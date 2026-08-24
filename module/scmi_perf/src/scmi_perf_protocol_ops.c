/*
 * Arm SCP/MCP Software
 * Copyright (c) 2023-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Description:
 *     SCMI performance protocol/commands handling support.
 */

#include <internal/scmi_perf.h>

#include <mod_dvfs.h>
#include <mod_scmi.h>
#include <mod_scmi_perf.h>
#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
#    include <mod_scmi_perf_qos_domain.h>
#endif

#ifdef BUILD_HAS_SCMI_PERF_PLUGIN_HANDLER
#    include "perf_plugins_handler.h"
#endif

#ifdef BUILD_HAS_MOD_RESOURCE_PERMS
#    include <mod_resource_perms.h>
#endif

#ifdef BUILD_HAS_MOD_STATISTICS
#    include <mod_stats.h>
#endif

#include <fwk_core.h>
#include <fwk_event.h>
#include <fwk_id.h>
#include <fwk_log.h>
#include <fwk_mm.h>
#include <fwk_module.h>
#include <fwk_module_idx.h>
#include <fwk_status.h>
#include <fwk_string.h>

#include <string.h>

static const fwk_id_t scmi_perf_get_level = FWK_ID_EVENT_INIT(
    FWK_MODULE_IDX_SCMI_PERF,
    SCMI_PERF_EVENT_IDX_LEVEL_GET_REQUEST);

struct scmi_perf_event_parameters {
    fwk_id_t domain_id;
    fwk_id_t service_id;
    uint32_t scmi_domain_id;
};

#define MOD_SCMI_PERF_NOTIFICATION_COUNT 2

#if defined(BUILD_HAS_SCMI_NOTIFICATIONS) && \
    defined(BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN)
struct scmi_perf_qos_notification_queue {
    struct scmi_perf_level_changed *entries;
    size_t depth;
    size_t head;
    size_t tail;
    size_t count;
};
#endif

static int scmi_perf_protocol_version_handler(
    fwk_id_t service_id,
    const uint32_t *payload);
static int scmi_perf_protocol_attributes_handler(
    fwk_id_t service_id,
    const uint32_t *payload);
static int scmi_perf_protocol_message_attributes_handler(
    fwk_id_t service_id,
    const uint32_t *payload);
static int scmi_perf_domain_attributes_handler(
    fwk_id_t service_id,
    const uint32_t *payload);
static int scmi_perf_describe_levels_handler(
    fwk_id_t service_id,
    const uint32_t *payload);
static int scmi_perf_level_set_handler(
    fwk_id_t service_id,
    const uint32_t *payload);
static int scmi_perf_level_get_handler(
    fwk_id_t service_id,
    const uint32_t *payload);
static int scmi_perf_limits_set_handler(
    fwk_id_t service_id,
    const uint32_t *payload);
static int scmi_perf_limits_get_handler(
    fwk_id_t service_id,
    const uint32_t *payload);
#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
static int scmi_perf_describe_fast_channels(
    fwk_id_t service_id,
    const uint32_t *payload);
#endif
#ifdef BUILD_HAS_SCMI_NOTIFICATIONS
static int scmi_perf_limits_notify(
    fwk_id_t service_id,
    const uint32_t *payload);
static int scmi_perf_level_notify(fwk_id_t service_id, const uint32_t *payload);
#endif

static int scmi_perf_domain_name_get_handler(
    fwk_id_t service_id,
    const uint32_t *payload);

#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
static int scmi_perf_qos_capability_subtypes_handler(
    fwk_id_t service_id,
    const uint32_t *payload);
static int scmi_perf_qos_attributes_handler(
    fwk_id_t service_id,
    const uint32_t *payload);
static int scmi_perf_qos_config_get_handler(
    fwk_id_t service_id,
    const uint32_t *payload);
static int scmi_perf_qos_config_set_handler(
    fwk_id_t service_id,
    const uint32_t *payload);
#endif

static int scmi_perf_negotiate_protocol_version_handler(
    fwk_id_t service_id,
    const uint32_t *payload);

static handler_table_t handler_table[MOD_SCMI_PERF_COMMAND_COUNT] = {
    [MOD_SCMI_PROTOCOL_VERSION] = scmi_perf_protocol_version_handler,
    [MOD_SCMI_PROTOCOL_ATTRIBUTES] = scmi_perf_protocol_attributes_handler,
    [MOD_SCMI_PROTOCOL_MESSAGE_ATTRIBUTES] =
        scmi_perf_protocol_message_attributes_handler,
    [MOD_SCMI_PERF_DOMAIN_ATTRIBUTES] = scmi_perf_domain_attributes_handler,
    [MOD_SCMI_PERF_DESCRIBE_LEVELS] = scmi_perf_describe_levels_handler,
    [MOD_SCMI_PERF_LIMITS_SET] = scmi_perf_limits_set_handler,
    [MOD_SCMI_PERF_LIMITS_GET] = scmi_perf_limits_get_handler,
    [MOD_SCMI_PERF_LEVEL_SET] = scmi_perf_level_set_handler,
    [MOD_SCMI_PERF_LEVEL_GET] = scmi_perf_level_get_handler,
#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
    [MOD_SCMI_PERF_DESCRIBE_FAST_CHANNEL] = scmi_perf_describe_fast_channels,
#endif
#ifdef BUILD_HAS_SCMI_NOTIFICATIONS
    [MOD_SCMI_PERF_NOTIFY_LIMITS] = scmi_perf_limits_notify,
    [MOD_SCMI_PERF_NOTIFY_LEVEL] = scmi_perf_level_notify,
#endif
    [MOD_SCMI_PERF_DOMAIN_NAME_GET] = scmi_perf_domain_name_get_handler,

#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
    [MOD_SCMI_PERF_QOS_CAPABILITY_SUBTYPES] =
        scmi_perf_qos_capability_subtypes_handler,
    [MOD_SCMI_PERF_QOS_ATTRIBUTES] = scmi_perf_qos_attributes_handler,
    [MOD_SCMI_PERF_QOS_CONFIG_GET] = scmi_perf_qos_config_get_handler,
    [MOD_SCMI_PERF_QOS_CONFIG_SET] = scmi_perf_qos_config_set_handler,
#endif

    [MOD_SCMI_NEGOTIATE_PROTOCOL_VERSION] =
        scmi_perf_negotiate_protocol_version_handler,
};

static size_t payload_size_table[MOD_SCMI_PERF_COMMAND_COUNT] = {
    [MOD_SCMI_PROTOCOL_VERSION] = 0,
    [MOD_SCMI_PROTOCOL_ATTRIBUTES] = 0,
    [MOD_SCMI_PROTOCOL_MESSAGE_ATTRIBUTES] =
        (unsigned int)sizeof(struct scmi_protocol_message_attributes_a2p),
    [MOD_SCMI_PERF_DOMAIN_ATTRIBUTES] =
        (unsigned int)sizeof(struct scmi_perf_domain_attributes_a2p),
    [MOD_SCMI_PERF_DESCRIBE_LEVELS] =
        (unsigned int)sizeof(struct scmi_perf_describe_levels_a2p),
    [MOD_SCMI_PERF_LEVEL_SET] =
        (unsigned int)sizeof(struct scmi_perf_level_set_a2p),
    [MOD_SCMI_PERF_LEVEL_GET] =
        (unsigned int)sizeof(struct scmi_perf_level_get_a2p),
    [MOD_SCMI_PERF_LIMITS_SET] =
        (unsigned int)sizeof(struct scmi_perf_limits_set_a2p),
    [MOD_SCMI_PERF_LIMITS_GET] =
        (unsigned int)sizeof(struct scmi_perf_limits_get_a2p),
#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
    [MOD_SCMI_PERF_DESCRIBE_FAST_CHANNEL] =
        sizeof(struct scmi_perf_describe_fc_a2p),
#endif
#ifdef BUILD_HAS_SCMI_NOTIFICATIONS
    [MOD_SCMI_PERF_NOTIFY_LIMITS] = sizeof(struct scmi_perf_notify_limits_a2p),
    [MOD_SCMI_PERF_NOTIFY_LEVEL] = sizeof(struct scmi_perf_notify_level_a2p),
#endif
    [MOD_SCMI_PERF_DOMAIN_NAME_GET] = sizeof(struct scmi_perf_domain_name_a2p),

#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
    [MOD_SCMI_PERF_QOS_CAPABILITY_SUBTYPES] =
        sizeof(struct scmi_perf_qos_capability_subtypes_a2p),
    [MOD_SCMI_PERF_QOS_ATTRIBUTES] =
        sizeof(struct scmi_perf_qos_attributes_a2p),
    [MOD_SCMI_PERF_QOS_CONFIG_GET] =
        sizeof(struct scmi_perf_qos_config_get_a2p),
    [MOD_SCMI_PERF_QOS_CONFIG_SET] =
        sizeof(struct scmi_perf_qos_config_set_a2p),
#endif

    [MOD_SCMI_NEGOTIATE_PROTOCOL_VERSION] =
        sizeof(struct scmi_perf_negotiate_version_a2p),
};

static struct scmi_perf_protocol_ctx {
    struct mod_scmi_perf_ctx *scmi_perf_ctx;

    struct mod_scmi_perf_private_api_perf_stub *api_stub;

    /* Pointer to a table of operations */
    struct perf_operations *perf_ops_table;

#ifdef BUILD_HAS_SCMI_NOTIFICATIONS
    /* Number of active agents */
    unsigned int agent_count;

    /* SCMI notification API */
    const struct mod_scmi_notification_api *scmi_notification_api;

#    ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
    struct scmi_perf_qos_notification_queue qos_notification_queue;
#    endif
#endif

#ifdef BUILD_HAS_MOD_RESOURCE_PERMS
    /* SCMI Resource Permissions API */
    const struct mod_res_permissions_api *res_perms_api;
#endif

#ifdef BUILD_HAS_MOD_STATISTICS
    /* Statistics module API */
    const struct mod_stats_api *stats_api;
#endif

    uint32_t agent_version[MOD_SCMI_AGENT_ID_MAX + 1];

} perf_prot_ctx;

#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
struct scmi_perf_qos_config_set_event_params {
    uint32_t domain_id;
    bool ignore_delayed_response;
};

_Static_assert(
    sizeof(struct scmi_perf_qos_config_set_event_params) <=
        FWK_EVENT_PARAMETERS_SIZE,
    "QoS CONFIG_SET event parameters exceed the framework limit");
#endif

/* This identifier is either:
 * - the element type version of the one built by the perf-plugins-handler
 *      (sub-element type)
 * - or the DVFS domain
 */
static inline fwk_id_t get_dvfs_dependency_id(unsigned int el_idx)
{
#ifdef BUILD_HAS_SCMI_PERF_PLUGIN_HANDLER
    fwk_id_t id;

    id = perf_plugins_get_dependency_id(el_idx);
    return fwk_id_build_element_id(
        fwk_module_id_dvfs, fwk_id_get_element_idx(id));
#else
    return FWK_ID_ELEMENT(FWK_MODULE_IDX_DVFS, el_idx);
#endif
}

#ifdef BUILD_HAS_MOD_RESOURCE_PERMS

/*
 * SCMI Resource Permissions handler
 */
static int get_perf_domain_id(const uint32_t *payload, unsigned int *domain_id)
{
    /*
     * Every SCMI Performance message is formatted with the domain ID
     * as the first message element. We will use the perf_limits_get
     * message as a basic format to retrieve the domain ID to avoid
     * unnecessary code.
     */
    const struct scmi_perf_limits_get_a2p *parameters =
        (const struct scmi_perf_limits_get_a2p *)payload;

    if (parameters->domain_id >= perf_prot_ctx.scmi_perf_ctx->domain_count) {
        return FWK_E_PARAM;
    }

    *domain_id = parameters->domain_id;
    return FWK_SUCCESS;
}

static int scmi_perf_permissions_handler(
    fwk_id_t service_id,
    const uint32_t *payload,
    unsigned int message_id)
{
    struct mod_scmi_perf_ctx *scmi_perf_ctx = perf_prot_ctx.scmi_perf_ctx;
    enum mod_res_perms_permissions perms;
    unsigned int agent_id, domain_id;
    int status;

    status = scmi_perf_ctx->scmi_api->get_agent_id(service_id, &agent_id);
    if (status != FWK_SUCCESS) {
        return FWK_E_ACCESS;
    }

    status = get_perf_domain_id(payload, &domain_id);
    if (status != FWK_SUCCESS) {
        return FWK_E_PARAM;
    }

    perms = perf_prot_ctx.res_perms_api->agent_has_resource_permission(
        agent_id, MOD_SCMI_PROTOCOL_ID_PERF, message_id, domain_id);

    if (perms == MOD_RES_PERMS_ACCESS_ALLOWED) {
        return FWK_SUCCESS;
    } else {
        return FWK_E_ACCESS;
    }
}

#endif

/*
 * Protocol command handlers
 */

static bool scmi_perf_domain_is_qos_only(uint32_t domain_id)
{
    return perf_prot_ctx.scmi_perf_ctx->domain_ctx_table[domain_id].qos_only;
}

static int scmi_perf_protocol_version_handler(
    fwk_id_t service_id,
    const uint32_t *payload)
{
    struct scmi_protocol_version_p2a return_values = {
        .status = (int32_t)SCMI_SUCCESS,
        .version = SCMI_PROTOCOL_VERSION_PERF_V4_1,
    };

    return perf_prot_ctx.scmi_perf_ctx->scmi_api->respond(
        service_id, &return_values, sizeof(return_values));
}

static int scmi_perf_protocol_attributes_handler(
    fwk_id_t service_id,
    const uint32_t *payload)
{
    int status;
    uint32_t domain_idx;
    uint32_t visible_domain_count;
    unsigned int agent_id;
    struct mod_scmi_perf_ctx *scmi_perf_ctx = perf_prot_ctx.scmi_perf_ctx;

    struct scmi_perf_protocol_attributes_p2a return_values = {
        .status = (int32_t)SCMI_SUCCESS,
    };
    uint32_t addr_low = 0, addr_high = 0, len = 0;

    status = scmi_perf_ctx->scmi_api->get_agent_id(service_id, &agent_id);
    if (status != FWK_SUCCESS) {
        return_values.status = (int32_t)SCMI_GENERIC_ERROR;
        goto exit;
    }

    visible_domain_count = scmi_perf_ctx->domain_count;
    if (perf_prot_ctx.agent_version[agent_id] <
        SCMI_PROTOCOL_VERSION_PERF_V4_1) {
        for (domain_idx = 0U; domain_idx < scmi_perf_ctx->domain_count;
             domain_idx++) {
            if (scmi_perf_domain_is_qos_only(domain_idx)) {
                visible_domain_count--;
            }
        }
    }

    return_values.attributes = SCMI_PERF_PROTOCOL_ATTRIBUTES(
        SCMI_PERF_POWER_CONSUMPTION_UNIT_MILLIWATT, visible_domain_count);

#ifdef BUILD_HAS_MOD_STATISTICS
    status = perf_prot_ctx.stats_api->get_statistics_desc(
        fwk_module_id_scmi_perf, &addr_low, &addr_high, &len);
    if (status != FWK_SUCCESS) {
        return_values.status = (int32_t)SCMI_GENERIC_ERROR;
    }
#endif

    return_values.statistics_len = len;
    return_values.statistics_address_low = addr_low;
    return_values.statistics_address_high = addr_high;

exit:
    return scmi_perf_ctx->scmi_api->respond(
        service_id,
        &return_values,
        (return_values.status == SCMI_SUCCESS) ? sizeof(return_values) :
                                                 sizeof(return_values.status));
}

static int scmi_perf_protocol_message_attributes_handler(
    fwk_id_t service_id,
    const uint32_t *payload)
{
    const struct scmi_protocol_message_attributes_a2p *parameters;
    struct scmi_protocol_message_attributes_p2a return_values;

    parameters = (const struct scmi_protocol_message_attributes_a2p *)payload;

    if ((parameters->message_id < FWK_ARRAY_SIZE(handler_table)) &&
        (handler_table[parameters->message_id] != NULL)) {
        return_values = (struct scmi_protocol_message_attributes_p2a){
            .status = SCMI_SUCCESS,
        };
    } else {
        return_values.status = (int32_t)SCMI_NOT_FOUND;
    }

    return_values.attributes = 0;
#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
    if (perf_fch_prot_msg_attributes_has_fastchannels(parameters)) {
        return_values.attributes = 1; /* Fast Channel available */
    }
#endif

    return perf_prot_ctx.scmi_perf_ctx->scmi_api->respond(
        service_id,
        &return_values,
        (return_values.status == SCMI_SUCCESS) ? sizeof(return_values) :
                                                 sizeof(return_values.status));
}

#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
static int scmi_perf_qos_id_to_domain_id(
    fwk_id_t qos_domain_id,
    uint32_t *scmi_domain_id)
{
    uint32_t domain_idx;
    const struct mod_scmi_perf_domain_config *domain_config;
    struct mod_scmi_perf_ctx *scmi_perf_ctx = perf_prot_ctx.scmi_perf_ctx;

    for (domain_idx = 0U; domain_idx < scmi_perf_ctx->domain_count;
         domain_idx++) {
        domain_config = &(*scmi_perf_ctx->config->domains)[domain_idx];
        if (fwk_id_is_equal(domain_config->qos_domain_id, qos_domain_id)) {
            *scmi_domain_id = domain_idx;
            return FWK_SUCCESS;
        }
    }

    return FWK_E_SUPPORT;
}
#endif

static int scmi_perf_domain_attributes_handler(
    fwk_id_t service_id,
    const uint32_t *payload)
{
    int status = FWK_SUCCESS;
    int respond_status;
    unsigned int agent_id;
    const struct scmi_perf_domain_attributes_a2p *parameters;
    uint32_t permissions = 0U;
    fwk_id_t domain_id = FWK_ID_NONE;
    const char *domain_name;
    struct mod_dvfs_opp opp = { 0 };
    struct scmi_perf_domain_ctx *domain_ctx;
    struct scmi_perf_domain_attributes_v4_1_p2a return_values = {
        .common.status = (int32_t)SCMI_GENERIC_ERROR,
        .qos_parent_id = UINT32_MAX,
    };
#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
    fwk_id_t qos_parent_id;
    const struct mod_scmi_perf_domain_config *domain_config;
    struct mod_qos_domain_attributes qos_attributes = { 0 };
#endif
    bool notifications = false;
    bool fast_channels = false;
    bool extended_domain = false;
    bool set_levels = false;
    bool set_limits = false;
    bool level_indexing = false;
    bool async_qos_config = false;
    bool qos_only = false;
    bool sustained_reduction = false;
    bool autonomous_perf = false;
    bool use_v4_1_format = false;
    size_t sustained_perf_level = 0U;
    size_t guaranteed_perf_level = 0U;
    size_t response_size;
    struct mod_scmi_perf_ctx *scmi_perf_ctx = perf_prot_ctx.scmi_perf_ctx;

    parameters = (const struct scmi_perf_domain_attributes_a2p *)payload;
    if (parameters->domain_id >= scmi_perf_ctx->domain_count) {
        return_values.common.status = (int32_t)SCMI_NOT_FOUND;
        goto exit;
    }

    domain_ctx = &scmi_perf_ctx->domain_ctx_table[parameters->domain_id];

    status = scmi_perf_ctx->scmi_api->get_agent_id(service_id, &agent_id);
    if (status != FWK_SUCCESS) {
        goto exit;
    }

    use_v4_1_format = perf_prot_ctx.agent_version[agent_id] >=
        SCMI_PROTOCOL_VERSION_PERF_V4_1;
    if (domain_ctx->qos_only && !use_v4_1_format) {
        return_values.common.status = (int32_t)SCMI_NOT_FOUND;
        goto exit;
    }
    qos_only = domain_ctx->qos_only;

#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
    domain_config = &(*scmi_perf_ctx->config->domains)[parameters->domain_id];
    if (use_v4_1_format && (scmi_perf_ctx->qos_domain_discovery_api == NULL)) {
        goto exit;
    }

    if (use_v4_1_format &&
        fwk_id_is_type(domain_config->qos_domain_id, FWK_ID_TYPE_ELEMENT)) {
        status = scmi_perf_ctx->qos_domain_discovery_api->get_attributes(
            domain_config->qos_domain_id, &qos_attributes);
        if (status != FWK_SUCCESS) {
            goto exit;
        }

        async_qos_config = qos_attributes.async_qos_config_support;
        qos_only = qos_attributes.qos_only;
        sustained_reduction = qos_attributes.sustained_perf_reduction_support;
        autonomous_perf = qos_attributes.autonomous_perf_support;
        guaranteed_perf_level = qos_attributes.guaranteed_perf_level;
        return_values.qos_capability_types =
            qos_attributes.qos_capability_types;

        status = scmi_perf_ctx->qos_domain_discovery_api->get_parent_id(
            domain_config->qos_domain_id, &qos_parent_id);
        if (status == FWK_SUCCESS) {
            status = scmi_perf_qos_id_to_domain_id(
                qos_parent_id, &return_values.qos_parent_id);
            if (status != FWK_SUCCESS) {
                goto exit;
            }
        } else if (status == FWK_E_SUPPORT) {
            status = FWK_SUCCESS;
        } else {
            goto exit;
        }
    }
#endif

    if (!qos_only) {
#ifndef BUILD_HAS_MOD_RESOURCE_PERMS
        permissions = ((uint32_t)MOD_SCMI_PERF_PERMS_SET_LIMITS) |
            ((uint32_t)MOD_SCMI_PERF_PERMS_SET_LEVEL);
#else
        status = scmi_perf_permissions_handler(
            service_id, payload, (unsigned int)MOD_SCMI_PERF_LIMITS_SET);
        if (status == FWK_SUCCESS) {
            permissions = (uint8_t)MOD_SCMI_PERF_PERMS_SET_LIMITS;
        }
        status = scmi_perf_permissions_handler(
            service_id, payload, (unsigned int)MOD_SCMI_PERF_LEVEL_SET);
        if (status == FWK_SUCCESS) {
            permissions |= (uint32_t)MOD_SCMI_PERF_PERMS_SET_LEVEL;
        }
#endif

        domain_id = get_dvfs_dependency_id(parameters->domain_id);
        status = scmi_perf_ctx->dvfs_api->get_sustained_opp(domain_id, &opp);
        if (status != FWK_SUCCESS) {
            goto exit;
        }

#ifdef BUILD_HAS_SCMI_NOTIFICATIONS
        notifications = true;
#endif
#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
        fast_channels = perf_fch_domain_has_fastchannels(parameters->domain_id);
#endif

        set_levels =
            (permissions & (uint32_t)MOD_SCMI_PERF_PERMS_SET_LEVEL) != 0U;
        set_limits =
            (permissions & (uint32_t)MOD_SCMI_PERF_PERMS_SET_LIMITS) != 0U;
        domain_name = fwk_module_get_element_name(fwk_id_build_element_id(
            domain_id, fwk_id_get_element_idx(domain_id)));
    } else {
#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
        domain_name = fwk_module_get_element_name(domain_config->qos_domain_id);
#else
        return_values.common.status = (int32_t)SCMI_NOT_SUPPORTED;
        goto exit;
#endif
    }

    if (perf_prot_ctx.agent_version[agent_id] >=
        SCMI_PROTOCOL_VERSION_PERF_V3) {
        extended_domain = strlen(domain_name) >= DOMAIN_NAME_LEGACY_MAX_LENGTH;
    }

    if (!qos_only) {
        if (perf_prot_ctx.agent_version[agent_id] <
            SCMI_PROTOCOL_VERSION_PERF_V4) {
            sustained_perf_level = opp.level;
        } else {
            level_indexing = domain_ctx->level_indexing_enabled;
            if (level_indexing) {
                status = scmi_perf_ctx->dvfs_api->get_level_id(
                    domain_id, opp.level, &sustained_perf_level);
                if (status != FWK_SUCCESS) {
                    goto exit;
                }

                if (guaranteed_perf_level != 0U) {
                    status = scmi_perf_ctx->dvfs_api->get_level_id(
                        domain_id,
                        guaranteed_perf_level,
                        &guaranteed_perf_level);
                    if (status != FWK_SUCCESS) {
                        goto exit;
                    }
                }
            } else {
                sustained_perf_level = opp.level;
            }
        }
    }

    return_values.common = (struct scmi_perf_domain_attributes_p2a){
        .status = SCMI_SUCCESS,
        .attributes = SCMI_PERF_DOMAIN_ATTRIBUTES(
            (uint32_t)notifications,
            (uint32_t)notifications,
            (uint32_t)set_levels,
            (uint32_t)set_limits,
            (uint32_t)fast_channels,
            (uint32_t)extended_domain,
            (uint32_t)level_indexing,
            (uint32_t)async_qos_config,
            (uint32_t)qos_only,
            (uint32_t)sustained_reduction,
            (uint32_t)autonomous_perf),
        .rate_limit = 0U,
        .sustained_freq = opp.frequency,
        .sustained_perf_level = (uint32_t)sustained_perf_level,
    };

    fwk_str_strncpy(
        (char *)return_values.common.name,
        domain_name,
        sizeof(return_values.common.name) - 1U);
    return_values.guaranteed_perf_level = (uint32_t)guaranteed_perf_level;

exit:
    response_size = (return_values.common.status != SCMI_SUCCESS) ?
        sizeof(return_values.common.status) :
        use_v4_1_format ? sizeof(return_values) :
                          sizeof(return_values.common);
    respond_status = scmi_perf_ctx->scmi_api->respond(
        service_id, &return_values, response_size);

    if (respond_status != FWK_SUCCESS) {
        FWK_LOG_DEBUG("[SCMI-PERF] %s @%d", __func__, __LINE__);
    }

    return status;
}

static int scmi_perf_describe_levels_handler(
    fwk_id_t service_id,
    const uint32_t *payload)
{
    int status, respond_status;
    size_t max_payload_size;
    const struct scmi_perf_describe_levels_a2p *parameters;
    fwk_id_t domain_id;
    struct scmi_perf_level perf_level;
    struct scmi_perf_level_v4 perf_level_v4;
    unsigned int num_levels, level_index, level_index_max;
    unsigned int agent_id;
    size_t level_size;
    size_t levels_max;
    size_t payload_size;
    size_t opp_count;
    struct mod_dvfs_opp opp;
    uint16_t latency;
    struct scmi_perf_describe_levels_p2a return_values = {
        .status = (int32_t)SCMI_GENERIC_ERROR,
    };
    struct mod_scmi_perf_ctx *scmi_perf_ctx = perf_prot_ctx.scmi_perf_ctx;
    struct scmi_perf_domain_ctx *domain_ctx;
    bool level_indexing;
    bool use_v4_format;

    payload_size = sizeof(return_values);

    status = scmi_perf_ctx->scmi_api->get_max_payload_size(
        service_id, &max_payload_size);
    if (status != FWK_SUCCESS) {
        goto exit;
    }

    status =
        (SCMI_PERF_LEVELS_MAX(max_payload_size) > 0) ? FWK_SUCCESS : FWK_E_SIZE;
    if (status != FWK_SUCCESS) {
        goto exit;
    }

    parameters = (const struct scmi_perf_describe_levels_a2p *)payload;

    /* Validate the domain identifier */
    if (parameters->domain_id >= scmi_perf_ctx->domain_count) {
        return_values.status = (int32_t)SCMI_NOT_FOUND;

        goto exit;
    }

    if (scmi_perf_domain_is_qos_only(parameters->domain_id)) {
        status = FWK_SUCCESS;
        return_values.status = (int32_t)SCMI_NOT_SUPPORTED;
        goto exit;
    }

    /* Get the number of operating points for the domain */
    domain_id = get_dependency_id(parameters->domain_id);
    status = scmi_perf_ctx->dvfs_api->get_opp_count(domain_id, &opp_count);
    if (status != FWK_SUCCESS) {
        goto exit;
    }

    status = scmi_perf_ctx->scmi_api->get_agent_id(service_id, &agent_id);
    if (status != FWK_SUCCESS) {
        goto exit;
    }

    domain_ctx = &scmi_perf_ctx->domain_ctx_table[parameters->domain_id];
    use_v4_format =
        (perf_prot_ctx.agent_version[agent_id] >=
         SCMI_PROTOCOL_VERSION_PERF_V4);
    level_indexing =
        (use_v4_format && (domain_ctx->level_indexing_enabled == true));

    level_size =
        (use_v4_format == true) ? sizeof(perf_level_v4) : sizeof(perf_level);

    levels_max = (max_payload_size - sizeof(return_values)) / level_size;

    /* Validate level index */
    level_index = parameters->level_index;
    if (level_index >= opp_count) {
        return_values.status = (int32_t)SCMI_INVALID_PARAMETERS;

        goto exit;
    }

    /* Identify the maximum number of performance levels we can send at once */
    if (levels_max < (opp_count - level_index)) {
        num_levels = (unsigned int)levels_max;
    } else {
        num_levels = (unsigned int)(opp_count - level_index);
    }

    level_index_max = (level_index + num_levels - 1);

    status = scmi_perf_ctx->dvfs_api->get_latency(domain_id, &latency);
    if (status != FWK_SUCCESS) {
        goto exit;
    }

    /* Copy DVFS data into returned data structure */
    for (; level_index <= level_index_max;
         level_index++, payload_size += level_size) {
        status =
            scmi_perf_ctx->dvfs_api->get_nth_opp(domain_id, level_index, &opp);
        if (status != FWK_SUCCESS) {
            goto exit;
        }

        if (use_v4_format) {
            perf_level_v4.power_cost = opp.power;
            perf_level_v4.attributes = SCMI_PERF_LEVEL_ATTRIBUTES(latency);
            perf_level_v4.indicative_frequency = opp.frequency;
            perf_level_v4.level_index = level_index;
            perf_level_v4.performance_level =
                level_indexing ? level_index : opp.level;

            status = scmi_perf_ctx->scmi_api->write_payload(
                service_id,
                payload_size,
                &perf_level_v4,
                sizeof(perf_level_v4));
        } else {
            perf_level.power_cost = opp.power;
            perf_level.performance_level = opp.level;
            perf_level.attributes = SCMI_PERF_LEVEL_ATTRIBUTES(latency);

            status = scmi_perf_ctx->scmi_api->write_payload(
                service_id, payload_size, &perf_level, sizeof(perf_level));
        }
        if (status != FWK_SUCCESS) {
            goto exit;
        }
    }

    return_values = (struct scmi_perf_describe_levels_p2a){
        .status = SCMI_SUCCESS,
        .num_levels =
            SCMI_PERF_NUM_LEVELS(num_levels, (opp_count - level_index_max - 1))
    };

    status = scmi_perf_ctx->scmi_api->write_payload(
        service_id, 0, &return_values, sizeof(return_values));

exit:
    respond_status = scmi_perf_ctx->scmi_api->respond(
        service_id,
        (return_values.status == SCMI_SUCCESS) ? NULL : &return_values.status,
        (return_values.status == SCMI_SUCCESS) ? payload_size :
                                                 sizeof(return_values.status));
    if (respond_status != FWK_SUCCESS) {
        FWK_LOG_DEBUG("[SCMI-PERF] %s @%d", __func__, __LINE__);
    }

    return status;
}

static int scmi_perf_limits_set_handler(
    fwk_id_t service_id,
    const uint32_t *payload)
{
    int status, respond_status;
    unsigned int agent_id;
    const struct scmi_perf_limits_set_a2p *parameters;
    uint32_t range_min, range_max;
    fwk_id_t domain_id;
    struct mod_dvfs_opp opp;
    struct scmi_perf_limits_set_p2a return_values = {
        .status = (int32_t)SCMI_GENERIC_ERROR,
    };
    enum mod_scmi_perf_policy_status policy_status;
    struct mod_scmi_perf_ctx *scmi_perf_ctx = perf_prot_ctx.scmi_perf_ctx;
    struct scmi_perf_domain_ctx *domain_ctx;

    parameters = (const struct scmi_perf_limits_set_a2p *)payload;

    if (parameters->domain_id >= scmi_perf_ctx->domain_count) {
        status = FWK_SUCCESS;
        return_values.status = (int32_t)SCMI_NOT_FOUND;

        goto exit;
    }

    if (scmi_perf_domain_is_qos_only(parameters->domain_id)) {
        status = FWK_SUCCESS;
        return_values.status = (int32_t)SCMI_NOT_SUPPORTED;
        goto exit;
    }

    status = scmi_perf_ctx->scmi_api->get_agent_id(service_id, &agent_id);
    if (status != FWK_SUCCESS) {
        goto exit;
    }

    if ((parameters->range_max == 0) && (parameters->range_min == 0)) {
        return_values.status = (int32_t)SCMI_INVALID_PARAMETERS;
        goto exit;
    }

    domain_id = get_dependency_id(parameters->domain_id);
    domain_ctx = &scmi_perf_ctx->domain_ctx_table[parameters->domain_id];

    range_min = domain_ctx->level_limits.minimum;
    range_max = domain_ctx->level_limits.maximum;

    if ((domain_ctx->level_indexing_enabled == true) &&
        (perf_prot_ctx.agent_version[agent_id] >=
         SCMI_PROTOCOL_VERSION_PERF_V4)) {
        if (parameters->range_min != 0U) {
            status = scmi_perf_ctx->dvfs_api->get_nth_opp(
                domain_id, parameters->range_min, &opp);
            if (status != FWK_SUCCESS) {
                return_values.status = (int32_t)SCMI_OUT_OF_RANGE;
                goto exit;
            }

            range_min = opp.level;
        }

        if (parameters->range_max != 0U) {
            status = scmi_perf_ctx->dvfs_api->get_nth_opp(
                domain_id, parameters->range_max, &opp);
            if (status != FWK_SUCCESS) {
                return_values.status = (int32_t)SCMI_OUT_OF_RANGE;
                goto exit;
            }

            range_max = opp.level;
        }
    } else {
        if (parameters->range_min != 0U) {
            range_min = parameters->range_min;
        }

        if (parameters->range_max != 0U) {
            range_max = parameters->range_max;
        }
    }

    if (range_min > range_max) {
        return_values.status = (int32_t)SCMI_INVALID_PARAMETERS;
        goto exit;
    }

    status = scmi_perf_limits_set_policy(
        &policy_status, &range_min, &range_max, agent_id, domain_id);

    if (status != FWK_SUCCESS) {
        return_values.status = (int32_t)SCMI_GENERIC_ERROR;
        goto exit;
    }
    if (policy_status == MOD_SCMI_PERF_SKIP_MESSAGE_HANDLER) {
        return_values.status = (int32_t)SCMI_SUCCESS;
        goto exit;
    }

    status = perf_prot_ctx.api_stub->perf_set_limits(
        domain_id,
        agent_id,
        &((struct mod_scmi_perf_level_limits){ .minimum = range_min,
                                               .maximum = range_max }));

    /*
     * Return immediately to the caller, fire-and-forget.
     */
    if ((status == FWK_SUCCESS) || (status == FWK_PENDING)) {
        return_values.status = (int32_t)SCMI_SUCCESS;
    } else {
        return_values.status = (int32_t)SCMI_OUT_OF_RANGE;
    }

exit:
    respond_status = scmi_perf_ctx->scmi_api->respond(
        service_id,
        &return_values,
        (return_values.status == SCMI_SUCCESS) ? sizeof(return_values) :
                                                 sizeof(return_values.status));
    if (respond_status != FWK_SUCCESS) {
        FWK_LOG_DEBUG("[SCMI-PERF] %s @%d", __func__, __LINE__);
    }

    return status;
}

static int scmi_perf_limits_get_handler(
    fwk_id_t service_id,
    const uint32_t *payload)
{
    fwk_id_t domain_id;
    const struct scmi_perf_limits_get_a2p *parameters;
    struct scmi_perf_limits_get_p2a return_values;
    struct scmi_perf_domain_ctx *domain_ctx;
    unsigned int agent_id;
    int status;
    size_t value;

    parameters = (const struct scmi_perf_limits_get_a2p *)payload;
    if (parameters->domain_id >= perf_prot_ctx.scmi_perf_ctx->domain_count) {
        return_values.status = (int32_t)SCMI_NOT_FOUND;
        goto exit;
    }

    if (scmi_perf_domain_is_qos_only(parameters->domain_id)) {
        status = FWK_SUCCESS;
        return_values.status = (int32_t)SCMI_NOT_SUPPORTED;
        goto exit;
    }

    domain_id = get_dependency_id(parameters->domain_id);

    domain_ctx =
        &perf_prot_ctx.scmi_perf_ctx->domain_ctx_table[parameters->domain_id];

    status = perf_prot_ctx.scmi_perf_ctx->scmi_api->get_agent_id(
        service_id, &agent_id);
    if (status != FWK_SUCCESS) {
        return_values.status = (int32_t)SCMI_GENERIC_ERROR;
        goto exit;
    }

    if ((domain_ctx->level_indexing_enabled == true) &&
        (perf_prot_ctx.agent_version[agent_id] >=
         SCMI_PROTOCOL_VERSION_PERF_V4)) {
        status = perf_prot_ctx.scmi_perf_ctx->dvfs_api->get_level_id(
            domain_id, domain_ctx->level_limits.minimum, &value);
        if (status != FWK_SUCCESS) {
            return_values.status = (int32_t)SCMI_HARDWARE_ERROR;
            goto exit;
        }
        return_values.range_min = value;

        status = perf_prot_ctx.scmi_perf_ctx->dvfs_api->get_level_id(
            domain_id, domain_ctx->level_limits.maximum, &value);
        if (status != FWK_SUCCESS) {
            return_values.status = (int32_t)SCMI_HARDWARE_ERROR;
            goto exit;
        }

        return_values.range_max = value;
    } else {
        return_values.range_min = domain_ctx->level_limits.minimum;
        return_values.range_max = domain_ctx->level_limits.maximum;
    }

    return_values.status = (int32_t)SCMI_SUCCESS;

exit:
    return perf_prot_ctx.scmi_perf_ctx->scmi_api->respond(
        service_id,
        &return_values,
        (return_values.status == SCMI_SUCCESS) ? sizeof(return_values) :
                                                 sizeof(return_values.status));
}

static int scmi_perf_level_set_handler(
    fwk_id_t service_id,
    const uint32_t *payload)
{
    int status, respond_status;
    unsigned int agent_id;
    const struct scmi_perf_level_set_a2p *parameters;
    fwk_id_t domain_id;
    struct scmi_perf_level_set_p2a return_values = {
        .status = (int32_t)SCMI_GENERIC_ERROR,
    };
    uint32_t perf_level;
    struct mod_dvfs_opp opp;
    struct scmi_perf_domain_ctx *domain_ctx;
    enum mod_scmi_perf_policy_status policy_status;
    parameters = (const struct scmi_perf_level_set_a2p *)payload;
    struct mod_scmi_perf_ctx *scmi_perf_ctx = perf_prot_ctx.scmi_perf_ctx;

    if (parameters->domain_id >= scmi_perf_ctx->domain_count) {
        status = FWK_SUCCESS;
        return_values.status = (int32_t)SCMI_NOT_FOUND;

        goto exit;
    }

    if (scmi_perf_domain_is_qos_only(parameters->domain_id)) {
        status = FWK_SUCCESS;
        return_values.status = (int32_t)SCMI_NOT_SUPPORTED;
        goto exit;
    }

    status = scmi_perf_ctx->scmi_api->get_agent_id(service_id, &agent_id);
    if (status != FWK_SUCCESS) {
        goto exit;
    }

    /*
     * Note that the policy handler may change the performance level
     */
    domain_id = get_dependency_id(parameters->domain_id);
    perf_level = parameters->performance_level;
    domain_ctx = &scmi_perf_ctx->domain_ctx_table[parameters->domain_id];

    if ((domain_ctx->level_indexing_enabled == true) &&
        (perf_prot_ctx.agent_version[agent_id] >=
         SCMI_PROTOCOL_VERSION_PERF_V4)) {
        status =
            scmi_perf_ctx->dvfs_api->get_nth_opp(domain_id, perf_level, &opp);
        if (status != FWK_SUCCESS) {
            return_values.status = (int32_t)SCMI_OUT_OF_RANGE;
            goto exit;
        }

        perf_level = opp.level;
    }

    status = scmi_perf_level_set_policy(
        &policy_status, &perf_level, agent_id, domain_id);

    if (status != FWK_SUCCESS) {
        return_values.status = (int32_t)SCMI_GENERIC_ERROR;
        goto exit;
    }
    if (policy_status == MOD_SCMI_PERF_SKIP_MESSAGE_HANDLER) {
        return_values.status = (int32_t)SCMI_SUCCESS;
        goto exit;
    }

    status =
        perf_prot_ctx.api_stub->perf_set_level(domain_id, agent_id, perf_level);

    /*
     * Return immediately to the caller, fire-and-forget.
     */
    if ((status == FWK_SUCCESS) || (status == FWK_PENDING)) {
        return_values.status = (int32_t)SCMI_SUCCESS;
    } else if (status == FWK_E_RANGE) {
        return_values.status = (int32_t)SCMI_OUT_OF_RANGE;
    } else if (status == FWK_E_BUSY) {
        return_values.status = (int32_t)SCMI_BUSY;
    } else if (status == FWK_E_ACCESS) {
        return_values.status = (int32_t)SCMI_DENIED;
    }

exit:
    respond_status = scmi_perf_ctx->scmi_api->respond(
        service_id,
        &return_values,
        (return_values.status == SCMI_SUCCESS) ? sizeof(return_values) :
                                                 sizeof(return_values.status));
    if (respond_status != FWK_SUCCESS) {
        FWK_LOG_DEBUG("[SCMI-PERF] %s @%d", __func__, __LINE__);
    }

    return status;
}

static int scmi_perf_level_get_handler(
    fwk_id_t service_id,
    const uint32_t *payload)
{
    int status, respond_status;
    const struct scmi_perf_level_get_a2p *parameters;
    struct scmi_perf_event_parameters *evt_params;
    struct scmi_perf_level_get_p2a return_values;
    struct mod_scmi_perf_ctx *scmi_perf_ctx = perf_prot_ctx.scmi_perf_ctx;

    parameters = (const struct scmi_perf_level_get_a2p *)payload;
    if (parameters->domain_id >= scmi_perf_ctx->domain_count) {
        status = FWK_SUCCESS;
        return_values.status = (int32_t)SCMI_NOT_FOUND;

        goto exit;
    }

    if (scmi_perf_domain_is_qos_only(parameters->domain_id)) {
        status = FWK_SUCCESS;
        return_values.status = (int32_t)SCMI_NOT_SUPPORTED;
        goto exit;
    }

    /* Check if there is already a request pending for this domain */
    if (!fwk_id_is_equal(
            perf_prot_ctx
                .perf_ops_table[fwk_id_get_element_idx(
                    get_dependency_id(parameters->domain_id))]
                .service_id,
            FWK_ID_NONE)) {
        return_values.status = (int32_t)SCMI_BUSY;
        status = FWK_SUCCESS;

        goto exit;
    }

    /* The get_level request is processed within the event being generated */
    struct fwk_event event = {
        .target_id = fwk_module_id_scmi_perf,
        .id = scmi_perf_get_level,
    };

    evt_params = (struct scmi_perf_event_parameters *)event.params;
    evt_params->domain_id = get_dependency_id(parameters->domain_id);
    evt_params->service_id = service_id;
    evt_params->scmi_domain_id = parameters->domain_id;

    status = fwk_put_event(&event);
    if (status != FWK_SUCCESS) {
        return_values.status = (int32_t)SCMI_GENERIC_ERROR;

        goto exit;
    }

    /* Store service identifier to indicate there is a pending request */
    perf_prot_ctx.perf_ops_table[fwk_id_get_element_idx(evt_params->domain_id)]
        .service_id = service_id;
    perf_prot_ctx.perf_ops_table[fwk_id_get_element_idx(evt_params->domain_id)]
        .scmi_domain_id = parameters->domain_id;

    return FWK_SUCCESS;

exit:
    respond_status = scmi_perf_ctx->scmi_api->respond(
        service_id,
        &return_values,
        (return_values.status == SCMI_SUCCESS) ? sizeof(return_values) :
                                                 sizeof(return_values.status));
    if (respond_status != FWK_SUCCESS) {
        FWK_LOG_DEBUG("[SCMI-PERF] %s @%d", __func__, __LINE__);
    }

    return status;
}

#ifdef BUILD_HAS_SCMI_NOTIFICATIONS
static int scmi_perf_limits_notify(fwk_id_t service_id, const uint32_t *payload)
{
    unsigned int agent_id;
    int status, respond_status;
    unsigned int id;
    const struct scmi_perf_notify_limits_a2p *parameters;
    struct scmi_perf_notify_limits_p2a return_values = {
        .status = (int32_t)SCMI_GENERIC_ERROR,
    };
    struct mod_scmi_perf_ctx *scmi_perf_ctx = perf_prot_ctx.scmi_perf_ctx;

    parameters = (const struct scmi_perf_notify_limits_a2p *)payload;
    id = parameters->domain_id;
    if (id >= scmi_perf_ctx->domain_count) {
        status = FWK_SUCCESS;
        return_values.status = (int32_t)SCMI_NOT_FOUND;

        goto exit;
    }

    if (scmi_perf_domain_is_qos_only(id)) {
        status = FWK_SUCCESS;
        return_values.status = (int32_t)SCMI_NOT_SUPPORTED;
        goto exit;
    }

    if ((parameters->notify_enable &
         ~SCMI_PERF_NOTIFY_LIMITS_NOTIFY_ENABLE_MASK) != 0x0) {
        status = FWK_SUCCESS;
        return_values.status = (int32_t)SCMI_INVALID_PARAMETERS;

        goto exit;
    }

    status = scmi_perf_ctx->scmi_api->get_agent_id(service_id, &agent_id);
    if (status != FWK_SUCCESS) {
        goto exit;
    }

    if (parameters->notify_enable) {
        status = perf_prot_ctx.scmi_notification_api
                     ->scmi_notification_add_subscriber(
                         MOD_SCMI_PROTOCOL_ID_PERF,
                         id,
                         MOD_SCMI_PERF_NOTIFY_LIMITS,
                         service_id);
    } else {
        status = perf_prot_ctx.scmi_notification_api
                     ->scmi_notification_remove_subscriber(
                         MOD_SCMI_PROTOCOL_ID_PERF,
                         agent_id,
                         id,
                         MOD_SCMI_PERF_NOTIFY_LIMITS);
    }
    if (status != FWK_SUCCESS) {
        goto exit;
    }

    return_values.status = (int32_t)SCMI_SUCCESS;

exit:
    respond_status = scmi_perf_ctx->scmi_api->respond(
        service_id,
        &return_values,
        (return_values.status == SCMI_SUCCESS) ? sizeof(return_values) :
                                                 sizeof(return_values.status));
    if (respond_status != FWK_SUCCESS) {
        FWK_LOG_DEBUG("[SCMI-PERF] %s @%d", __func__, __LINE__);
    }

    return status;
}

static int scmi_perf_level_notify(fwk_id_t service_id, const uint32_t *payload)
{
    unsigned int agent_id;
    int status, respond_status;
    unsigned int id;
    const struct scmi_perf_notify_level_a2p *parameters;
    struct scmi_perf_notify_level_p2a return_values = {
        .status = (int32_t)SCMI_GENERIC_ERROR,
    };
    struct mod_scmi_perf_ctx *scmi_perf_ctx = perf_prot_ctx.scmi_perf_ctx;

    parameters = (const struct scmi_perf_notify_level_a2p *)payload;
    id = parameters->domain_id;
    if (id >= scmi_perf_ctx->domain_count) {
        status = FWK_SUCCESS;
        return_values.status = (int32_t)SCMI_NOT_FOUND;

        goto exit;
    }

    if (scmi_perf_domain_is_qos_only(id)) {
        status = FWK_SUCCESS;
        return_values.status = (int32_t)SCMI_NOT_SUPPORTED;
        goto exit;
    }

    if ((parameters->notify_enable &
         ~SCMI_PERF_NOTIFY_LEVEL_NOTIFY_ENABLE_MASK) != 0x0) {
        status = FWK_SUCCESS;
        return_values.status = (int32_t)SCMI_INVALID_PARAMETERS;

        goto exit;
    }

    id = parameters->domain_id;

    status = scmi_perf_ctx->scmi_api->get_agent_id(service_id, &agent_id);
    if (status != FWK_SUCCESS) {
        goto exit;
    }

    if (parameters->notify_enable) {
        status = perf_prot_ctx.scmi_notification_api
                     ->scmi_notification_add_subscriber(
                         MOD_SCMI_PROTOCOL_ID_PERF,
                         id,
                         MOD_SCMI_PERF_NOTIFY_LEVEL,
                         service_id);
    } else {
        status = perf_prot_ctx.scmi_notification_api
                     ->scmi_notification_remove_subscriber(
                         MOD_SCMI_PROTOCOL_ID_PERF,
                         agent_id,
                         id,
                         MOD_SCMI_PERF_NOTIFY_LEVEL);
    }
    if (status != FWK_SUCCESS) {
        goto exit;
    }

    return_values.status = (int32_t)SCMI_SUCCESS;

exit:
    respond_status = scmi_perf_ctx->scmi_api->respond(
        service_id,
        &return_values,
        (return_values.status == SCMI_SUCCESS) ? sizeof(return_values) :
                                                 sizeof(return_values.status));
    if (respond_status != FWK_SUCCESS) {
        FWK_LOG_DEBUG("[SCMI-PERF] %s @%d", __func__, __LINE__);
    }

    return status;
}
#endif

static int scmi_perf_domain_name_get_handler(
    fwk_id_t service_id,
    const uint32_t *payload)
{
    fwk_id_t domain_id;
    unsigned int agent_id;
    const char *domain_name;
    int status;
    const struct scmi_perf_domain_name_a2p *parameters;
    struct scmi_perf_domain_name_p2a return_values = {
        .status = (int32_t)SCMI_GENERIC_ERROR,
        .flags = 0U,
    };

    parameters = (const struct scmi_perf_domain_name_a2p *)payload;
    if (parameters->domain_id >= perf_prot_ctx.scmi_perf_ctx->domain_count) {
        return_values.status = (int32_t)SCMI_NOT_FOUND;

        goto exit;
    }

    status = perf_prot_ctx.scmi_perf_ctx->scmi_api->get_agent_id(
        service_id, &agent_id);
    if (status != FWK_SUCCESS) {
        return_values.status = (int32_t)SCMI_GENERIC_ERROR;
        goto exit;
    }

    if (agent_id > MOD_SCMI_AGENT_ID_MAX) {
        return_values.status = (int32_t)SCMI_GENERIC_ERROR;
        goto exit;
    }

    if (perf_prot_ctx.agent_version[agent_id] < SCMI_PROTOCOL_VERSION_PERF_V3) {
        return_values.status = (int32_t)SCMI_NOT_SUPPORTED;
        goto exit;
    }

    if (scmi_perf_domain_is_qos_only(parameters->domain_id) &&
        (perf_prot_ctx.agent_version[agent_id] <
         SCMI_PROTOCOL_VERSION_PERF_V4_1)) {
        return_values.status = (int32_t)SCMI_NOT_FOUND;
        goto exit;
    }

    if (scmi_perf_domain_is_qos_only(parameters->domain_id)) {
#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
        const struct mod_scmi_perf_domain_config *domain_config =
            &(*perf_prot_ctx.scmi_perf_ctx->config
                   ->domains)[parameters->domain_id];

        domain_name = fwk_module_get_element_name(domain_config->qos_domain_id);
#else
        return_values.status = (int32_t)SCMI_NOT_SUPPORTED;
        goto exit;
#endif
    } else {
        domain_id = get_dependency_id(parameters->domain_id);
        domain_name = fwk_module_get_element_name(fwk_id_build_element_id(
            domain_id, fwk_id_get_element_idx(domain_id)));
    }

    return_values.status = (int32_t)SCMI_SUCCESS;

    fwk_str_strncpy(
        (char *)return_values.domain_name,
        domain_name,
        sizeof(return_values.domain_name) - 1);

exit:
    return perf_prot_ctx.scmi_perf_ctx->scmi_api->respond(
        service_id,
        &return_values,
        (return_values.status == SCMI_SUCCESS) ? sizeof(return_values) :
                                                 sizeof(return_values.status));
}

#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
static int scmi_perf_qos_get_agent_id(
    fwk_id_t service_id,
    unsigned int *agent_id)
{
    int status;
    struct mod_scmi_perf_ctx *scmi_perf_ctx = perf_prot_ctx.scmi_perf_ctx;

    status = scmi_perf_ctx->scmi_api->get_agent_id(service_id, agent_id);
    if (status != FWK_SUCCESS) {
        return SCMI_GENERIC_ERROR;
    }

    if (*agent_id > MOD_SCMI_AGENT_ID_MAX) {
        return SCMI_GENERIC_ERROR;
    }

    if (*agent_id != scmi_perf_ctx->config->qos_agent_id) {
        return SCMI_DENIED;
    }

    return SCMI_SUCCESS;
}

static int scmi_perf_qos_capability_subtypes_handler(
    fwk_id_t service_id,
    const uint32_t *payload)
{
    struct mod_scmi_perf_ctx *scmi_perf_ctx = perf_prot_ctx.scmi_perf_ctx;

    struct scmi_perf_qos_capability_subtypes_p2a return_values = {
        .status = (int32_t)SCMI_NOT_FOUND,
        .capability_subtypes = 0U,
    };

    const struct scmi_perf_qos_capability_subtypes_a2p *parameters;
    const struct mod_scmi_perf_domain_config *domain_config;
    unsigned int agent_id;
    int status;

    parameters = (const struct scmi_perf_qos_capability_subtypes_a2p *)payload;

    status = scmi_perf_qos_get_agent_id(service_id, &agent_id);
    if (status != SCMI_SUCCESS) {
        return_values.status = (int32_t)status;
        goto exit;
    }

    /* Validate the requested Performance domain identifier. */
    if (parameters->domain_id >= scmi_perf_ctx->domain_count) {
        goto exit;
    }

    /* The QoS capability command requires Performance protocol v4.1. */
    if (perf_prot_ctx.agent_version[agent_id] <
        SCMI_PROTOCOL_VERSION_PERF_V4_1) {
        return_values.status = (int32_t)SCMI_NOT_SUPPORTED;
        goto exit;
    }

    domain_config = &(*scmi_perf_ctx->config->domains)[parameters->domain_id];

    /* Verify that the Performance domain is associated with a QoS domain. */
    if (!fwk_id_is_type(domain_config->qos_domain_id, FWK_ID_TYPE_ELEMENT)) {
        return_values.status = (int32_t)SCMI_NOT_SUPPORTED;
        goto exit;
    }

    status = scmi_perf_ctx->qos_domain_discovery_api->get_capability_subtypes(
        domain_config->qos_domain_id,
        parameters->capability_type,
        &return_values.capability_subtypes);

    if (status == FWK_E_RANGE) {
        return_values.status = (int32_t)SCMI_INVALID_PARAMETERS;
        goto exit;
    }

    if (status == FWK_E_SUPPORT) {
        return_values.status = (int32_t)SCMI_NOT_FOUND;
        goto exit;
    }

    if (status != FWK_SUCCESS) {
        return_values.status = (int32_t)SCMI_GENERIC_ERROR;
        goto exit;
    }

    return_values.status = (int32_t)SCMI_SUCCESS;

exit:
    return scmi_perf_ctx->scmi_api->respond(
        service_id,
        &return_values,
        (return_values.status == SCMI_SUCCESS) ? sizeof(return_values) :
                                                 sizeof(return_values.status));
}

static int scmi_perf_qos_attributes_handler(
    fwk_id_t service_id,
    const uint32_t *payload)
{
    struct mod_scmi_perf_ctx *scmi_perf_ctx = perf_prot_ctx.scmi_perf_ctx;
    struct scmi_perf_qos_attributes_p2a return_values = {
        .status = (int32_t)SCMI_GENERIC_ERROR,
    };
    size_t response_size = sizeof(return_values.status);

    const struct scmi_perf_qos_attributes_a2p *parameters;
    const struct mod_scmi_perf_domain_config *domain_config;
    struct mod_qos_domain_capability capability_config;
    unsigned int agent_id;
    uint32_t capability;
    int status;

    parameters = (const struct scmi_perf_qos_attributes_a2p *)payload;

    status = scmi_perf_qos_get_agent_id(service_id, &agent_id);
    if (status != SCMI_SUCCESS) {
        return_values.status = (int32_t)status;
        goto exit;
    }

    /* Validate the requested Performance domain identifier. */
    if (parameters->domain_id >= scmi_perf_ctx->domain_count) {
        return_values.status = (int32_t)SCMI_NOT_FOUND;
        goto exit;
    }

    /* PERFORMANCE_QOS_ATTRIBUTES requires Performance protocol v4.1. */
    if (perf_prot_ctx.agent_version[agent_id] <
        SCMI_PROTOCOL_VERSION_PERF_V4_1) {
        return_values.status = (int32_t)SCMI_NOT_SUPPORTED;
        goto exit;
    }

    capability = parameters->capability;

    domain_config = &(*scmi_perf_ctx->config->domains)[parameters->domain_id];

    /* Verify that the Performance domain is associated with a QoS domain. */
    if (!fwk_id_is_type(domain_config->qos_domain_id, FWK_ID_TYPE_ELEMENT)) {
        return_values.status = (int32_t)SCMI_NOT_SUPPORTED;
        goto exit;
    }

    /*
     * Look up the exact Type-range, Type, Subtype-range and Subtype
     * combination in the QoS-domain capability table.
     */
    status = scmi_perf_ctx->qos_domain_discovery_api->get_capability_attributes(
        domain_config->qos_domain_id, capability, &capability_config);

    if (status == FWK_E_RANGE) {
        return_values.status = (int32_t)SCMI_INVALID_PARAMETERS;
        goto exit;
    }

    /* The selector is valid but is not supported by this QoS domain. */
    if (status == FWK_E_SUPPORT) {
        return_values.status = (int32_t)SCMI_NOT_FOUND;
        goto exit;
    }

    /* Any other QoS-domain lookup failure is an internal error. */
    if (status != FWK_SUCCESS) {
        return_values.status = (int32_t)SCMI_GENERIC_ERROR;
        goto exit;
    }

    /*
     * The successful SCMI response includes the capability name, so reject
     * an incomplete QoS-domain configuration rather than dereferencing NULL.
     */
    if (capability_config.name == NULL) {
        return_values.status = (int32_t)SCMI_GENERIC_ERROR;
        goto exit;
    }

    return_values.qos_attribute_1 = capability_config.qos_attribute_1;

    /*
     * return_values was zero-initialized. Copying at most 15 characters
     * therefore leaves the final byte NUL and zero-pads shorter names.
     */
    fwk_str_strncpy(
        (char *)return_values.name,
        capability_config.name,
        sizeof(return_values.name) - 1U);

    return_values.status = (int32_t)SCMI_SUCCESS;
    response_size = sizeof(return_values);

exit:
    /*
     * Error responses contain only the status word. Return the complete
     * attributes structure only after a successful capability lookup.
     */
    return scmi_perf_ctx->scmi_api->respond(
        service_id, &return_values, response_size);
}

static int scmi_perf_qos_config_get_handler(
    fwk_id_t service_id,
    const uint32_t *payload)
{
    struct mod_scmi_perf_ctx *scmi_perf_ctx = perf_prot_ctx.scmi_perf_ctx;
    struct scmi_perf_qos_config_get_p2a return_values = {
        .status = (int32_t)SCMI_GENERIC_ERROR,
    };
    size_t response_size = sizeof(return_values.status);

    const struct scmi_perf_qos_config_get_a2p *parameters;
    const struct mod_scmi_perf_domain_config *domain_config;
    unsigned int agent_id;
    uint32_t capability;
    int status;

    parameters = (const struct scmi_perf_qos_config_get_a2p *)payload;

    status = scmi_perf_qos_get_agent_id(service_id, &agent_id);
    if (status != SCMI_SUCCESS) {
        return_values.status = (int32_t)status;
        goto exit;
    }

    /* Validate the requested Performance domain identifier. */
    if (parameters->domain_id >= scmi_perf_ctx->domain_count) {
        return_values.status = (int32_t)SCMI_NOT_FOUND;
        goto exit;
    }

    /* PERFORMANCE_QOS_CONFIG_GET requires Performance protocol v4.1. */
    if (perf_prot_ctx.agent_version[agent_id] <
        SCMI_PROTOCOL_VERSION_PERF_V4_1) {
        return_values.status = (int32_t)SCMI_NOT_SUPPORTED;
        goto exit;
    }

    capability = parameters->capability;

    domain_config = &(*scmi_perf_ctx->config->domains)[parameters->domain_id];

    /* Verify that the Performance domain is associated with a QoS domain. */
    if (!fwk_id_is_type(domain_config->qos_domain_id, FWK_ID_TYPE_ELEMENT)) {
        return_values.status = (int32_t)SCMI_NOT_SUPPORTED;
        goto exit;
    }

    status = scmi_perf_ctx->qos_domain_configuration_api->get_config(
        domain_config->qos_domain_id,
        agent_id,
        capability,
        &return_values.qos_value);

    if (status == FWK_E_RANGE) {
        return_values.status = (int32_t)SCMI_INVALID_PARAMETERS;
        goto exit;
    }

    if (status == FWK_E_SUPPORT) {
        return_values.status = (int32_t)SCMI_NOT_FOUND;
        goto exit;
    }

    if (status != FWK_SUCCESS) {
        return_values.status = (int32_t)SCMI_GENERIC_ERROR;
        goto exit;
    }

    return_values.status = (int32_t)SCMI_SUCCESS;
    response_size = sizeof(return_values);

exit:
    return scmi_perf_ctx->scmi_api->respond(
        service_id, &return_values, response_size);
}

static int scmi_perf_qos_config_set_handler(
    fwk_id_t service_id,
    const uint32_t *payload)
{
    struct mod_scmi_perf_ctx *scmi_perf_ctx = perf_prot_ctx.scmi_perf_ctx;
    struct scmi_perf_qos_config_set_p2a return_values = {
        .status = (int32_t)SCMI_GENERIC_ERROR,
    };

    const struct scmi_perf_qos_config_set_a2p *parameters;
    const struct mod_scmi_perf_domain_config *domain_config;
    unsigned int agent_id;
    struct fwk_event event = {
        .target_id = fwk_module_id_scmi_perf,
        .id = FWK_ID_EVENT_INIT(
            FWK_MODULE_IDX_SCMI_PERF,
            SCMI_PERF_EVENT_IDX_QOS_CONFIG_SET_REQUEST),
    };
    struct scmi_perf_qos_config_set_event_params *event_params;
    fwk_id_t qos_domain_id = FWK_ID_NONE;
    bool asynchronous;
    int status;

    parameters = (const struct scmi_perf_qos_config_set_a2p *)payload;

    status = scmi_perf_qos_get_agent_id(service_id, &agent_id);
    if (status != SCMI_SUCCESS) {
        return_values.status = (int32_t)status;
        goto exit;
    }

    /* PERFORMANCE_QOS_CONFIG_SET requires Performance protocol v4.1. */
    if (perf_prot_ctx.agent_version[agent_id] <
        SCMI_PROTOCOL_VERSION_PERF_V4_1) {
        return_values.status = (int32_t)SCMI_NOT_SUPPORTED;
        goto exit;
    }

    asynchronous = (parameters->flags & SCMI_PERF_QOS_CONFIG_ASYNC_FLAG) != 0U;

    /* Platform reset ignores the input domain identifier. */
    if ((parameters->flags & SCMI_PERF_QOS_CONFIG_PLATFORM_RESET_FLAG) == 0U) {
        if (parameters->domain_id >= scmi_perf_ctx->domain_count) {
            return_values.status = (int32_t)SCMI_NOT_FOUND;
            goto exit;
        }

        domain_config =
            &(*scmi_perf_ctx->config->domains)[parameters->domain_id];
        qos_domain_id = domain_config->qos_domain_id;
        if (!fwk_id_is_type(qos_domain_id, FWK_ID_TYPE_ELEMENT)) {
            return_values.status = (int32_t)SCMI_NOT_SUPPORTED;
            goto exit;
        }
    }

    event_params = (struct scmi_perf_qos_config_set_event_params *)event.params;
    *event_params = (struct scmi_perf_qos_config_set_event_params){
        .domain_id = parameters->domain_id,
        .ignore_delayed_response =
            (parameters->flags &
             SCMI_PERF_QOS_CONFIG_IGNORE_DELAYED_RESP_FLAG) != 0U,
    };

    status = scmi_perf_ctx->qos_domain_configuration_api->set_config(
        qos_domain_id,
        agent_id,
        parameters->capability,
        parameters->qos_value,
        parameters->flags,
        asynchronous ? &event : NULL);

    if (status == FWK_E_BUSY) {
        return_values.status = (int32_t)SCMI_BUSY;
        goto exit;
    }

    if (status == FWK_E_SUPPORT) {
        return_values.status = (int32_t)SCMI_NOT_FOUND;
        goto exit;
    }

    if ((status == FWK_E_STATE) &&
        ((parameters->flags & SCMI_PERF_QOS_CONFIG_ASYNC_FLAG) != 0U)) {
        return_values.status = (int32_t)SCMI_NOT_SUPPORTED;
        goto exit;
    }

    if (status == FWK_E_RANGE) {
        return_values.status = (int32_t)SCMI_INVALID_PARAMETERS;
        goto exit;
    }

    if (status != FWK_SUCCESS) {
        return_values.status = (int32_t)SCMI_GENERIC_ERROR;
        goto exit;
    }

    return_values.status = (int32_t)SCMI_SUCCESS;
exit:
    return scmi_perf_ctx->scmi_api->respond(
        service_id, &return_values, sizeof(return_values));
}

static uint32_t scmi_perf_qos_config_completion_flags(
    enum mod_qos_domain_config_operation operation)
{
    switch (operation) {
    case MOD_QOS_DOMAIN_CONFIG_RESET_DOMAIN:
        return SCMI_PERF_QOS_CONFIG_DOMAIN_RESET_FLAG;
    case MOD_QOS_DOMAIN_CONFIG_RESET_SIBLING:
        return SCMI_PERF_QOS_CONFIG_SIBLING_RESET_FLAG;
    case MOD_QOS_DOMAIN_CONFIG_RESET_PLATFORM:
        return SCMI_PERF_QOS_CONFIG_PLATFORM_RESET_FLAG;
    default:
        return 0U;
    }
}

static int scmi_perf_qos_config_set_complete(
    fwk_id_t service_id,
    const struct scmi_perf_qos_config_set_event_params *event_params,
    int qos_status,
    const struct mod_qos_domain_config_result *result)
{
    int status;
    uint32_t completion_flags;
    struct scmi_perf_qos_config_complete_p2a {
        int32_t status;
        uint32_t domain_id;
        uint32_t capability;
        uint32_t flags;
        uint32_t qos_value;
    } return_values;

    completion_flags = scmi_perf_qos_config_completion_flags(result->operation);

    return_values = (struct scmi_perf_qos_config_complete_p2a){
        .status = (qos_status == FWK_SUCCESS) ? (int32_t)SCMI_SUCCESS :
            (qos_status == FWK_E_SUPPORT)     ? (int32_t)SCMI_NOT_FOUND :
            (qos_status == FWK_E_RANGE) ? (int32_t)SCMI_INVALID_PARAMETERS :
                                          (int32_t)SCMI_GENERIC_ERROR,
        .domain_id =
            (result->operation == MOD_QOS_DOMAIN_CONFIG_RESET_PLATFORM) ?
            UINT32_MAX :
            event_params->domain_id,
        .capability = result->capability,
        .flags = completion_flags,
        .qos_value = result->qos_value,
    };

    if (!event_params->ignore_delayed_response) {
        status = perf_prot_ctx.scmi_perf_ctx->scmi_api->delayed_response(
            service_id, &return_values, sizeof(return_values));
    } else {
        status = FWK_SUCCESS;
    }

    return status;
}
#endif

static int scmi_perf_negotiate_protocol_version_handler(
    fwk_id_t service_id,
    const uint32_t *payload)
{
    int status;
    unsigned int agent_id;
    const struct scmi_perf_negotiate_version_a2p *parameters;
    struct scmi_perf_negotiate_version_p2a return_values;

    parameters = (const struct scmi_perf_negotiate_version_a2p *)payload;

    status = perf_prot_ctx.scmi_perf_ctx->scmi_api->get_agent_id(
        service_id, &agent_id);
    if (status != FWK_SUCCESS) {
        return_values.status = (int32_t)SCMI_GENERIC_ERROR;
        goto exit;
    }

    if (agent_id > MOD_SCMI_AGENT_ID_MAX) {
        return_values.status = (int32_t)SCMI_GENERIC_ERROR;
        goto exit;
    }

    if (perf_prot_ctx.agent_version[agent_id] < SCMI_PROTOCOL_VERSION_PERF_V4) {
        return_values.status = (int32_t)SCMI_NOT_SUPPORTED;
        goto exit;
    }

    switch (parameters->version) {
    case SCMI_PROTOCOL_VERSION_PERF_V2:
    case SCMI_PROTOCOL_VERSION_PERF_V3:
    case SCMI_PROTOCOL_VERSION_PERF_V4:
    case SCMI_PROTOCOL_VERSION_PERF_V4_1:
        perf_prot_ctx.agent_version[agent_id] = parameters->version;
        return_values.status = (int32_t)SCMI_SUCCESS;
        break;

    default:
        return_values.status = (int32_t)SCMI_NOT_SUPPORTED;
        break;
    }

exit:
    return perf_prot_ctx.scmi_perf_ctx->scmi_api->respond(
        service_id, &return_values, sizeof(return_values));
}

#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS

/*
 * Note that the Fast Channel doorbell is not supported in this
 * implementation.
 */
static int scmi_perf_describe_fast_channels(
    fwk_id_t service_id,
    const uint32_t *payload)
{
    return perf_fch_describe_fast_channels(service_id, payload);
}
#endif

/*
 * SCMI Performance Policy Handlers
 */
FWK_WEAK int scmi_perf_limits_set_policy(
    enum mod_scmi_perf_policy_status *policy_status,
    uint32_t *range_min,
    uint32_t *range_max,
    unsigned int agent_id,
    fwk_id_t domain_id)
{
    *policy_status = MOD_SCMI_PERF_EXECUTE_MESSAGE_HANDLER;

    return FWK_SUCCESS;
}

FWK_WEAK int scmi_perf_level_set_policy(
    enum mod_scmi_perf_policy_status *policy_status,
    uint32_t *level,
    unsigned int agent_id,
    fwk_id_t domain_id)
{
    *policy_status = MOD_SCMI_PERF_EXECUTE_MESSAGE_HANDLER;

    return FWK_SUCCESS;
}

/*
 * SCMI module -> SCMI performance module interface
 */

static int scmi_perf_get_scmi_protocol_id(
    fwk_id_t protocol_id,
    uint8_t *scmi_protocol_id)
{
    *scmi_protocol_id = (uint8_t)MOD_SCMI_PROTOCOL_ID_PERF;

    return FWK_SUCCESS;
}

static int scmi_perf_message_handler(
    fwk_id_t protocol_id,
    fwk_id_t service_id,
    const uint32_t *payload,
    size_t payload_size,
    unsigned int message_id)
{
    int validation_result;

    static_assert(
        FWK_ARRAY_SIZE(handler_table) == FWK_ARRAY_SIZE(payload_size_table),
        "[SCMI] Performance management protocol table sizes not consistent");

    validation_result =
        perf_prot_ctx.scmi_perf_ctx->scmi_api->scmi_message_validation(
            MOD_SCMI_PROTOCOL_ID_PERF,
            service_id,
            payload,
            payload_size,
            message_id,
            payload_size_table,
            (unsigned int)MOD_SCMI_PERF_COMMAND_COUNT,
            handler_table);

#ifdef BUILD_HAS_MOD_RESOURCE_PERMS
    if ((message_id >= MOD_SCMI_MESSAGE_ID_ATTRIBUTE) &&
        (message_id != MOD_SCMI_NEGOTIATE_PROTOCOL_VERSION) &&
        (validation_result == SCMI_SUCCESS)) {
        int status =
            scmi_perf_permissions_handler(service_id, payload, message_id);
        if (status != FWK_SUCCESS) {
            if (status == FWK_E_PARAM) {
                validation_result = (int32_t)SCMI_NOT_FOUND;
            } else {
                validation_result = (int32_t)SCMI_DENIED;
            }
        }
    }
#endif
    if (validation_result == SCMI_SUCCESS) {
        return handler_table[message_id](service_id, payload);
    } else {
        return perf_prot_ctx.scmi_perf_ctx->scmi_api->respond(
            service_id, &validation_result, sizeof(validation_result));
    }
}

static struct mod_scmi_to_protocol_api scmi_perf_mod_scmi_to_protocol_api = {
    .get_scmi_protocol_id = scmi_perf_get_scmi_protocol_id,
    .message_handler = scmi_perf_message_handler
};

/*
 * Static helpers for responding to SCMI.
 */
static void scmi_perf_respond(void *return_values, fwk_id_t domain_id, int size)
{
    struct mod_scmi_perf_ctx *scmi_perf_ctx = perf_prot_ctx.scmi_perf_ctx;
    int idx = (int)fwk_id_get_element_idx(domain_id);
    fwk_id_t service_id;
    int respond_status;

    /*
     * The service identifier used for the response is retrieved from the
     * domain operations table.
     */
    service_id = perf_prot_ctx.perf_ops_table[idx].service_id;

    respond_status =
        scmi_perf_ctx->scmi_api->respond(service_id, return_values, size);
    if (respond_status != FWK_SUCCESS) {
        FWK_LOG_DEBUG("[SCMI-PERF] %s @%d", __func__, __LINE__);
    }

    /*
     * Set the service identifier to 'none' to indicate the domain is
     * available again.
     */
    perf_prot_ctx.perf_ops_table[idx].service_id = FWK_ID_NONE;
    perf_prot_ctx.perf_ops_table[idx].scmi_domain_id = 0U;
}

#ifdef BUILD_HAS_SCMI_NOTIFICATIONS
#    ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
static int perf_prot_ops_send_qos_notification(
    const struct scmi_perf_level_changed *payload)
{
    const struct mod_scmi_perf_ctx *ctx = perf_prot_ctx.scmi_perf_ctx;

    return perf_prot_ctx.scmi_notification_api
        ->scmi_notification_notify_agent_with_status(
            MOD_SCMI_PROTOCOL_ID_PERF,
            MOD_SCMI_PERF_NOTIFY_LEVEL,
            payload->domain_id,
            ctx->config->qos_agent_id,
            SCMI_PERF_LEVEL_CHANGED,
            payload,
            sizeof(*payload));
}

static void perf_prot_ops_enqueue_qos_notification(
    const struct scmi_perf_level_changed *payload)
{
    struct scmi_perf_qos_notification_queue *queue =
        &perf_prot_ctx.qos_notification_queue;

    if (!fwk_expect(queue->count < queue->depth)) {
        FWK_LOG_ERR("[SCMI-PERF] QoS notification FIFO overflow");
        fwk_unexpected();
        return;
    }

    queue->entries[queue->tail] = *payload;
    queue->tail = (queue->tail + 1U) % queue->depth;
    queue->count++;
}

bool perf_prot_ops_qos_notification_pending(void)
{
    return perf_prot_ctx.qos_notification_queue.count != 0U;
}

void perf_prot_ops_retry_qos_notification(void)
{
    int status;
    struct scmi_perf_qos_notification_queue *queue =
        &perf_prot_ctx.qos_notification_queue;

    if (queue->count == 0U) {
        return;
    }

    status = perf_prot_ops_send_qos_notification(&queue->entries[queue->head]);
    if (status == FWK_SUCCESS) {
        queue->head = (queue->head + 1U) % queue->depth;
        queue->count--;
        if (queue->count != 0U) {
            status = perf_schedule_qos_notification_retry();
        }
    } else if (status == FWK_E_BUSY) {
        status = perf_schedule_qos_notification_retry();
    } else {
        FWK_LOG_ERR(
            "[SCMI-PERF] QoS notification retry failed: %s",
            fwk_status_str(status));
        return;
    }

    if (status != FWK_SUCCESS) {
        FWK_LOG_ERR(
            "[SCMI-PERF] Failed to schedule QoS notification retry: %s",
            fwk_status_str(status));
    }
}

static void perf_prot_ops_notify_qos_level(
    unsigned int domain_idx,
    uint32_t level,
    uint32_t cookie)
{
    int status;
    struct scmi_perf_level_changed payload;
    struct scmi_perf_domain_ctx *domain_ctx;
    fwk_id_t domain_id;
    size_t level_id;
    unsigned int agent_id = perf_prot_ctx.scmi_perf_ctx->config->qos_agent_id;

    payload = (struct scmi_perf_level_changed){
        .agent_id = cookie,
        .domain_id = (uint32_t)domain_idx,
        .performance_level = level,
    };

    domain_ctx = &perf_prot_ctx.scmi_perf_ctx->domain_ctx_table[domain_idx];
    if ((perf_prot_ctx.agent_version[agent_id] >=
         SCMI_PROTOCOL_VERSION_PERF_V4) &&
        domain_ctx->level_indexing_enabled) {
        domain_id = get_dependency_id(domain_idx);
        status = perf_prot_ctx.scmi_perf_ctx->dvfs_api->get_level_id(
            domain_id, level, &level_id);
        if (status != FWK_SUCCESS) {
            FWK_LOG_ERR("[SCMI-PERF] Failed to build QoS notification");
            return;
        }
        payload.performance_level = (uint32_t)level_id;
    }

    if (perf_prot_ops_qos_notification_pending()) {
        perf_prot_ops_enqueue_qos_notification(&payload);
        status = perf_schedule_qos_notification_retry();
        if (status != FWK_SUCCESS) {
            FWK_LOG_ERR(
                "[SCMI-PERF] Failed to schedule QoS notification retry: %s",
                fwk_status_str(status));
        }
        return;
    }

    status = perf_prot_ops_send_qos_notification(&payload);
    if (status == FWK_E_BUSY) {
        perf_prot_ops_enqueue_qos_notification(&payload);
        status = perf_schedule_qos_notification_retry();
        if (status != FWK_SUCCESS) {
            FWK_LOG_ERR(
                "[SCMI-PERF] Failed to schedule QoS notification retry: %s",
                fwk_status_str(status));
        }
    } else if (status != FWK_SUCCESS) {
        FWK_LOG_ERR(
            "[SCMI-PERF] QoS notification failed: %s", fwk_status_str(status));
    }
}
#    endif

void perf_prot_ops_notify_level(
    unsigned int domain_idx,
    uint32_t level,
    uint32_t cookie,
    bool qos_induced)
{
    int status;
    struct scmi_perf_level_changed level_changed[MOD_SCMI_AGENT_ID_MAX + 1];
    unsigned int agent_count;
    struct scmi_perf_domain_ctx *domain_ctx;
    fwk_id_t domain_id;
    size_t level_id;
    unsigned int i;

#    ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
    if (qos_induced) {
        perf_prot_ops_notify_qos_level(domain_idx, level, cookie);
        return;
    }
#    else
    (void)qos_induced;
#    endif

    status =
        perf_prot_ctx.scmi_perf_ctx->scmi_api->get_agent_count(&agent_count);
    if (status != FWK_SUCCESS) {
        return;
    }
    if (agent_count > FWK_ARRAY_SIZE(level_changed)) {
        FWK_LOG_DEBUG("[SCMI-PERF] %s @%d", __func__, __LINE__);
        return;
    }

    domain_ctx = &perf_prot_ctx.scmi_perf_ctx->domain_ctx_table[domain_idx];
    domain_id = get_dependency_id(domain_idx);

    for (i = 1; i < agent_count; i++) {
        level_changed[i].agent_id = cookie;
        level_changed[i].domain_id = (uint32_t)domain_idx;
        level_changed[i].performance_level = level;

        if ((perf_prot_ctx.agent_version[i] >= SCMI_PROTOCOL_VERSION_PERF_V4) &&
            (domain_ctx->level_indexing_enabled == true)) {
            status = perf_prot_ctx.scmi_perf_ctx->dvfs_api->get_level_id(
                domain_id, level, &level_id);
            if (status == FWK_SUCCESS) {
                level_changed[i].performance_level = (uint32_t)level_id;
            } else {
                FWK_LOG_DEBUG("[SCMI-PERF] %s @%d", __func__, __LINE__);
            }
        }
    }

    status = perf_prot_ctx.scmi_notification_api
                 ->scmi_notification_notify_per_agent_payload(
                     MOD_SCMI_PROTOCOL_ID_PERF,
                     MOD_SCMI_PERF_NOTIFY_LEVEL,
                     domain_idx,
                     SCMI_PERF_LEVEL_CHANGED,
                     level_changed,
                     agent_count,
                     sizeof(level_changed[0]));
    if (status != FWK_SUCCESS) {
        FWK_LOG_DEBUG("[SCMI-PERF] %s @%d", __func__, __LINE__);
    }
}

void perf_prot_ops_notify_limits(
    unsigned int domain_idx,
    uint32_t range_min,
    uint32_t range_max)
{
    struct scmi_perf_limits_changed limits_changed[MOD_SCMI_AGENT_ID_MAX + 1];
    int status;
    unsigned int agent_count;
    struct scmi_perf_domain_ctx *domain_ctx;
    fwk_id_t domain_id;
    size_t level_id;
    unsigned int i;

    status =
        perf_prot_ctx.scmi_perf_ctx->scmi_api->get_agent_count(&agent_count);
    if (status != FWK_SUCCESS) {
        return;
    }
    if (agent_count > FWK_ARRAY_SIZE(limits_changed)) {
        FWK_LOG_DEBUG("[SCMI-PERF] %s @%d", __func__, __LINE__);
        return;
    }

    domain_ctx = &perf_prot_ctx.scmi_perf_ctx->domain_ctx_table[domain_idx];
    domain_id = get_dependency_id(domain_idx);

    for (i = 1; i < agent_count; i++) {
        limits_changed[i].agent_id = 0U;
        limits_changed[i].domain_id = (uint32_t)domain_idx;
        limits_changed[i].range_min = range_min;
        limits_changed[i].range_max = range_max;

        if ((perf_prot_ctx.agent_version[i] >= SCMI_PROTOCOL_VERSION_PERF_V4) &&
            (domain_ctx->level_indexing_enabled == true)) {
            status = perf_prot_ctx.scmi_perf_ctx->dvfs_api->get_level_id(
                domain_id, range_min, &level_id);
            if (status == FWK_SUCCESS) {
                limits_changed[i].range_min = (uint32_t)level_id;
            } else {
                FWK_LOG_DEBUG("[SCMI-PERF] %s @%d", __func__, __LINE__);
            }

            status = perf_prot_ctx.scmi_perf_ctx->dvfs_api->get_level_id(
                domain_id, range_max, &level_id);
            if (status == FWK_SUCCESS) {
                limits_changed[i].range_max = (uint32_t)level_id;
            } else {
                FWK_LOG_DEBUG("[SCMI-PERF] %s @%d", __func__, __LINE__);
            }
        }
    }

    status = perf_prot_ctx.scmi_notification_api
                 ->scmi_notification_notify_per_agent_payload(
                     MOD_SCMI_PROTOCOL_ID_PERF,
                     MOD_SCMI_PERF_NOTIFY_LIMITS,
                     domain_idx,
                     SCMI_PERF_LIMITS_CHANGED,
                     limits_changed,
                     agent_count,
                     sizeof(limits_changed[0]));
    if (status != FWK_SUCCESS) {
        FWK_LOG_DEBUG("[SCMI-PERF] %s @%d", __func__, __LINE__);
    }
}
#endif

#ifdef BUILD_HAS_MOD_STATISTICS
void perf_prot_ops_update_stats(fwk_id_t domain_id, uint32_t level)
{
    int idx = (int)fwk_id_get_element_idx(domain_id);
    size_t level_id;
    int status;

    status = perf_prot_ctx.scmi_perf_ctx->dvfs_api->get_level_id(
        domain_id, level, &level_id);
    if (status == FWK_SUCCESS) {
        status = perf_prot_ctx.stats_api->update_domain(
            fwk_module_id_scmi_perf,
            FWK_ID_ELEMENT(FWK_MODULE_IDX_SCMI_PERF, idx),
            level_id);
        if (status != FWK_SUCCESS) {
            FWK_LOG_DEBUG("[SCMI-PERF] %s @%d", __func__, __LINE__);
        }
    } else {
        FWK_LOG_DEBUG("[SCMI-PERF] %s @%d", __func__, __LINE__);
    }
}
#endif

#ifdef BUILD_HAS_SCMI_NOTIFICATIONS
static int scmi_init_notifications(int domains)
{
    int status;

    status = perf_prot_ctx.scmi_perf_ctx->scmi_api->get_agent_count(
        &perf_prot_ctx.agent_count);
    if (status != FWK_SUCCESS) {
        return status;
    }

    fwk_assert(perf_prot_ctx.agent_count != 0u);

    status = perf_prot_ctx.scmi_notification_api->scmi_notification_init(
        MOD_SCMI_PROTOCOL_ID_PERF,
        perf_prot_ctx.agent_count,
        domains,
        MOD_SCMI_PERF_NOTIFICATION_COUNT);

    return status;
}
#endif

#ifdef BUILD_HAS_MOD_STATISTICS
static int scmi_perf_stats_start(void)
{
    const struct mod_scmi_perf_domain_config *domain;
    int status = FWK_SUCCESS;
    int stats_domains = 0;
    unsigned int i;

    struct mod_scmi_perf_ctx *scmi_perf_ctx = perf_prot_ctx.scmi_perf_ctx;

    if (!scmi_perf_ctx->config->stats_enabled) {
        return FWK_E_SUPPORT;
    }

    /* Count how many domains have statistics */
    for (i = 0; i < scmi_perf_ctx->domain_count; i++) {
        domain = &(*scmi_perf_ctx->config->domains)[i];
        if (domain->stats_collected) {
            stats_domains++;
        }
    }

    status = perf_prot_ctx.stats_api->init_stats(
        fwk_module_id_scmi_perf, scmi_perf_ctx->domain_count, stats_domains);

    if (status != FWK_SUCCESS) {
        return status;
    }

    for (i = 0; i < scmi_perf_ctx->domain_count; i++) {
        domain = &(*scmi_perf_ctx->config->domains)[i];
        /* Add this domain to track statistics when needed */
        if (domain->stats_collected) {
            fwk_id_t domain_id;
            size_t opp_count;

            domain_id = get_dependency_id(i);
            status =
                scmi_perf_ctx->dvfs_api->get_opp_count(domain_id, &opp_count);

            if (status != FWK_SUCCESS) {
                return status;
            }

            status = perf_prot_ctx.stats_api->add_domain(
                fwk_module_id_scmi_perf,
                FWK_ID_ELEMENT(FWK_MODULE_IDX_SCMI_PERF, i),
                (int)opp_count);

            if (status != FWK_SUCCESS) {
                return status;
            }
        }
    }

    return perf_prot_ctx.stats_api->start_stats(fwk_module_id_scmi_perf);
}
#endif

int perf_prot_ops_init(
    fwk_id_t module_id,
    unsigned int element_count,
    const void *data,
    struct mod_scmi_perf_ctx *mod_ctx,
    struct mod_scmi_perf_private_api_perf_stub *api)
{
    uint32_t i;

    perf_prot_ctx.scmi_perf_ctx = mod_ctx;
    perf_prot_ctx.api_stub = api;

#if defined(BUILD_HAS_SCMI_NOTIFICATIONS) && \
    defined(BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN)
    perf_prot_ctx.qos_notification_queue.depth =
        mod_ctx->config->perf_doms_count;
    if (perf_prot_ctx.qos_notification_queue.depth == 0U) {
        return FWK_E_PARAM;
    }
    perf_prot_ctx.qos_notification_queue.entries = fwk_mm_calloc(
        perf_prot_ctx.qos_notification_queue.depth,
        sizeof(perf_prot_ctx.qos_notification_queue.entries[0]));
#endif

    perf_prot_ctx.perf_ops_table = fwk_mm_calloc(
        perf_prot_ctx.scmi_perf_ctx->config->perf_doms_count,
        sizeof(struct perf_operations));

    /* Initialize table */
    for (i = 0; i < perf_prot_ctx.scmi_perf_ctx->domain_count; i++) {
        perf_prot_ctx.perf_ops_table[i].service_id = FWK_ID_NONE;
        perf_prot_ctx.perf_ops_table[i].scmi_domain_id = 0U;
    }

    for (i = 0; i < FWK_ARRAY_SIZE(perf_prot_ctx.agent_version); i++) {
        perf_prot_ctx.agent_version[i] = SCMI_PROTOCOL_VERSION_PERF_V4_1;
    }

    return FWK_SUCCESS;
}

int perf_prot_ops_bind(fwk_id_t id, unsigned int round)
{
    int status = FWK_SUCCESS;

#ifdef BUILD_HAS_MOD_RESOURCE_PERMS
    status = fwk_module_bind(
        FWK_ID_MODULE(FWK_MODULE_IDX_RESOURCE_PERMS),
        FWK_ID_API(FWK_MODULE_IDX_RESOURCE_PERMS, MOD_RES_PERM_RESOURCE_PERMS),
        &perf_prot_ctx.res_perms_api);
    if (status != FWK_SUCCESS) {
        return status;
    }
#endif

#ifdef BUILD_HAS_SCMI_NOTIFICATIONS
    status = fwk_module_bind(
        FWK_ID_MODULE(FWK_MODULE_IDX_SCMI),
        FWK_ID_API(FWK_MODULE_IDX_SCMI, MOD_SCMI_API_IDX_NOTIFICATION),
        &perf_prot_ctx.scmi_notification_api);
    if (status != FWK_SUCCESS) {
        return status;
    }
#endif

#ifdef BUILD_HAS_MOD_STATISTICS
    if (perf_prot_ctx.scmi_perf_ctx->config->stats_enabled) {
        status = fwk_module_bind(
            FWK_ID_MODULE(FWK_MODULE_IDX_STATISTICS),
            FWK_ID_API(FWK_MODULE_IDX_STATISTICS, MOD_STATS_API_IDX_STATS),
            &perf_prot_ctx.stats_api);
        if (status != FWK_SUCCESS) {
            return FWK_E_PANIC;
        }
    }
#endif

    return status;
}

int perf_prot_ops_start(fwk_id_t id)
{
    int status = FWK_SUCCESS;

#ifdef BUILD_HAS_SCMI_NOTIFICATIONS
    status = perf_prot_ctx.scmi_perf_ctx->scmi_api->get_agent_count(
        &perf_prot_ctx.agent_count);
    if (status != FWK_SUCCESS) {
        return status;
    }

    status =
        scmi_init_notifications((int)perf_prot_ctx.scmi_perf_ctx->domain_count);
    if (status != FWK_SUCCESS) {
        return status;
    }
#endif

#ifdef BUILD_HAS_MOD_STATISTICS
    status = scmi_perf_stats_start();
    if (status != FWK_SUCCESS) {
        return status;
    }
#endif

    return status;
}

void perf_prot_ops_process_bind_request(
    fwk_id_t source_id,
    fwk_id_t target_id,
    fwk_id_t api_id,
    const void **prot_bind_request_api)
{
    *prot_bind_request_api = &scmi_perf_mod_scmi_to_protocol_api;
}

/*
 * Handle a request for get_level/limits.
 */
static int process_request_event(const struct fwk_event *event)
{
    int status;
    struct scmi_perf_event_parameters *params;
    struct scmi_perf_level_get_p2a return_values_level;
    struct scmi_perf_domain_ctx *domain_ctx;
    struct mod_dvfs_opp opp;
    size_t ret_level;
    unsigned int agent_id;

#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
    if (fwk_id_get_event_idx(event->id) ==
        SCMI_PERF_EVENT_IDX_QOS_CONFIG_SET_REQUEST) {
        struct mod_qos_domain_config_result result;
        const struct scmi_perf_qos_config_set_event_params *event_params =
            (const struct scmi_perf_qos_config_set_event_params *)event->params;

        status = perf_prot_ctx.scmi_perf_ctx->qos_domain_configuration_api
                     ->execute_config(&result);
        if (status == FWK_E_PARAM) {
            return status;
        }

        return scmi_perf_qos_config_set_complete(
            event->source_id, event_params, status, &result);
    }
#endif

    /* request event to DVFS HAL */
    if (fwk_id_is_equal(event->id, scmi_perf_get_level)) {
        params = (struct scmi_perf_event_parameters *)event->params;

        status = perf_prot_ctx.scmi_perf_ctx->dvfs_api->get_current_opp(
            params->domain_id, &opp);

        if (status == FWK_SUCCESS) {
            domain_ctx = &perf_prot_ctx.scmi_perf_ctx
                              ->domain_ctx_table[params->scmi_domain_id];

            status = perf_prot_ctx.scmi_perf_ctx->scmi_api->get_agent_id(
                params->service_id, &agent_id);
            if (status != FWK_SUCCESS) {
                return FWK_E_PARAM;
            }

            if ((domain_ctx->level_indexing_enabled == true) &&
                (perf_prot_ctx.agent_version[agent_id] >=
                 SCMI_PROTOCOL_VERSION_PERF_V4)) {
                status = perf_prot_ctx.scmi_perf_ctx->dvfs_api->get_level_id(
                    params->domain_id, opp.level, &ret_level);
                if (status != FWK_SUCCESS) {
                    return_values_level = (struct scmi_perf_level_get_p2a){
                        .status = SCMI_HARDWARE_ERROR,
                    };

                    scmi_perf_respond(
                        &return_values_level,
                        params->domain_id,
                        (int)sizeof(return_values_level.status));

                    return status;
                }
            } else {
                ret_level = opp.level;
            }

            /* DVFS value is ready */
            return_values_level = (struct scmi_perf_level_get_p2a){
                .status = SCMI_SUCCESS,
                .performance_level = (uint32_t)ret_level,
            };

            scmi_perf_respond(
                &return_values_level,
                params->domain_id,
                (int)sizeof(return_values_level));

            return status;
        } else if (status == FWK_PENDING) {
            /* DVFS value will be provided through a response event */
            return FWK_SUCCESS;
        } else {
            return_values_level = (struct scmi_perf_level_get_p2a){
                .status = SCMI_HARDWARE_ERROR,
            };

            scmi_perf_respond(
                &return_values_level,
                params->domain_id,
                (int)sizeof(return_values_level.status));

            return FWK_E_DEVICE;
        }
    }

    return FWK_E_PARAM;
}

/*
 * Handle a response event from the HAL which indicates that the
 * requested operation has completed.
 */
static int process_response_event(const struct fwk_event *event)
{
    int status;
    fwk_id_t service_id;
    struct mod_dvfs_params_response *params_level;
    struct scmi_perf_level_get_p2a return_values_level;
    unsigned int dvfs_idx;
    unsigned int agent_id;
    uint32_t scmi_domain_id;
    struct scmi_perf_domain_ctx *domain_ctx;
    size_t perf_level;

    if (fwk_id_is_equal(event->id, mod_dvfs_event_id_get_opp)) {
        dvfs_idx = fwk_id_get_element_idx(event->source_id);
        scmi_domain_id = perf_prot_ctx.perf_ops_table[dvfs_idx].scmi_domain_id;
        service_id = perf_prot_ctx.perf_ops_table[dvfs_idx].service_id;
        domain_ctx =
            &perf_prot_ctx.scmi_perf_ctx->domain_ctx_table[scmi_domain_id];

        params_level = (struct mod_dvfs_params_response *)event->params;
        perf_level = params_level->performance_level;

        if (params_level->status == SCMI_SUCCESS) {
            status = perf_prot_ctx.scmi_perf_ctx->scmi_api->get_agent_id(
                service_id, &agent_id);
            if (status != FWK_SUCCESS) {
                return_values_level = (struct scmi_perf_level_get_p2a){
                    .status = SCMI_HARDWARE_ERROR,
                };

                scmi_perf_respond(
                    &return_values_level,
                    event->source_id,
                    (int)sizeof(return_values_level.status));

                return status;
            }

            if ((domain_ctx->level_indexing_enabled == true) &&
                (perf_prot_ctx.agent_version[agent_id] >=
                 SCMI_PROTOCOL_VERSION_PERF_V4)) {
                status = perf_prot_ctx.scmi_perf_ctx->dvfs_api->get_level_id(
                    event->source_id,
                    params_level->performance_level,
                    &perf_level);
                if (status != FWK_SUCCESS) {
                    return_values_level = (struct scmi_perf_level_get_p2a){
                        .status = SCMI_HARDWARE_ERROR,
                    };

                    scmi_perf_respond(
                        &return_values_level,
                        event->source_id,
                        (int)sizeof(return_values_level.status));

                    return status;
                }
            }
        }

        return_values_level = (struct scmi_perf_level_get_p2a){
            .status = params_level->status,
            .performance_level = (uint32_t)perf_level,
        };

        scmi_perf_respond(
            &return_values_level,
            event->source_id,
            (return_values_level.status == SCMI_SUCCESS) ?
                (int)sizeof(return_values_level) :
                (int)sizeof(return_values_level.status));
    }

    return FWK_SUCCESS;
}

int perf_prot_ops_process_events(
    const struct fwk_event *event,
    struct fwk_event *resp_event)
{
    /* Request events from SCMI */
    if (fwk_id_get_module_idx(event->source_id) ==
        fwk_id_get_module_idx(fwk_module_id_scmi)) {
        return process_request_event(event);
    }

    /* Response events from DVFS */
    if (fwk_id_get_module_idx(event->source_id) ==
        fwk_id_get_module_idx(fwk_module_id_dvfs)) {
        return process_response_event(event);
    }

    return FWK_E_PARAM;
}
