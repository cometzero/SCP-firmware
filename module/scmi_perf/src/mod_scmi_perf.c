/*
 * Arm SCP/MCP Software
 * Copyright (c) 2015-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Description:
 *     SCMI performance domain management protocol support.
 */

#include <internal/scmi_perf.h>

#include <mod_dvfs.h>
#ifdef BUILD_HAS_MOD_PERF_CONTROLLER
#    include <mod_perf_controller.h>
#endif
#include <mod_scmi.h>
#include <mod_scmi_perf.h>
#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
#    include <mod_scmi_perf_qos_domain.h>
#endif
#ifdef BUILD_HAS_SCMI_PERF_PLUGIN_HANDLER
#    include "perf_plugins_handler.h"
#endif
#include <mod_timer.h>
#if defined(BUILD_HAS_MOD_POWER_DOMAIN) && defined(BUILD_HAS_NOTIFICATION) && \
    defined(BUILD_HAS_SCMI_PERF_FAST_CHANNELS)
#    include <mod_power_domain.h>
#    include <fwk_notification.h>
#    define SCMI_PERF_HAS_PD_QUIESCE
#endif
#include "scmi_perf.h"

#include <fwk_assert.h>
#include <fwk_core.h>
#include <fwk_event.h>
#include <fwk_id.h>
#include <fwk_log.h>
#include <fwk_macros.h>
#include <fwk_mm.h>
#include <fwk_module.h>
#include <fwk_module_idx.h>
#include <fwk_status.h>
#include <fwk_string.h>

#include <stdbool.h>
#include <stddef.h>

static struct mod_scmi_perf_ctx scmi_perf_ctx;

#if defined(BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN) && \
    (defined(BUILD_HAS_SCMI_PERF_PROTOCOL_OPS) || \
     defined(BUILD_HAS_SCMI_PERF_FAST_CHANNELS))
enum perf_qos_transition_phase {
    PERF_QOS_TRANSITION_IDLE,
    PERF_QOS_TRANSITION_THROTTLE,
    PERF_QOS_TRANSITION_WAIT_THROTTLE,
    PERF_QOS_TRANSITION_BOOST,
    PERF_QOS_TRANSITION_WAIT_BOOST,
    PERF_QOS_TRANSITION_WAIT_RESTORE,
};

struct perf_qos_transition_ctx {
    enum perf_qos_transition_phase phase;
    unsigned int requester_idx;
    unsigned int agent_id;
    uint32_t requested_level;
    unsigned int victim_idx;
    uint32_t victim_level;
    uint32_t victim_original_level;
    bool restore_victim;
};

static struct perf_qos_transition_ctx qos_transition;

#    ifdef BUILD_HAS_SCMI_NOTIFICATIONS
static const struct mod_timer_alarm_api *qos_notification_alarm_api;
static volatile bool qos_notification_retry_armed;

static void perf_qos_notification_retry_alarm_callback(uintptr_t param)
{
    int status;
    struct fwk_event_light event = {
        .id = FWK_ID_EVENT_INIT(
            FWK_MODULE_IDX_SCMI_PERF,
            SCMI_PERF_EVENT_IDX_QOS_NOTIFICATION_RETRY),
        .source_id = FWK_ID_MODULE_INIT(FWK_MODULE_IDX_SCMI_PERF),
        .target_id = FWK_ID_MODULE_INIT(FWK_MODULE_IDX_SCMI_PERF),
    };

    (void)param;
    qos_notification_retry_armed = false;
    status = fwk_put_event(&event);
    if (status != FWK_SUCCESS) {
        FWK_LOG_ERR("[SCMI-PERF] Failed to queue notification retry event");
    }
}

int perf_schedule_qos_notification_retry(void)
{
    int status;

    if (qos_notification_retry_armed) {
        return FWK_SUCCESS;
    }

    status = qos_notification_alarm_api->start(
        scmi_perf_ctx.config->qos_notification_retry_alarm_id,
        scmi_perf_ctx.config->qos_notification_retry_period_us,
        MOD_TIMER_ALARM_TYPE_ONCE,
        perf_qos_notification_retry_alarm_callback,
        0U);
    if (status == FWK_SUCCESS) {
        qos_notification_retry_armed = true;
    }

    return status;
}
#    endif
#endif

/*
 * SCMI PERF Helpers
 */

/* This identifier is either:
 * - exactly the one built by the perf-plugins-handler (sub-element type)
 * - or the DVFS domain
 */
fwk_id_t get_dependency_id(unsigned int el_idx)
{
#ifdef BUILD_HAS_SCMI_PERF_PLUGIN_HANDLER
    return perf_plugins_get_dependency_id(el_idx);
#else
    return FWK_ID_ELEMENT(FWK_MODULE_IDX_DVFS, el_idx);
#endif
}

static inline struct scmi_perf_domain_ctx *get_ctx(fwk_id_t domain_id)
{
    return &scmi_perf_ctx.domain_ctx_table[fwk_id_get_element_idx(domain_id)];
}

static inline int opp_for_level_found(
    uint32_t *level,
    struct perf_opp_table *opp_table,
    size_t i)
{
    *level = opp_table->opps[i].level;

    return FWK_SUCCESS;
}

static int find_opp_for_level(
    struct scmi_perf_domain_ctx *domain_ctx,
    uint32_t *level,
    bool use_nearest)
{
    struct perf_opp_table *opp_table;
    size_t i;
    uint32_t opp_level, limit_max;

    opp_table = domain_ctx->opp_table;
    limit_max = domain_ctx->level_limits.maximum;

    for (i = 0; i < opp_table->opp_count; i++) {
        opp_level = opp_table->opps[i].level;

        if ((use_nearest &&
             ((opp_level < *level) && (opp_level < limit_max))) ||
            (!use_nearest && (opp_level != *level))) {
            /*
             * The current OPP level is either below the desired level
             * or not exact match found.
             */
            continue;
        } else {
            /*
             * Either found exact match, or the current OPP is above the limit.
             * Must be within limits.
             */
            if ((opp_level > limit_max) && (i > 0)) {
                i--;
            }

            return opp_for_level_found(level, opp_table, i);
        }
    }

    /* Either not exact match or approximate to the highest level */
    if (use_nearest) {
        i--;

        return opp_for_level_found(level, opp_table, i);
    }

    return FWK_E_RANGE;
}

#if defined(BUILD_HAS_SCMI_PERF_PROTOCOL_OPS) || \
    defined(BUILD_HAS_SCMI_PERF_FAST_CHANNELS)
static int perf_apply_level(
    fwk_id_t domain_id,
    unsigned int agent_id,
    uint32_t perf_level)
{
#    ifdef BUILD_HAS_MOD_PERF_CONTROLLER
    return scmi_perf_ctx.perf_controller_api->set_performance_level(
        domain_id, agent_id, perf_level);
#    else
    return scmi_perf_ctx.dvfs_api->set_level(domain_id, agent_id, perf_level);
#    endif
}
#endif

#if defined(BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN) && \
    (defined(BUILD_HAS_SCMI_PERF_PROTOCOL_OPS) || \
     defined(BUILD_HAS_SCMI_PERF_FAST_CHANNELS))
static const struct mod_dvfs_opp *perf_get_opp(
    const struct scmi_perf_domain_ctx *domain_ctx,
    uint32_t level)
{
    size_t idx;

    for (idx = 0U; idx < domain_ctx->opp_table->opp_count; idx++) {
        if (domain_ctx->opp_table->opps[idx].level == level) {
            return &domain_ctx->opp_table->opps[idx];
        }
    }

    return NULL;
}

static int perf_find_domain_by_qos_id(
    fwk_id_t qos_domain_id,
    unsigned int *domain_idx)
{
    unsigned int idx;
    const struct mod_scmi_perf_domain_config *config;

    for (idx = 0U; idx < scmi_perf_ctx.domain_count; idx++) {
        config = &(*scmi_perf_ctx.config->domains)[idx];
        if (fwk_id_is_equal(config->qos_domain_id, qos_domain_id)) {
            *domain_idx = idx;
            return FWK_SUCCESS;
        }
    }

    return FWK_E_SUPPORT;
}

static int perf_evaluate_power_request(
    unsigned int requester_idx,
    unsigned int agent_id,
    const struct mod_dvfs_opp *requested_opp,
    struct mod_qos_domain_power_decision *decision)
{
    int status;
    unsigned int idx;
    size_t opp_count;
    size_t state_count = 0U;
    const struct mod_dvfs_opp *current_opp;
    const struct mod_dvfs_opp *floor_opp;
    struct mod_dvfs_opp max_opp;
    struct scmi_perf_domain_ctx *domain_ctx;
    const struct mod_scmi_perf_domain_config *config;
    struct mod_qos_domain_power_state states[scmi_perf_ctx.domain_count];

    for (idx = 0U; idx < scmi_perf_ctx.domain_count; idx++) {
        config = &(*scmi_perf_ctx.config->domains)[idx];
        if (!fwk_id_is_type(config->qos_domain_id, FWK_ID_TYPE_ELEMENT)) {
            continue;
        }

        domain_ctx = &scmi_perf_ctx.domain_ctx_table[idx];
        if (domain_ctx->qos_only) {
            continue;
        }

        current_opp = perf_get_opp(domain_ctx, domain_ctx->curr_level);
        if (current_opp == NULL) {
            current_opp = &domain_ctx->opp_table->opps[0];
        }

        floor_opp = perf_get_opp(domain_ctx, domain_ctx->level_limits.minimum);
        if (floor_opp == NULL) {
            return FWK_E_DATA;
        }

        status = scmi_perf_ctx.dvfs_api->get_opp_count(
            get_dependency_id(idx), &opp_count);
        if ((status != FWK_SUCCESS) || (opp_count == 0U)) {
            return (status == FWK_SUCCESS) ? FWK_E_DATA : status;
        }

        status = scmi_perf_ctx.dvfs_api->get_nth_opp(
            get_dependency_id(idx), opp_count - 1U, &max_opp);
        if (status != FWK_SUCCESS) {
            return status;
        }

        states[state_count++] = (struct mod_qos_domain_power_state){
            .domain_id = config->qos_domain_id,
            .current_power = current_opp->power,
            .max_power = max_opp.power,
            .floor_level = floor_opp->level,
            .floor_power = floor_opp->power,
        };
    }

    config = &(*scmi_perf_ctx.config->domains)[requester_idx];
    return scmi_perf_ctx.qos_domain_configuration_api->evaluate_power_request(
        config->qos_domain_id,
        agent_id,
        requested_opp->power,
        states,
        state_count,
        decision);
}

static int perf_queue_qos_transition(void)
{
    struct fwk_event event = {
        .id = FWK_ID_EVENT_INIT(
            FWK_MODULE_IDX_SCMI_PERF, SCMI_PERF_EVENT_IDX_QOS_POWER_TRANSITION),
        .target_id = fwk_module_id_scmi_perf,
    };

    return fwk_put_event(&event);
}

static int perf_restore_qos_victim(int transition_status)
{
    int status;

    if (!qos_transition.restore_victim) {
        qos_transition = (struct perf_qos_transition_ctx){ 0 };
        return transition_status;
    }

    qos_transition.phase = PERF_QOS_TRANSITION_WAIT_RESTORE;
    status = perf_apply_level(
        get_dependency_id(qos_transition.victim_idx),
        qos_transition.agent_id,
        qos_transition.victim_original_level);
    if (status != FWK_SUCCESS) {
        qos_transition = (struct perf_qos_transition_ctx){ 0 };
    }

    return transition_status;
}

static int perf_start_qos_transition(
    unsigned int requester_idx,
    unsigned int agent_id,
    uint32_t requested_level,
    const struct mod_qos_domain_power_decision *decision)
{
    int status;
    unsigned int victim_idx;

    if (qos_transition.phase != PERF_QOS_TRANSITION_IDLE) {
        return FWK_E_BUSY;
    }

#    ifdef BUILD_HAS_SCMI_NOTIFICATIONS
    if (perf_prot_ops_qos_notification_pending()) {
        return FWK_E_BUSY;
    }
#    endif

    status =
        perf_find_domain_by_qos_id(decision->victim_domain_id, &victim_idx);
    if (status != FWK_SUCCESS) {
        return status;
    }

    qos_transition = (struct perf_qos_transition_ctx){
        .phase = PERF_QOS_TRANSITION_THROTTLE,
        .requester_idx = requester_idx,
        .agent_id = agent_id,
        .requested_level = requested_level,
        .victim_idx = victim_idx,
        .victim_level = decision->victim_target_level,
        .victim_original_level =
            scmi_perf_ctx.domain_ctx_table[victim_idx].curr_level,
    };

    status = perf_queue_qos_transition();
    if (status != FWK_SUCCESS) {
        qos_transition = (struct perf_qos_transition_ctx){ 0 };
    }

    return status;
}

static int perf_process_qos_transition(void)
{
    int status;
    unsigned int victim_idx;
    struct scmi_perf_domain_ctx *victim_ctx;
    const struct mod_dvfs_opp *requested_opp;
    struct mod_qos_domain_power_decision decision;

    if (qos_transition.phase == PERF_QOS_TRANSITION_THROTTLE) {
        victim_ctx = &scmi_perf_ctx.domain_ctx_table[qos_transition.victim_idx];
        if (victim_ctx->curr_level == qos_transition.victim_level) {
            /* A concurrent request already completed the required throttle. */
            qos_transition.phase = PERF_QOS_TRANSITION_BOOST;
        } else {
            qos_transition.phase = PERF_QOS_TRANSITION_WAIT_THROTTLE;
            qos_transition.restore_victim = true;
            status = perf_apply_level(
                get_dependency_id(qos_transition.victim_idx),
                qos_transition.agent_id,
                qos_transition.victim_level);
            if ((status == FWK_SUCCESS) || (status == FWK_PENDING)) {
                return status;
            }

            qos_transition = (struct perf_qos_transition_ctx){ 0 };
            return status;
        }
    }

    if (qos_transition.phase == PERF_QOS_TRANSITION_BOOST) {
        requested_opp = perf_get_opp(
            &scmi_perf_ctx.domain_ctx_table[qos_transition.requester_idx],
            qos_transition.requested_level);
        if (requested_opp == NULL) {
            status = FWK_E_DATA;
        } else {
            status = perf_evaluate_power_request(
                qos_transition.requester_idx,
                qos_transition.agent_id,
                requested_opp,
                &decision);
            if ((status == FWK_SUCCESS) &&
                (decision.action == MOD_QOS_DOMAIN_POWER_THROTTLE)) {
                status = perf_find_domain_by_qos_id(
                    decision.victim_domain_id, &victim_idx);
                if (status != FWK_SUCCESS) {
                    return perf_restore_qos_victim(status);
                }

                status = perf_queue_qos_transition();
                if (status != FWK_SUCCESS) {
                    return perf_restore_qos_victim(status);
                }

                qos_transition.victim_idx = victim_idx;
                qos_transition.victim_level = decision.victim_target_level;
                qos_transition.victim_original_level =
                    scmi_perf_ctx.domain_ctx_table[victim_idx].curr_level;
                qos_transition.restore_victim = false;
                qos_transition.phase = PERF_QOS_TRANSITION_THROTTLE;
                return FWK_SUCCESS;
            }

            if ((status == FWK_SUCCESS) &&
                (decision.action == MOD_QOS_DOMAIN_POWER_ADMIT)) {
                qos_transition.phase = PERF_QOS_TRANSITION_WAIT_BOOST;
                status = perf_apply_level(
                    get_dependency_id(qos_transition.requester_idx),
                    qos_transition.agent_id,
                    qos_transition.requested_level);
            } else if (status == FWK_SUCCESS) {
                status = FWK_E_ACCESS;
            }
        }

        if ((status != FWK_SUCCESS) && (status != FWK_PENDING)) {
            return perf_restore_qos_victim(status);
        }
    } else {
        return FWK_E_STATE;
    }

    return status;
}
#endif

#if defined(BUILD_HAS_SCMI_PERF_PROTOCOL_OPS) || \
    defined(BUILD_HAS_SCMI_PERF_FAST_CHANNELS)
static int perf_set_level(
    fwk_id_t domain_id,
    unsigned int agent_id,
    uint32_t perf_level)
{
    struct scmi_perf_domain_ctx *domain_ctx;
    int status;
#    ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
    unsigned int requester_idx;
    const struct mod_dvfs_opp *current_opp;
    const struct mod_dvfs_opp *requested_opp;
    const struct mod_scmi_perf_domain_config *config;
    struct mod_qos_domain_power_decision decision;
#    endif

    domain_ctx = get_ctx(domain_id);

    status = find_opp_for_level(
        domain_ctx, &perf_level, scmi_perf_ctx.config->approximate_level);
    if (status != FWK_SUCCESS) {
        return status;
    }

    if ((perf_level < domain_ctx->level_limits.minimum) ||
        (perf_level > domain_ctx->level_limits.maximum)) {
        return FWK_E_RANGE;
    }

#    ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
    requester_idx = fwk_id_get_element_idx(domain_id);
    config = &(*scmi_perf_ctx.config->domains)[requester_idx];
    if (fwk_id_is_type(config->qos_domain_id, FWK_ID_TYPE_ELEMENT)) {
        current_opp = perf_get_opp(domain_ctx, domain_ctx->curr_level);
        requested_opp = perf_get_opp(domain_ctx, perf_level);
        if (current_opp == NULL) {
            current_opp = &domain_ctx->opp_table->opps[0];
        }
        if ((requested_opp != NULL) &&
            (requested_opp->level > current_opp->level)) {
            if (qos_transition.phase != PERF_QOS_TRANSITION_IDLE) {
                return FWK_E_BUSY;
            }
#        ifdef BUILD_HAS_SCMI_NOTIFICATIONS
            if (perf_prot_ops_qos_notification_pending()) {
                return FWK_E_BUSY;
            }
#        endif
            status = perf_evaluate_power_request(
                requester_idx, agent_id, requested_opp, &decision);
            if (status != FWK_SUCCESS) {
                return status;
            }
            if (decision.action == MOD_QOS_DOMAIN_POWER_DENY) {
                return FWK_E_ACCESS;
            }
            if (decision.action == MOD_QOS_DOMAIN_POWER_THROTTLE) {
                return perf_start_qos_transition(
                    requester_idx, agent_id, perf_level, &decision);
            }
        }
    }
#    endif
    return perf_apply_level(domain_id, agent_id, perf_level);
}
#endif

static int validate_new_limits(
    struct scmi_perf_domain_ctx *domain_ctx,
    const struct mod_scmi_perf_level_limits *limits)
{
    uint32_t limit;
    int status;

    if (scmi_perf_ctx.config->approximate_level) {
        /* When approx level is chosen, a level is always found */
        return FWK_SUCCESS;
    }

    limit = limits->minimum;
    status = find_opp_for_level(domain_ctx, &limit, false);
    if (status != FWK_SUCCESS) {
        return status;
    }

    limit = limits->maximum;
    return find_opp_for_level(domain_ctx, &limit, false);
}

#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
static void scmi_perf_notify_limits_fch_updated(
    fwk_id_t domain_id,
    uint32_t range_min,
    uint32_t range_max)
{
    unsigned int idx;
    int status;
    size_t level_id;
    uint32_t fch_range_min;
    uint32_t fch_range_max;
    struct mod_scmi_perf_fast_channel_limit *get_limit;
    struct scmi_perf_domain_ctx *domain_ctx;
    const struct fast_channel_ctx *fch_ctx;

    idx = fwk_id_get_element_idx(domain_id);
    domain_ctx = &scmi_perf_ctx.domain_ctx_table[idx];

    if (!perf_fch_is_paused() && perf_fch_domain_has_fastchannels(idx)) {
        if (domain_ctx->level_indexing_enabled == true) {
            status = scmi_perf_ctx.dvfs_api->get_level_id(
                domain_id, range_min, &level_id);
            if (status != FWK_SUCCESS) {
                return;
            }
            fch_range_min = (uint32_t)level_id;

            status = scmi_perf_ctx.dvfs_api->get_level_id(
                domain_id, range_max, &level_id);
            if (status != FWK_SUCCESS) {
                return;
            }
            fch_range_max = (uint32_t)level_id;
        } else {
            fch_range_min = range_min;
            fch_range_max = range_max;
        }

        fch_ctx = &domain_ctx->fch_ctx[MOD_SCMI_PERF_FAST_CHANNEL_LIMIT_GET];
        get_limit = (struct mod_scmi_perf_fast_channel_limit
                         *)((uintptr_t)fch_ctx->fch_address.local_view_address);
        if (get_limit != NULL) { /* note: get_limit may not be defined */
            get_limit->range_max = fch_range_max;
            get_limit->range_min = fch_range_min;
        }
    }
}
#endif

/*
 * A domain limits range has been updated. Depending on the system
 * configuration we may send an SCMI notification to the agents which
 * have registered for these notifications and/or update the associated
 * fast channels.
 */
static void scmi_perf_notify_limits_updated(
    fwk_id_t domain_id,
    uint32_t range_min,
    uint32_t range_max)
{
#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
    scmi_perf_notify_limits_fch_updated(domain_id, range_min, range_max);
#endif

#ifdef BUILD_HAS_SCMI_PERF_PLUGIN_HANDLER
    struct perf_plugins_perf_report perf_report = {
        .dep_dom_id = domain_id,
        .max_limit = range_max,
        .min_limit = range_min,
    };

    perf_plugins_handler_report(&perf_report);
#endif

#ifdef BUILD_HAS_SCMI_NOTIFICATIONS
    unsigned int idx;
    idx = fwk_id_get_element_idx(domain_id);
    perf_prot_ops_notify_limits(idx, range_min, range_max);
#endif
}

int perf_set_limits(
    fwk_id_t domain_id,
    unsigned int agent_id,
    const struct mod_scmi_perf_level_limits *limits)
{
    struct scmi_perf_domain_ctx *domain_ctx;
    uint32_t needle;
    int status;
    bool needs_new_level = true;

    if (limits->minimum > limits->maximum) {
        return FWK_E_PARAM;
    }

    domain_ctx = get_ctx(domain_id);

    if ((limits->minimum == domain_ctx->level_limits.minimum) &&
        (limits->maximum == domain_ctx->level_limits.maximum)) {
        return FWK_SUCCESS;
    }

    status = validate_new_limits(domain_ctx, limits);
    if (status != FWK_SUCCESS) {
        return status;
    }

    /* Adjust opp for new limits */
    if (domain_ctx->curr_level < limits->minimum) {
        needle = limits->minimum;
    } else if (domain_ctx->curr_level > limits->maximum) {
        needle = limits->maximum;
    } else {
        /* No level transition necessary */
        needs_new_level = false;
    }

    scmi_perf_notify_limits_updated(
        domain_id, limits->minimum, limits->maximum);

    domain_ctx->level_limits.minimum = limits->minimum;
    domain_ctx->level_limits.maximum = limits->maximum;

    if (!needs_new_level) {
        return FWK_SUCCESS;
    }

    status = find_opp_for_level(
        domain_ctx, &needle, scmi_perf_ctx.config->approximate_level);
    if (status != FWK_SUCCESS) {
        return status;
    }

#ifdef BUILD_HAS_MOD_PERF_CONTROLLER
    return scmi_perf_ctx.perf_controller_api->set_performance_level(
        domain_id, agent_id, needle);
#else
    return scmi_perf_ctx.dvfs_api->set_level(domain_id, agent_id, needle);
#endif
}

/*
 * A domain performance level has been updated. Depending on the system
 * configuration we may send an SCMI notification to the agents which
 * have registered for these notifications and/or update the associated
 * fast channels.
 */
static void scmi_perf_notify_level_updated(
    fwk_id_t domain_id,
    uintptr_t cookie,
    uint32_t level,
    int update_status)
{
    struct scmi_perf_domain_ctx *domain_ctx;
#if defined(BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN) && \
    defined(BUILD_HAS_SCMI_NOTIFICATIONS)
    bool qos_induced;
#endif
#if defined(BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN) && \
    (defined(BUILD_HAS_SCMI_PERF_PROTOCOL_OPS) || \
     defined(BUILD_HAS_SCMI_PERF_FAST_CHANNELS))
    int status;
#endif
#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
    fwk_id_t dep_dom_id;
#endif

#if defined(BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN) && \
    (defined(BUILD_HAS_SCMI_PERF_PROTOCOL_OPS) || \
     defined(BUILD_HAS_SCMI_PERF_FAST_CHANNELS))
    if (update_status != FWK_SUCCESS) {
        if (cookie != qos_transition.agent_id) {
            return;
        }

        switch (qos_transition.phase) {
        case PERF_QOS_TRANSITION_WAIT_THROTTLE:
            if (!fwk_id_is_equal(
                    domain_id, get_dependency_id(qos_transition.victim_idx)) ||
                (level != qos_transition.victim_level)) {
                return;
            }
            break;
        case PERF_QOS_TRANSITION_WAIT_BOOST:
            if (!fwk_id_is_equal(
                    domain_id,
                    get_dependency_id(qos_transition.requester_idx)) ||
                (level != qos_transition.requested_level)) {
                return;
            }
            break;
        case PERF_QOS_TRANSITION_WAIT_RESTORE:
            if (!fwk_id_is_equal(
                    domain_id, get_dependency_id(qos_transition.victim_idx)) ||
                (level != qos_transition.victim_original_level)) {
                return;
            }
            break;
        default:
            return;
        }

        if ((qos_transition.phase == PERF_QOS_TRANSITION_WAIT_RESTORE) ||
            (scmi_perf_ctx.domain_ctx_table[qos_transition.victim_idx]
                 .curr_level == qos_transition.victim_original_level)) {
            qos_transition = (struct perf_qos_transition_ctx){ 0 };
        } else {
            (void)perf_restore_qos_victim(update_status);
        }
        return;
    }
#else
    if (update_status != FWK_SUCCESS) {
        return;
    }
#endif

    domain_ctx = get_ctx(domain_id);
    domain_ctx->curr_level = level;

#ifdef BUILD_HAS_SCMI_NOTIFICATIONS
    unsigned int idx = fwk_id_get_element_idx(domain_id);
#endif

#if defined(BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN) && \
    defined(BUILD_HAS_SCMI_NOTIFICATIONS)
    qos_induced =
        (((qos_transition.phase == PERF_QOS_TRANSITION_WAIT_THROTTLE) &&
          (idx == qos_transition.victim_idx) &&
          (level == qos_transition.victim_level)) ||
         ((qos_transition.phase == PERF_QOS_TRANSITION_WAIT_BOOST) &&
          (idx == qos_transition.requester_idx) &&
          (level == qos_transition.requested_level)) ||
         ((qos_transition.phase == PERF_QOS_TRANSITION_WAIT_RESTORE) &&
          (idx == qos_transition.victim_idx) &&
          (level == qos_transition.victim_original_level)));
#endif

#ifdef BUILD_HAS_SCMI_PERF_PLUGIN_HANDLER
    struct perf_plugins_perf_report perf_report = {
        .dep_dom_id = domain_id,
        .level = level,
    };

    perf_plugins_handler_report(&perf_report);
#endif

#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
    /*
     * The SCMI spec enforces that "[PERFORMANCE_LEVEL_GET] this command returns
     * the current performance level of a domain", thus when a physical domain
     * has been updated, we update all the relevant logical domains.
     */
    for (uint32_t i = 0; i < scmi_perf_ctx.domain_count; i++) {
        dep_dom_id = get_dependency_id((unsigned int)i);

        if (fwk_id_get_element_idx(dep_dom_id) ==
            fwk_id_get_element_idx(domain_id)) {
            perf_fch_set_fch_get_level(i, level);
        }
    }
#endif

#ifdef BUILD_HAS_SCMI_NOTIFICATIONS
    perf_prot_ops_notify_level(
        idx,
        level,
        cookie,
#    ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
        qos_induced
#    else
        false
#    endif
    );
#endif

#ifdef BUILD_HAS_MOD_STATISTICS
    perf_prot_ops_update_stats(domain_id, level);
#endif

#if defined(BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN) && \
    (defined(BUILD_HAS_SCMI_PERF_PROTOCOL_OPS) || \
     defined(BUILD_HAS_SCMI_PERF_FAST_CHANNELS))
    if ((qos_transition.phase == PERF_QOS_TRANSITION_WAIT_THROTTLE) &&
        (fwk_id_get_element_idx(domain_id) == qos_transition.victim_idx) &&
        (level == qos_transition.victim_level)) {
        qos_transition.phase = PERF_QOS_TRANSITION_BOOST;
        status = perf_queue_qos_transition();
        if (status != FWK_SUCCESS) {
            (void)perf_restore_qos_victim(status);
        }
    } else if (
        (qos_transition.phase == PERF_QOS_TRANSITION_WAIT_BOOST) &&
        (fwk_id_get_element_idx(domain_id) == qos_transition.requester_idx) &&
        (level == qos_transition.requested_level)) {
        qos_transition = (struct perf_qos_transition_ctx){ 0 };
    } else if (
        (qos_transition.phase == PERF_QOS_TRANSITION_WAIT_RESTORE) &&
        (fwk_id_get_element_idx(domain_id) == qos_transition.victim_idx) &&
        (level == qos_transition.victim_original_level)) {
        qos_transition = (struct perf_qos_transition_ctx){ 0 };
    }
#endif
}

static struct mod_scmi_perf_updated_api perf_update_api = {
    .notify_level_updated = scmi_perf_notify_level_updated,
};

#if defined(BUILD_HAS_SCMI_PERF_PROTOCOL_OPS) || \
    defined(BUILD_HAS_SCMI_PERF_FAST_CHANNELS)
static struct mod_scmi_perf_private_api_perf_stub api_perf_stub = {
    .perf_set_level = perf_set_level,
    .perf_set_limits = perf_set_limits,
    .find_opp_for_level = find_opp_for_level,
    .notify_limits_updated = scmi_perf_notify_limits_updated,
};
#endif

/*
 * Framework handlers
 */
static int scmi_perf_init(fwk_id_t module_id, unsigned int element_count,
                          const void *data)
{
    int status_code;
    size_t dvfs_doms_count;
    const struct mod_scmi_perf_config *config =
        (const struct mod_scmi_perf_config *)data;

#if defined(BUILD_HAS_SCMI_PERF_PROTOCOL_OPS) || \
    defined(BUILD_HAS_SCMI_PERF_FAST_CHANNELS)
    int status;
#endif

    if ((config == NULL) || (config->domains == NULL)) {
        return FWK_E_PARAM;
    }

#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
    if ((config->qos_agent_id == MOD_SCMI_PLATFORM_ID) ||
        (config->qos_agent_id > MOD_SCMI_AGENT_ID_MAX)) {
        return FWK_E_RANGE;
    }
#    ifdef BUILD_HAS_SCMI_NOTIFICATIONS
    if ((config->qos_notification_retry_period_us == 0U) ||
        !fwk_id_is_type(
            config->qos_notification_retry_alarm_id, FWK_ID_TYPE_SUB_ELEMENT)) {
        return FWK_E_PARAM;
    }
#    endif
#endif

    status_code = fwk_module_get_element_count(
        FWK_ID_MODULE(FWK_MODULE_IDX_DVFS), &dvfs_doms_count);

    if (status_code != FWK_SUCCESS) {
        return status_code;
    }

    if (dvfs_doms_count == 0) {
        return FWK_E_SUPPORT;
    }

    scmi_perf_ctx.dvfs_doms_count = (unsigned int)dvfs_doms_count;

    scmi_perf_ctx.domain_ctx_table = fwk_mm_calloc(
        config->perf_doms_count, sizeof(struct scmi_perf_domain_ctx));

    scmi_perf_ctx.config = config;
    scmi_perf_ctx.domain_count = (uint32_t)config->perf_doms_count;
#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
    status = perf_fch_init(
        module_id, element_count, data, &scmi_perf_ctx, &api_perf_stub);
    if (status != FWK_SUCCESS) {
        return FWK_E_PANIC;
    }
#endif

#ifdef BUILD_HAS_SCMI_PERF_PROTOCOL_OPS
    status = perf_prot_ops_init(
        module_id, element_count, data, &scmi_perf_ctx, &api_perf_stub);
    if (status != FWK_SUCCESS) {
        return FWK_E_PANIC;
    }
#endif

#ifdef BUILD_HAS_SCMI_PERF_PLUGIN_HANDLER
    return perf_plugins_handler_init(config);
#else
    return FWK_SUCCESS;
#endif
}

static int scmi_perf_bind(fwk_id_t id, unsigned int round)
{
#if defined(BUILD_HAS_SCMI_PERF_PROTOCOL_OPS) || \
    defined(BUILD_HAS_SCMI_PERF_FAST_CHANNELS) || \
    defined(BUILD_HAS_MOD_PERF_CONTROLLER) || \
    defined(BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN)
    int status;
#endif

    if (round == 1) {
        return FWK_SUCCESS;
    }

#if defined(BUILD_HAS_SCMI_PERF_FAST_CHANNELS)
    status = perf_fch_bind(id, 0);
    if (status != FWK_SUCCESS) {
        return status;
    }
#endif
#ifdef BUILD_HAS_SCMI_PERF_PROTOCOL_OPS
    status = fwk_module_bind(
        FWK_ID_MODULE(FWK_MODULE_IDX_SCMI),
        FWK_ID_API(FWK_MODULE_IDX_SCMI, MOD_SCMI_API_IDX_PROTOCOL),
        &scmi_perf_ctx.scmi_api);
    if (status != FWK_SUCCESS) {
        return status;
    }

    status = perf_prot_ops_bind(id, 0);
    if (status != FWK_SUCCESS) {
        return status;
    }
#endif

#ifdef BUILD_HAS_SCMI_PERF_PLUGIN_HANDLER
    status = perf_plugins_handler_bind();
    if (status != FWK_SUCCESS) {
        return status;
    }
#endif

#ifdef BUILD_HAS_MOD_PERF_CONTROLLER
    status = fwk_module_bind(
        FWK_ID_MODULE(FWK_MODULE_IDX_PERF_CONTROLLER),
        FWK_ID_API(
            FWK_MODULE_IDX_PERF_CONTROLLER,
            MOD_PERF_CONTROLLER_CLUSTER_PERF_API),
        &scmi_perf_ctx.perf_controller_api);

    if (status != FWK_SUCCESS) {
        return status;
    }
#endif

#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
    status = fwk_module_bind(
        FWK_ID_MODULE(FWK_MODULE_IDX_SCMI_PERF_QOS_DOMAIN),
        FWK_ID_API(
            FWK_MODULE_IDX_SCMI_PERF_QOS_DOMAIN,
            MOD_SCMI_PERF_QOS_DOMAIN_API_IDX_DISCOVERY),
        &scmi_perf_ctx.qos_domain_discovery_api);

    if (status != FWK_SUCCESS) {
        return status;
    }

    status = fwk_module_bind(
        FWK_ID_MODULE(FWK_MODULE_IDX_SCMI_PERF_QOS_DOMAIN),
        FWK_ID_API(
            FWK_MODULE_IDX_SCMI_PERF_QOS_DOMAIN,
            MOD_SCMI_PERF_QOS_DOMAIN_API_IDX_CONFIGURATION),
        &scmi_perf_ctx.qos_domain_configuration_api);

    if (status != FWK_SUCCESS) {
        return status;
    }

#    ifdef BUILD_HAS_SCMI_NOTIFICATIONS
    status = fwk_module_bind(
        scmi_perf_ctx.config->qos_notification_retry_alarm_id,
        FWK_ID_API(FWK_MODULE_IDX_TIMER, MOD_TIMER_API_IDX_ALARM),
        &qos_notification_alarm_api);
    if (status != FWK_SUCCESS) {
        return status;
    }
#    endif
#endif

    return fwk_module_bind(
        FWK_ID_MODULE(FWK_MODULE_IDX_DVFS),
        FWK_ID_API(FWK_MODULE_IDX_DVFS, MOD_DVFS_API_IDX_DVFS),
        &scmi_perf_ctx.dvfs_api);
}

static int scmi_perf_process_bind_request(fwk_id_t source_id,
    fwk_id_t target_id, fwk_id_t api_id, const void **api)
{
    enum scmi_perf_api_idx api_id_type =
        (enum scmi_perf_api_idx)fwk_id_get_api_idx(api_id);

    switch (api_id_type) {
#ifdef BUILD_HAS_SCMI_PERF_PROTOCOL_OPS
    case MOD_SCMI_PERF_PROTOCOL_API:
        perf_prot_ops_process_bind_request(source_id, target_id, api_id, api);
        break;
#endif

    case MOD_SCMI_PERF_DVFS_UPDATE_API:
        if (!fwk_id_is_equal(source_id, fwk_module_id_dvfs)) {
            /* Only DVFS can use this API */
            return FWK_E_ACCESS;
        }

        *api = &perf_update_api;
        break;

    case MOD_SCMI_PERF_PLUGINS_API:
#ifdef BUILD_HAS_SCMI_PERF_PLUGIN_HANDLER
        return perf_plugins_handler_process_bind_request(
            source_id, target_id, api_id, api);
#else
        return FWK_E_ACCESS;
#endif
        break;

    default:
        return FWK_E_ACCESS;
    }

    return FWK_SUCCESS;
}

static int scmi_perf_start(fwk_id_t id)
{
    int status = FWK_SUCCESS;

    struct scmi_perf_domain_ctx *domain_ctx;
    fwk_id_t domain_id;
    size_t opp_count;
    unsigned int i;

    const struct mod_dvfs_domain_config *dvfs_config;
    struct perf_opp_table *opp_table = NULL;
    const struct mod_scmi_perf_domain_config *domain_cfg;
    unsigned int dom_idx;
    bool has_phy_group;
#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
    struct mod_qos_domain_attributes qos_attributes;
#endif

#ifdef SCMI_PERF_HAS_PD_QUIESCE
    if (scmi_perf_ctx.config->fast_channel_power_domain_id != NULL) {
        fwk_id_t pd_id = scmi_perf_ctx.config->fast_channel_power_domain_id();

        status = fwk_notification_subscribe(
            mod_pd_notification_id_power_state_pre_transition, pd_id, id);
        if (status != FWK_SUCCESS) {
            return status;
        }
        status = fwk_notification_subscribe(
            mod_pd_notification_id_power_state_transition, pd_id, id);
        if (status != FWK_SUCCESS) {
            return status;
        }
    }
#else
    if (scmi_perf_ctx.config->fast_channel_power_domain_id != NULL) {
        return FWK_E_SUPPORT;
    }
#endif

    scmi_perf_ctx.opp_table = fwk_mm_calloc(
        scmi_perf_ctx.dvfs_doms_count, sizeof(struct perf_opp_table));

    for (i = 0; i < scmi_perf_ctx.dvfs_doms_count; i++) {
        opp_table = &scmi_perf_ctx.opp_table[i];

        domain_id = FWK_ID_ELEMENT(FWK_MODULE_IDX_DVFS, i);

        /* Get the number of levels for this DVFS domain */
        status = scmi_perf_ctx.dvfs_api->get_opp_count(domain_id, &opp_count);
        if (status != FWK_SUCCESS) {
            return status;
        }

        dvfs_config =
            (const struct mod_dvfs_domain_config *)fwk_module_get_data(
                domain_id);

        opp_table->opps = &dvfs_config->opps[0];
        opp_table->opp_count = opp_count;
        opp_table->dvfs_id = domain_id;
    }

    /* Assign to each performance domain the correct OPP table */
    for (dom_idx = 0; dom_idx < scmi_perf_ctx.domain_count; dom_idx++) {
        domain_cfg = &(*scmi_perf_ctx.config->domains)[dom_idx];

#ifdef BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN
        if (fwk_id_is_type(domain_cfg->qos_domain_id, FWK_ID_TYPE_ELEMENT)) {
            status = scmi_perf_ctx.qos_domain_discovery_api->get_attributes(
                domain_cfg->qos_domain_id, &qos_attributes);
            if (status != FWK_SUCCESS) {
                return status;
            }

            if (qos_attributes.qos_only) {
                scmi_perf_ctx.domain_ctx_table[dom_idx].qos_only = true;
                continue;
            }
        }
#endif

        has_phy_group = fwk_optional_id_is_defined(domain_cfg->phy_group_id);
        if (has_phy_group) {
            domain_id = domain_cfg->phy_group_id;
        } else {
            domain_id = FWK_ID_ELEMENT(FWK_MODULE_IDX_DVFS, dom_idx);
        }

        domain_ctx = &scmi_perf_ctx.domain_ctx_table[dom_idx];
        domain_ctx->level_indexing_enabled = domain_cfg->level_indexing_enabled;
        /*
         * Search the corresponding physical domain for this performance domain
         * and assign the correct opp_table.
         */
        for (i = 0; i < scmi_perf_ctx.dvfs_doms_count; i++) {
            opp_table = &scmi_perf_ctx.opp_table[i];

            if (fwk_id_is_equal(opp_table->dvfs_id, domain_id)) {
                domain_ctx->opp_table = opp_table;

                /* init limits */
                domain_ctx->level_limits.minimum = opp_table->opps[0].level;
                domain_ctx->level_limits.maximum =
                    opp_table->opps[opp_table->opp_count - 1].level;

                break;
            }
        }
        if (domain_ctx->opp_table == NULL) {
            /* The corresponding physical domain did not have a match */
            return FWK_E_PANIC;
        }
    }

#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
    status = perf_fch_start(id);
    if (status != FWK_SUCCESS) {
        return status;
    }
#endif

#ifdef BUILD_HAS_SCMI_PERF_PROTOCOL_OPS
    status = perf_prot_ops_start(id);
    if (status != FWK_SUCCESS) {
        return status;
    }
#endif

    return status;
}

/* Handle internal events */
static int process_internal_event(const struct fwk_event *event)
{
    int status;
    enum scmi_perf_event_idx event_idx =
        (enum scmi_perf_event_idx)fwk_id_get_event_idx(event->id);

    switch (event_idx) {
#if defined(BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN) && \
    (defined(BUILD_HAS_SCMI_PERF_PROTOCOL_OPS) || \
     defined(BUILD_HAS_SCMI_PERF_FAST_CHANNELS))
    case SCMI_PERF_EVENT_IDX_QOS_POWER_TRANSITION:
        status = perf_process_qos_transition();
        break;
#    ifdef BUILD_HAS_SCMI_NOTIFICATIONS
    case SCMI_PERF_EVENT_IDX_QOS_NOTIFICATION_RETRY:
        perf_prot_ops_retry_qos_notification();
        status = FWK_SUCCESS;
        break;
#    endif
#endif
#ifdef BUILD_HAS_SCMI_PERF_FAST_CHANNELS
    case SCMI_PERF_EVENT_IDX_FAST_CHANNELS_PROCESS:
        status = perf_fch_process_event(event);
        break;
#endif
    default:
        status = FWK_E_PARAM;
        break;
    }

    return status;
}

static int scmi_perf_process_event(
    const struct fwk_event *event,
    struct fwk_event *resp_event)
{
#if defined(BUILD_HAS_MOD_SCMI_PERF_QOS_DOMAIN) && \
    (defined(BUILD_HAS_SCMI_PERF_PROTOCOL_OPS) || \
     defined(BUILD_HAS_SCMI_PERF_FAST_CHANNELS))
    if ((fwk_id_get_event_idx(event->id) ==
         SCMI_PERF_EVENT_IDX_QOS_POWER_TRANSITION)
#    ifdef BUILD_HAS_SCMI_NOTIFICATIONS
        || (fwk_id_get_event_idx(event->id) ==
            SCMI_PERF_EVENT_IDX_QOS_NOTIFICATION_RETRY)
#    endif
    ) {
        return process_internal_event(event);
    }
#endif

#ifdef BUILD_HAS_SCMI_PERF_PROTOCOL_OPS
    if ((fwk_id_get_module_idx(event->source_id) ==
         fwk_id_get_module_idx(fwk_module_id_scmi)) ||
        (fwk_id_get_module_idx(event->source_id) ==
         fwk_id_get_module_idx(fwk_module_id_dvfs))) {
        /* Handle requests from SCMi and responses from DVFS */
        return perf_prot_ops_process_events(event, resp_event);
    }
#endif

    /* Response internal events */
    if (fwk_id_get_module_idx(event->source_id) ==
        fwk_id_get_module_idx(fwk_module_id_scmi_perf)) {
        return process_internal_event(event);
    }

    return FWK_E_PARAM;
}

/* SCMI Performance Management Protocol Definition */
#ifdef SCMI_PERF_HAS_PD_QUIESCE
static int scmi_perf_process_notification(
    const struct fwk_event *event,
    struct fwk_event *resp_event)
{
    const struct mod_scmi_perf_config *config = scmi_perf_ctx.config;

    if ((config->fast_channel_power_domain_id == NULL) ||
        !fwk_id_is_equal(event->source_id, config->fast_channel_power_domain_id())) {
        return FWK_E_PARAM;
    }

    if (fwk_id_is_equal(
            event->id, mod_pd_notification_id_power_state_pre_transition)) {
        const struct mod_pd_power_state_pre_transition_notification_params *p =
            (const void *)event->params;
        struct mod_pd_power_state_pre_transition_notification_resp_params *r =
            (void *)resp_event->params;

        if (p->target_state != MOD_PD_STATE_ON) {
            /* Framework serializes handlers: no FC access can outlive this ACK. */
            perf_fch_set_paused(true);
            FWK_LOG_INFO("[SCMI-PERF] Fast Channels quiesced before power-down");
        }
        r->status = FWK_SUCCESS;
        return FWK_SUCCESS;
    }

    if (fwk_id_is_equal(event->id, mod_pd_notification_id_power_state_transition)) {
        const struct mod_pd_power_state_transition_notification_params *p =
            (const void *)event->params;

        if ((p->state == MOD_PD_STATE_ON) && perf_fch_is_paused()) {
            if (config->fast_channel_memory_retained) {
                perf_fch_set_paused(false);
                FWK_LOG_INFO("[SCMI-PERF] Retained Fast Channels resumed");
            } else {
                FWK_LOG_INFO("[SCMI-PERF] Fast Channels remain quiesced: memory not restored");
            }
        }
        return FWK_SUCCESS;
    }
    return FWK_E_PARAM;
}
#endif

const struct fwk_module module_scmi_perf = {
#ifdef SCMI_PERF_HAS_PD_QUIESCE
    .process_notification = scmi_perf_process_notification,
#endif
    .api_count = (unsigned int)MOD_SCMI_PERF_API_COUNT,
    .event_count = (unsigned int)SCMI_PERF_EVENT_IDX_COUNT,
    .type = FWK_MODULE_TYPE_PROTOCOL,
    .init = scmi_perf_init,
    .bind = scmi_perf_bind,
    .start = scmi_perf_start,
    .process_bind_request = scmi_perf_process_bind_request,
    .process_event = scmi_perf_process_event,
};
