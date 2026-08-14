/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "scp_unity.h"
#include "unity.h"

#include <Mockfwk_mm.h>

#include <fwk_id.h>
#include <fwk_macros.h>
#include <fwk_status.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include UNIT_TEST_SRC

#define TEST_MODULE_IDX       0U
#define TEST_OTHER_MODULE_IDX 1U

enum test_domain_idx {
    TEST_DOMAIN_CLUSTER0,
    TEST_DOMAIN_CLUSTER1,
    TEST_DOMAIN_ROOT,
    TEST_DOMAIN_COUNT,
};

enum test_capability {
    TEST_CAPABILITY_LATENCY = 0x00010001,
    TEST_CAPABILITY_BANDWIDTH = 0x00020001,
};

static struct qos_domain_ctx test_domain_ctx_table[TEST_DOMAIN_COUNT];

static const struct mod_qos_domain_capability test_capabilities[] = {
    {
        .capability = TEST_CAPABILITY_LATENCY,
        .qos_attribute_1 = 10,
        .qos_attribute_1_min = 0,
        .qos_attribute_1_max = 10,
        .name = "LATENCY",
    },
    {
        .capability = TEST_CAPABILITY_BANDWIDTH,
        .qos_attribute_1 = 100,
        .qos_attribute_1_min = 20,
        .qos_attribute_1_max = 100,
        .name = "BANDWIDTH",
    },
};

static const uint32_t test_cluster0_defaults[] = {
    1,
    20,
};

static const uint32_t test_cluster1_defaults[] = {
    2,
    30,
};

static const struct mod_qos_domain_element_config test_domain_configs[] = {
    [TEST_DOMAIN_CLUSTER0] = {
        .parent_idx = TEST_DOMAIN_ROOT,
        .attributes = {
            .async_qos_config_support = false,
            .qos_only = false,
        },
        .qos_capabilities = test_capabilities,
        .qos_capability_count = FWK_ARRAY_SIZE(test_capabilities),
        .qos_default_values = test_cluster0_defaults,
    },
    [TEST_DOMAIN_CLUSTER1] = {
        .parent_idx = TEST_DOMAIN_ROOT,
        .attributes = {
            .async_qos_config_support = true,
            .qos_only = false,
        },
        .qos_capabilities = test_capabilities,
        .qos_capability_count = FWK_ARRAY_SIZE(test_capabilities),
        .qos_default_values = test_cluster1_defaults,
    },
    [TEST_DOMAIN_ROOT] = {
        .parent_idx = UINT32_MAX,
        .attributes = {
            .async_qos_config_support = false,
            .qos_only = true,
        },
        .qos_capabilities = NULL,
        .qos_capability_count = 0,
        .qos_default_values = NULL,
    },
};

static fwk_id_t test_module_id(void)
{
    fwk_id_t id = FWK_ID_MODULE_INIT(TEST_MODULE_IDX);

    return id;
}

static fwk_id_t test_domain_id(unsigned int domain_idx)
{
    fwk_id_t id = FWK_ID_ELEMENT_INIT(TEST_MODULE_IDX, domain_idx);

    return id;
}

static void prepare_module_context(
    size_t domain_count,
    unsigned int agent_count)
{
    qos_domain_ctx.domain_ctx_table = test_domain_ctx_table;
    qos_domain_ctx.domain_count = domain_count;
    qos_domain_ctx.agent_count = agent_count;
}

static void initialize_test_domains(unsigned int agent_count)
{
    unsigned int domain_idx;
    int status;

    prepare_module_context(TEST_DOMAIN_COUNT, agent_count);

    for (domain_idx = 0; domain_idx < TEST_DOMAIN_COUNT; domain_idx++) {
        status = qos_domain_element_init(
            test_domain_id(domain_idx),
            domain_idx,
            &test_domain_configs[domain_idx]);

        TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    }
}

static void initialize_and_bind_test_domains(unsigned int agent_count)
{
    int status;

    initialize_test_domains(agent_count);

    status = qos_domain_bind(test_module_id(), 0);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

void setUp(void)
{
    memset(&qos_domain_ctx, 0, sizeof(qos_domain_ctx));
    memset(test_domain_ctx_table, 0, sizeof(test_domain_ctx_table));
}

void tearDown(void)
{
}

/*
 * Module initialization tests.
 */

void test_qos_domain_init_null_config(void)
{
    int status;

    status = qos_domain_init(test_module_id(), 1, NULL);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_qos_domain_init_agent_count_above_max(void)
{
    int status;
    const struct mod_qos_domain_config config = {
        .agent_count = MOD_SCMI_PERF_QOS_MAX_AGENTS + 1,
    };

    status = qos_domain_init(test_module_id(), 1, &config);

    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_init_allocation_failure(void)
{
    int status;
    const struct mod_qos_domain_config config = {
        .agent_count = 1,
    };

    fwk_mm_calloc_ExpectAndReturn(1, sizeof(struct qos_domain_ctx), NULL);

    status = qos_domain_init(test_module_id(), 1, &config);

    TEST_ASSERT_EQUAL(FWK_E_NOMEM, status);
}

void test_qos_domain_init_success(void)
{
    int status;
    const struct mod_qos_domain_config config = {
        .agent_count = 2,
    };

    fwk_mm_calloc_ExpectAndReturn(
        TEST_DOMAIN_COUNT,
        sizeof(struct qos_domain_ctx),
        test_domain_ctx_table);

    status = qos_domain_init(test_module_id(), TEST_DOMAIN_COUNT, &config);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_PTR(
        test_domain_ctx_table, qos_domain_ctx.domain_ctx_table);
    TEST_ASSERT_EQUAL_UINT32(TEST_DOMAIN_COUNT, qos_domain_ctx.domain_count);
    TEST_ASSERT_EQUAL_UINT32(2, qos_domain_ctx.agent_count);
}

/*
 * Element initialization tests.
 */

void test_qos_domain_element_init_null_config(void)
{
    int status;

    prepare_module_context(1, 1);

    status = qos_domain_element_init(test_domain_id(0), 0, NULL);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_qos_domain_element_init_index_equal_count(void)
{
    int status;

    prepare_module_context(1, 1);

    status = qos_domain_element_init(
        test_domain_id(1), 1, &test_domain_configs[TEST_DOMAIN_ROOT]);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_qos_domain_element_init_capabilities_null(void)
{
    int status;
    const uint32_t default_value[] = {
        1,
    };
    const struct mod_qos_domain_element_config config = {
        .parent_idx = UINT32_MAX,
        .qos_capabilities = NULL,
        .qos_capability_count = 1,
        .qos_default_values = default_value,
    };

    prepare_module_context(1, 1);

    status = qos_domain_element_init(test_domain_id(0), 0, &config);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_qos_domain_element_init_defaults_null(void)
{
    int status;
    const struct mod_qos_domain_element_config config = {
        .parent_idx = UINT32_MAX,
        .qos_capabilities = test_capabilities,
        .qos_capability_count = 1,
        .qos_default_values = NULL,
    };

    prepare_module_context(1, 1);

    status = qos_domain_element_init(test_domain_id(0), 0, &config);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_qos_domain_element_init_capability_count_above_max(void)
{
    int status;
    struct mod_qos_domain_capability
        capabilities[MOD_SCMI_PERF_QOS_MAX_CAPABILITIES + 1];
    uint32_t defaults[MOD_SCMI_PERF_QOS_MAX_CAPABILITIES + 1];
    const struct mod_qos_domain_element_config config = {
        .parent_idx = UINT32_MAX,
        .qos_capabilities = capabilities,
        .qos_capability_count = MOD_SCMI_PERF_QOS_MAX_CAPABILITIES + 1,
        .qos_default_values = defaults,
    };

    prepare_module_context(1, 1);

    status = qos_domain_element_init(test_domain_id(0), 0, &config);

    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_element_init_topology_only(void)
{
    int status;
    fwk_id_t element_id = test_domain_id(0);

    prepare_module_context(1, 1);

    status = qos_domain_element_init(
        element_id, 0, &test_domain_configs[TEST_DOMAIN_ROOT]);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_TRUE(fwk_id_is_equal(test_domain_ctx_table[0].id, element_id));
    TEST_ASSERT_EQUAL_PTR(
        &test_domain_configs[TEST_DOMAIN_ROOT],
        test_domain_ctx_table[0].domain_config);
}

void test_qos_domain_element_init_default_below_minimum(void)
{
    int status;
    const struct mod_qos_domain_capability capability = {
        .capability = TEST_CAPABILITY_LATENCY,
        .qos_attribute_1_min = 5,
        .qos_attribute_1_max = 10,
        .name = "LATENCY",
    };
    const uint32_t default_value[] = {
        4,
    };
    const struct mod_qos_domain_element_config config = {
        .parent_idx = UINT32_MAX,
        .qos_capabilities = &capability,
        .qos_capability_count = 1,
        .qos_default_values = default_value,
    };

    prepare_module_context(1, 1);

    status = qos_domain_element_init(test_domain_id(0), 0, &config);

    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_element_init_default_above_maximum(void)
{
    int status;
    const struct mod_qos_domain_capability capability = {
        .capability = TEST_CAPABILITY_LATENCY,
        .qos_attribute_1_min = 5,
        .qos_attribute_1_max = 10,
        .name = "LATENCY",
    };
    const uint32_t default_value[] = {
        11,
    };
    const struct mod_qos_domain_element_config config = {
        .parent_idx = UINT32_MAX,
        .qos_capabilities = &capability,
        .qos_capability_count = 1,
        .qos_default_values = default_value,
    };

    prepare_module_context(1, 1);

    status = qos_domain_element_init(test_domain_id(0), 0, &config);

    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_element_init_defaults_at_boundaries(void)
{
    int status;
    const struct mod_qos_domain_capability capabilities[] = {
        {
            .capability = TEST_CAPABILITY_LATENCY,
            .qos_attribute_1_min = 5,
            .qos_attribute_1_max = 10,
            .name = "MINIMUM",
        },
        {
            .capability = TEST_CAPABILITY_BANDWIDTH,
            .qos_attribute_1_min = 20,
            .qos_attribute_1_max = 30,
            .name = "MAXIMUM",
        },
    };
    const uint32_t defaults[] = {
        5,
        30,
    };
    const struct mod_qos_domain_element_config config = {
        .parent_idx = UINT32_MAX,
        .qos_capabilities = capabilities,
        .qos_capability_count = FWK_ARRAY_SIZE(capabilities),
        .qos_default_values = defaults,
    };

    prepare_module_context(1, 1);

    status = qos_domain_element_init(test_domain_id(0), 0, &config);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(
        5, test_domain_ctx_table[0].agent_ctx_table[0].config_values[0]);
    TEST_ASSERT_EQUAL_UINT32(
        30, test_domain_ctx_table[0].agent_ctx_table[0].config_values[1]);
}

void test_qos_domain_element_init_all_agents_receive_defaults(void)
{
    int status;
    unsigned int agent_idx;

    prepare_module_context(1, 3);

    status = qos_domain_element_init(
        test_domain_id(0), 0, &test_domain_configs[TEST_DOMAIN_CLUSTER0]);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    for (agent_idx = 0; agent_idx < 3; agent_idx++) {
        TEST_ASSERT_EQUAL_UINT32(
            test_cluster0_defaults[0],
            test_domain_ctx_table[0]
                .agent_ctx_table[agent_idx]
                .config_values[0]);
        TEST_ASSERT_EQUAL_UINT32(
            test_cluster0_defaults[1],
            test_domain_ctx_table[0]
                .agent_ctx_table[agent_idx]
                .config_values[1]);
    }
}

void test_qos_domain_element_init_domain_specific_defaults(void)
{
    int status;

    prepare_module_context(2, 1);

    status = qos_domain_element_init(
        test_domain_id(0), 0, &test_domain_configs[TEST_DOMAIN_CLUSTER0]);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = qos_domain_element_init(
        test_domain_id(1), 1, &test_domain_configs[TEST_DOMAIN_CLUSTER1]);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    TEST_ASSERT_EQUAL_UINT32(
        test_cluster0_defaults[0],
        test_domain_ctx_table[0].agent_ctx_table[0].config_values[0]);
    TEST_ASSERT_EQUAL_UINT32(
        test_cluster1_defaults[0],
        test_domain_ctx_table[1].agent_ctx_table[0].config_values[0]);
}

/*
 * Topology and binding tests.
 */

void test_qos_domain_bind_valid_parent_relationship(void)
{
    int status;

    initialize_test_domains(1);

    status = qos_domain_bind(test_module_id(), 0);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_PTR(
        &test_domain_ctx_table[TEST_DOMAIN_ROOT],
        test_domain_ctx_table[TEST_DOMAIN_CLUSTER0].parent);
    TEST_ASSERT_EQUAL_PTR(
        &test_domain_ctx_table[TEST_DOMAIN_ROOT],
        test_domain_ctx_table[TEST_DOMAIN_CLUSTER1].parent);
}

void test_qos_domain_bind_root_domain(void)
{
    initialize_and_bind_test_domains(1);

    TEST_ASSERT_NULL(test_domain_ctx_table[TEST_DOMAIN_ROOT].parent);
}

void test_qos_domain_bind_invalid_parent(void)
{
    int status;
    const struct mod_qos_domain_element_config invalid_config = {
        .parent_idx = TEST_DOMAIN_COUNT,
        .qos_capabilities = NULL,
        .qos_capability_count = 0,
        .qos_default_values = NULL,
    };

    prepare_module_context(1, 1);

    status = qos_domain_element_init(test_domain_id(0), 0, &invalid_config);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = qos_domain_bind(test_module_id(), 0);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_qos_domain_bind_element_call_is_ignored(void)
{
    int status;

    initialize_test_domains(1);

    status = qos_domain_bind(test_domain_id(0), 0);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_NULL(test_domain_ctx_table[TEST_DOMAIN_CLUSTER0].parent);
}

void test_qos_domain_bind_nonzero_round_is_ignored(void)
{
    int status;

    initialize_test_domains(1);

    status = qos_domain_bind(test_module_id(), 1);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_NULL(test_domain_ctx_table[TEST_DOMAIN_CLUSTER0].parent);
}

/*
 * Discovery API tests.
 */

void test_qos_domain_get_parent_child(void)
{
    int status;
    fwk_id_t parent_id;

    initialize_and_bind_test_domains(1);

    status = qos_domain_get_parent_id(
        test_domain_id(TEST_DOMAIN_CLUSTER0), &parent_id);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_TRUE(
        fwk_id_is_equal(test_domain_id(TEST_DOMAIN_ROOT), parent_id));
}

void test_qos_domain_get_parent_root(void)
{
    int status;
    fwk_id_t parent_id;

    initialize_and_bind_test_domains(1);

    status =
        qos_domain_get_parent_id(test_domain_id(TEST_DOMAIN_ROOT), &parent_id);

    TEST_ASSERT_EQUAL(FWK_E_SUPPORT, status);
}

void test_qos_domain_get_parent_null_output(void)
{
    int status;

    initialize_and_bind_test_domains(1);

    status =
        qos_domain_get_parent_id(test_domain_id(TEST_DOMAIN_CLUSTER0), NULL);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_qos_domain_get_attributes(void)
{
    int status;
    struct mod_qos_domain_attributes attributes;

    initialize_test_domains(1);

    status = qos_domain_get_attributes(
        test_domain_id(TEST_DOMAIN_CLUSTER1), &attributes);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_TRUE(attributes.async_qos_config_support);
    TEST_ASSERT_FALSE(attributes.qos_only);
}

void test_qos_domain_get_attributes_null_output(void)
{
    int status;

    initialize_test_domains(1);

    status =
        qos_domain_get_attributes(test_domain_id(TEST_DOMAIN_CLUSTER0), NULL);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_qos_domain_get_capability_attributes(void)
{
    int status;
    struct mod_qos_domain_capability capability;

    initialize_test_domains(1);

    status = qos_domain_get_capability_attributes(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        TEST_CAPABILITY_BANDWIDTH,
        &capability);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(TEST_CAPABILITY_BANDWIDTH, capability.capability);
    TEST_ASSERT_EQUAL_UINT32(100, capability.qos_attribute_1);
    TEST_ASSERT_EQUAL_UINT32(20, capability.qos_attribute_1_min);
    TEST_ASSERT_EQUAL_UINT32(100, capability.qos_attribute_1_max);
    TEST_ASSERT_EQUAL_STRING("BANDWIDTH", capability.name);
}

void test_qos_domain_get_capability_attributes_unknown(void)
{
    int status;
    struct mod_qos_domain_capability capability;

    initialize_test_domains(1);

    status = qos_domain_get_capability_attributes(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        UINT32_C(0x00040001),
        &capability);

    TEST_ASSERT_EQUAL(FWK_E_SUPPORT, status);
}

void test_qos_domain_get_capability_attributes_malformed(void)
{
    int status;
    struct mod_qos_domain_capability capability;

    initialize_test_domains(1);

    status = qos_domain_get_capability_attributes(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        UINT32_C(0x01010001),
        &capability);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);

    status = qos_domain_get_capability_attributes(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        UINT32_C(0x00030001),
        &capability);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);

    status = qos_domain_get_capability_attributes(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        UINT32_C(0x00010003),
        &capability);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_get_capability_by_idx(void)
{
    int status;
    struct mod_qos_domain_capability capability;

    initialize_test_domains(1);

    status = qos_domain_get_capability_by_idx(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, &capability);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(TEST_CAPABILITY_LATENCY, capability.capability);
    TEST_ASSERT_EQUAL_STRING("LATENCY", capability.name);
}

void test_qos_domain_get_capability_by_idx_equal_count(void)
{
    int status;
    struct mod_qos_domain_capability capability;

    initialize_test_domains(1);

    status = qos_domain_get_capability_by_idx(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        FWK_ARRAY_SIZE(test_capabilities),
        &capability);

    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_get_capability_subtypes(void)
{
    int status;
    uint32_t capability_subtypes;

    initialize_test_domains(1);

    status = qos_domain_get_capability_subtypes(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 1U, &capability_subtypes);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(1U, capability_subtypes);
}

void test_qos_domain_get_capability_subtypes_malformed(void)
{
    int status;
    uint32_t capability_subtypes;

    initialize_test_domains(1);

    status = qos_domain_get_capability_subtypes(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        SCMI_PERF_QOS_CAPABILITY_TYPE_RESERVED_MASK,
        &capability_subtypes);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);

    status = qos_domain_get_capability_subtypes(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0U, &capability_subtypes);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);

    status = qos_domain_get_capability_subtypes(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 3U, &capability_subtypes);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_get_capability_subtypes_unsupported(void)
{
    int status;
    uint32_t capability_subtypes;

    initialize_test_domains(1);

    status = qos_domain_get_capability_subtypes(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 4U, &capability_subtypes);

    TEST_ASSERT_EQUAL(FWK_E_SUPPORT, status);
    TEST_ASSERT_EQUAL_UINT32(0U, capability_subtypes);
}

void test_qos_domain_get_capability_subtypes_without_subtype(void)
{
    int status;
    uint32_t capability_subtypes;
    static const struct mod_qos_domain_capability capability = {
        .capability = UINT32_C(0x00040000),
    };
    static const struct mod_qos_domain_element_config domain_config = {
        .qos_capabilities = &capability,
        .qos_capability_count = 1U,
    };

    initialize_test_domains(1);
    test_domain_ctx_table[TEST_DOMAIN_CLUSTER0].domain_config = &domain_config;

    status = qos_domain_get_capability_subtypes(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 4U, &capability_subtypes);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(0U, capability_subtypes);
}

/*
 * Runtime configuration tests.
 */

void test_qos_domain_get_config_returns_default(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(1);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_LATENCY,
        &qos_value);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(test_cluster0_defaults[0], qos_value);
}

void test_qos_domain_set_get_config(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(1);

    status = qos_domain_set_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, TEST_CAPABILITY_LATENCY, 7);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_LATENCY,
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(7, qos_value);
}

void test_qos_domain_set_config_at_boundaries(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(1);

    status = qos_domain_set_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, TEST_CAPABILITY_LATENCY, 0);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = qos_domain_set_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_BANDWIDTH,
        100);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_LATENCY,
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(0, qos_value);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_BANDWIDTH,
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(100, qos_value);
}

void test_qos_domain_set_config_below_minimum(void)
{
    int status;

    initialize_test_domains(1);

    status = qos_domain_set_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, TEST_CAPABILITY_BANDWIDTH, 19);

    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_set_config_above_maximum(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(1);

    status = qos_domain_set_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, TEST_CAPABILITY_LATENCY, 11);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_LATENCY,
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(10, qos_value);

    status = qos_domain_set_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_BANDWIDTH,
        101);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_BANDWIDTH,
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(100, qos_value);
}

void test_qos_domain_set_failure_preserves_old_value(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(1);

    status = qos_domain_set_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, TEST_CAPABILITY_LATENCY, 7);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = qos_domain_set_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_LATENCY,
        UINT32_MAX);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_LATENCY,
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(7, qos_value);
}

void test_qos_domain_set_config_invalid_agent(void)
{
    int status;

    initialize_test_domains(1);

    status = qos_domain_set_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 1, TEST_CAPABILITY_LATENCY, 7);

    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_get_config_invalid_agent(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(1);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        1,
        TEST_CAPABILITY_LATENCY,
        &qos_value);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_qos_domain_set_config_unknown_capability(void)
{
    int status;

    initialize_test_domains(1);

    status = qos_domain_set_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, UINT32_C(0x00040001), 1);

    TEST_ASSERT_EQUAL(FWK_E_SUPPORT, status);
}

void test_qos_domain_set_config_reserved_type_bits(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(1);

    status = qos_domain_set_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, TEST_CAPABILITY_LATENCY, 7);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = qos_domain_set_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, UINT32_C(0x01010001), 1);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_LATENCY,
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(7, qos_value);
}

void test_qos_domain_set_config_reserved_subtype_bits(void)
{
    int status;

    initialize_test_domains(1);

    status = qos_domain_set_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, UINT32_C(0x00010101), 1);

    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_set_config_requires_one_type(void)
{
    int status;

    initialize_test_domains(1);

    status = qos_domain_set_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, UINT32_C(0x00000001), 1);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);

    status = qos_domain_set_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, UINT32_C(0x00030001), 1);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_set_config_allows_at_most_one_subtype(void)
{
    int status;

    initialize_test_domains(1);

    status = qos_domain_set_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, UINT32_C(0x00010003), 1);

    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_get_config_unknown_capability(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(1);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        UINT32_C(0x00040001),
        &qos_value);

    TEST_ASSERT_EQUAL(FWK_E_SUPPORT, status);
}

void test_qos_domain_get_config_malformed_capability(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(1);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        UINT32_C(0x01010001),
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        UINT32_C(0x00030001),
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        UINT32_C(0x00010003),
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_E_RANGE, status);
}

void test_qos_domain_get_config_null_output(void)
{
    int status;

    initialize_test_domains(1);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, TEST_CAPABILITY_LATENCY, NULL);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_qos_domain_per_agent_isolation(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(2);

    status = qos_domain_set_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, TEST_CAPABILITY_LATENCY, 7);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_LATENCY,
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(7, qos_value);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        1,
        TEST_CAPABILITY_LATENCY,
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(test_cluster0_defaults[0], qos_value);
}

void test_qos_domain_per_domain_isolation(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(1);

    status = qos_domain_set_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, TEST_CAPABILITY_LATENCY, 7);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER1),
        0,
        TEST_CAPABILITY_LATENCY,
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(test_cluster1_defaults[0], qos_value);
}

void test_qos_domain_per_capability_isolation(void)
{
    int status;
    uint32_t qos_value;

    initialize_test_domains(1);

    status = qos_domain_set_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0), 0, TEST_CAPABILITY_LATENCY, 7);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    status = qos_domain_get_config(
        test_domain_id(TEST_DOMAIN_CLUSTER0),
        0,
        TEST_CAPABILITY_BANDWIDTH,
        &qos_value);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(test_cluster0_defaults[1], qos_value);
}

void test_qos_domain_reset_domain_isolated(void)
{
    uint32_t value;

    initialize_test_domains(2);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0,
            TEST_CAPABILITY_LATENCY,
            7));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            1,
            TEST_CAPABILITY_LATENCY,
            8));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            test_domain_id(TEST_DOMAIN_CLUSTER1),
            0,
            TEST_CAPABILITY_LATENCY,
            9));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0,
            TEST_CAPABILITY_BANDWIDTH,
            80));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_reset_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0,
            TEST_CAPABILITY_LATENCY,
            MOD_SCMI_PERF_QOS_RESET_SCOPE_DOMAIN));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0,
            TEST_CAPABILITY_LATENCY,
            &value));
    TEST_ASSERT_EQUAL_UINT32(test_cluster0_defaults[0], value);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            1,
            TEST_CAPABILITY_LATENCY,
            &value));
    TEST_ASSERT_EQUAL_UINT32(8, value);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER1),
            0,
            TEST_CAPABILITY_LATENCY,
            &value));
    TEST_ASSERT_EQUAL_UINT32(9, value);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0,
            TEST_CAPABILITY_BANDWIDTH,
            &value));
    TEST_ASSERT_EQUAL_UINT32(80, value);
}

void test_qos_domain_reset_siblings(void)
{
    uint32_t value;

    initialize_and_bind_test_domains(2);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0,
            TEST_CAPABILITY_LATENCY,
            7));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            test_domain_id(TEST_DOMAIN_CLUSTER1),
            0,
            TEST_CAPABILITY_LATENCY,
            8));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            test_domain_id(TEST_DOMAIN_CLUSTER1),
            1,
            TEST_CAPABILITY_LATENCY,
            9));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_reset_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0,
            TEST_CAPABILITY_LATENCY,
            MOD_SCMI_PERF_QOS_RESET_SCOPE_SIBLING));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0,
            TEST_CAPABILITY_LATENCY,
            &value));
    TEST_ASSERT_EQUAL_UINT32(test_cluster0_defaults[0], value);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER1),
            0,
            TEST_CAPABILITY_LATENCY,
            &value));
    TEST_ASSERT_EQUAL_UINT32(test_cluster1_defaults[0], value);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER1),
            1,
            TEST_CAPABILITY_LATENCY,
            &value));
    TEST_ASSERT_EQUAL_UINT32(9, value);
}

void test_qos_domain_reset_sibling_without_parent(void)
{
    uint32_t value;
    const struct mod_qos_domain_element_config config = {
        .parent_idx = UINT32_MAX,
        .qos_capabilities = test_capabilities,
        .qos_capability_count = FWK_ARRAY_SIZE(test_capabilities),
        .qos_default_values = test_cluster0_defaults,
    };

    prepare_module_context(1U, 1U);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, qos_domain_element_init(test_domain_id(0U), 0U, &config));
    TEST_ASSERT_EQUAL(FWK_SUCCESS, qos_domain_bind(test_module_id(), 0U));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            test_domain_id(0U), 0U, TEST_CAPABILITY_LATENCY, 7U));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_reset_config(
            test_domain_id(0U),
            0U,
            TEST_CAPABILITY_LATENCY,
            MOD_SCMI_PERF_QOS_RESET_SCOPE_SIBLING));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(0U), 0U, TEST_CAPABILITY_LATENCY, &value));
    TEST_ASSERT_EQUAL_UINT32(test_cluster0_defaults[0], value);
}

void test_qos_domain_rejects_foreign_module_element(void)
{
    struct qos_domain_ctx *domain_ctx;
    fwk_id_t foreign_domain_id =
        FWK_ID_ELEMENT_INIT(TEST_OTHER_MODULE_IDX, TEST_DOMAIN_CLUSTER0);

    initialize_test_domains(1U);

    TEST_ASSERT_EQUAL(
        FWK_E_PARAM, qos_domain_get_ctx(foreign_domain_id, &domain_ctx));
}

void test_qos_domain_reset_platform(void)
{
    uint32_t value;

    initialize_and_bind_test_domains(2);

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0,
            TEST_CAPABILITY_LATENCY,
            7));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            test_domain_id(TEST_DOMAIN_CLUSTER1),
            0,
            TEST_CAPABILITY_LATENCY,
            8));
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_set_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            1,
            TEST_CAPABILITY_LATENCY,
            9));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_reset_config(
            FWK_ID_NONE,
            0,
            TEST_CAPABILITY_LATENCY,
            MOD_SCMI_PERF_QOS_RESET_SCOPE_PLATFORM));

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0,
            TEST_CAPABILITY_LATENCY,
            &value));
    TEST_ASSERT_EQUAL_UINT32(test_cluster0_defaults[0], value);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER1),
            0,
            TEST_CAPABILITY_LATENCY,
            &value));
    TEST_ASSERT_EQUAL_UINT32(test_cluster1_defaults[0], value);
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS,
        qos_domain_get_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            1,
            TEST_CAPABILITY_LATENCY,
            &value));
    TEST_ASSERT_EQUAL_UINT32(9, value);
}

void test_qos_domain_reset_validation(void)
{
    initialize_and_bind_test_domains(1);

    TEST_ASSERT_EQUAL(
        FWK_E_RANGE,
        qos_domain_reset_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            1,
            TEST_CAPABILITY_LATENCY,
            MOD_SCMI_PERF_QOS_RESET_SCOPE_DOMAIN));
    TEST_ASSERT_EQUAL(
        FWK_E_RANGE,
        qos_domain_reset_config(
            test_domain_id(TEST_DOMAIN_CLUSTER0),
            0,
            UINT32_C(0x00030001),
            MOD_SCMI_PERF_QOS_RESET_SCOPE_DOMAIN));
    TEST_ASSERT_EQUAL(
        FWK_E_SUPPORT,
        qos_domain_reset_config(
            FWK_ID_NONE,
            0,
            UINT32_C(0x00040001),
            MOD_SCMI_PERF_QOS_RESET_SCOPE_PLATFORM));
    TEST_ASSERT_EQUAL(
        FWK_E_SUPPORT,
        qos_domain_reset_config(
            test_domain_id(TEST_DOMAIN_ROOT),
            0,
            TEST_CAPABILITY_LATENCY,
            MOD_SCMI_PERF_QOS_RESET_SCOPE_SIBLING));
}

/*
 * API binding tests.
 */

void test_qos_domain_bind_request_discovery_api(void)
{
    int status;
    const void *api = NULL;
    fwk_id_t source_id = FWK_ID_MODULE_INIT(TEST_OTHER_MODULE_IDX);
    fwk_id_t api_id = FWK_ID_API_INIT(
        TEST_MODULE_IDX, MOD_SCMI_PERF_QOS_DOMAIN_API_IDX_DISCOVERY);

    status = qos_domain_process_bind_request(
        source_id, test_module_id(), api_id, &api);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_PTR(&qos_domain_discovery_api, api);
}

void test_qos_domain_bind_request_configuration_api(void)
{
    int status;
    const void *api = NULL;
    fwk_id_t source_id = FWK_ID_MODULE_INIT(TEST_OTHER_MODULE_IDX);
    fwk_id_t api_id = FWK_ID_API_INIT(
        TEST_MODULE_IDX, MOD_SCMI_PERF_QOS_DOMAIN_API_IDX_CONFIGURATION);

    status = qos_domain_process_bind_request(
        source_id, test_module_id(), api_id, &api);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL_PTR(&qos_domain_configuration_api, api);
}

void test_qos_domain_bind_request_unknown_api(void)
{
    int status;
    const void *api = NULL;
    fwk_id_t source_id = FWK_ID_MODULE_INIT(TEST_OTHER_MODULE_IDX);
    fwk_id_t api_id = FWK_ID_API_INIT(
        TEST_MODULE_IDX, MOD_SCMI_PERF_QOS_DOMAIN_API_IDX_COUNT);

    status = qos_domain_process_bind_request(
        source_id, test_module_id(), api_id, &api);

    TEST_ASSERT_EQUAL(FWK_E_SUPPORT, status);
}

void test_qos_domain_bind_request_element_target(void)
{
    int status;
    const void *api = NULL;
    fwk_id_t source_id = FWK_ID_MODULE_INIT(TEST_OTHER_MODULE_IDX);
    fwk_id_t api_id = FWK_ID_API_INIT(
        TEST_MODULE_IDX, MOD_SCMI_PERF_QOS_DOMAIN_API_IDX_DISCOVERY);

    status = qos_domain_process_bind_request(
        source_id, test_domain_id(0), api_id, &api);

    TEST_ASSERT_EQUAL(FWK_E_SUPPORT, status);
}

void test_qos_domain_bind_request_null_output(void)
{
    int status;
    fwk_id_t source_id = FWK_ID_MODULE_INIT(TEST_OTHER_MODULE_IDX);
    fwk_id_t api_id = FWK_ID_API_INIT(
        TEST_MODULE_IDX, MOD_SCMI_PERF_QOS_DOMAIN_API_IDX_DISCOVERY);

    status = qos_domain_process_bind_request(
        source_id, test_module_id(), api_id, NULL);

    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_qos_domain_public_module_descriptor(void)
{
    TEST_ASSERT_EQUAL(
        FWK_MODULE_TYPE_SERVICE, module_scmi_perf_qos_domain.type);
    TEST_ASSERT_EQUAL_UINT32(
        MOD_SCMI_PERF_QOS_DOMAIN_API_IDX_COUNT,
        module_scmi_perf_qos_domain.api_count);
    TEST_ASSERT_EQUAL_PTR(qos_domain_init, module_scmi_perf_qos_domain.init);
    TEST_ASSERT_EQUAL_PTR(
        qos_domain_element_init, module_scmi_perf_qos_domain.element_init);
    TEST_ASSERT_EQUAL_PTR(qos_domain_bind, module_scmi_perf_qos_domain.bind);
    TEST_ASSERT_EQUAL_PTR(
        qos_domain_process_bind_request,
        module_scmi_perf_qos_domain.process_bind_request);
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_qos_domain_init_null_config);
    RUN_TEST(test_qos_domain_init_agent_count_above_max);
    RUN_TEST(test_qos_domain_init_allocation_failure);
    RUN_TEST(test_qos_domain_init_success);

    RUN_TEST(test_qos_domain_element_init_null_config);
    RUN_TEST(test_qos_domain_element_init_index_equal_count);
    RUN_TEST(test_qos_domain_element_init_capabilities_null);
    RUN_TEST(test_qos_domain_element_init_defaults_null);
    RUN_TEST(test_qos_domain_element_init_capability_count_above_max);
    RUN_TEST(test_qos_domain_element_init_topology_only);
    RUN_TEST(test_qos_domain_element_init_default_below_minimum);
    RUN_TEST(test_qos_domain_element_init_default_above_maximum);
    RUN_TEST(test_qos_domain_element_init_defaults_at_boundaries);
    RUN_TEST(test_qos_domain_element_init_all_agents_receive_defaults);
    RUN_TEST(test_qos_domain_element_init_domain_specific_defaults);

    RUN_TEST(test_qos_domain_bind_valid_parent_relationship);
    RUN_TEST(test_qos_domain_bind_root_domain);
    RUN_TEST(test_qos_domain_bind_invalid_parent);
    RUN_TEST(test_qos_domain_bind_element_call_is_ignored);
    RUN_TEST(test_qos_domain_bind_nonzero_round_is_ignored);

    RUN_TEST(test_qos_domain_get_parent_child);
    RUN_TEST(test_qos_domain_get_parent_root);
    RUN_TEST(test_qos_domain_get_parent_null_output);
    RUN_TEST(test_qos_domain_get_attributes);
    RUN_TEST(test_qos_domain_get_attributes_null_output);
    RUN_TEST(test_qos_domain_get_capability_attributes);
    RUN_TEST(test_qos_domain_get_capability_attributes_unknown);
    RUN_TEST(test_qos_domain_get_capability_attributes_malformed);
    RUN_TEST(test_qos_domain_get_capability_by_idx);
    RUN_TEST(test_qos_domain_get_capability_by_idx_equal_count);
    RUN_TEST(test_qos_domain_get_capability_subtypes);
    RUN_TEST(test_qos_domain_get_capability_subtypes_malformed);
    RUN_TEST(test_qos_domain_get_capability_subtypes_unsupported);
    RUN_TEST(test_qos_domain_get_capability_subtypes_without_subtype);

    RUN_TEST(test_qos_domain_get_config_returns_default);
    RUN_TEST(test_qos_domain_set_get_config);
    RUN_TEST(test_qos_domain_set_config_at_boundaries);
    RUN_TEST(test_qos_domain_set_config_below_minimum);
    RUN_TEST(test_qos_domain_set_config_above_maximum);
    RUN_TEST(test_qos_domain_set_failure_preserves_old_value);
    RUN_TEST(test_qos_domain_set_config_invalid_agent);
    RUN_TEST(test_qos_domain_set_config_reserved_type_bits);
    RUN_TEST(test_qos_domain_set_config_reserved_subtype_bits);
    RUN_TEST(test_qos_domain_set_config_requires_one_type);
    RUN_TEST(test_qos_domain_set_config_allows_at_most_one_subtype);
    RUN_TEST(test_qos_domain_get_config_invalid_agent);
    RUN_TEST(test_qos_domain_set_config_unknown_capability);
    RUN_TEST(test_qos_domain_get_config_unknown_capability);
    RUN_TEST(test_qos_domain_get_config_malformed_capability);
    RUN_TEST(test_qos_domain_get_config_null_output);
    RUN_TEST(test_qos_domain_per_agent_isolation);
    RUN_TEST(test_qos_domain_per_domain_isolation);
    RUN_TEST(test_qos_domain_per_capability_isolation);
    RUN_TEST(test_qos_domain_reset_domain_isolated);
    RUN_TEST(test_qos_domain_reset_siblings);
    RUN_TEST(test_qos_domain_reset_sibling_without_parent);
    RUN_TEST(test_qos_domain_rejects_foreign_module_element);
    RUN_TEST(test_qos_domain_reset_platform);
    RUN_TEST(test_qos_domain_reset_validation);
    RUN_TEST(test_qos_domain_bind_request_discovery_api);
    RUN_TEST(test_qos_domain_bind_request_configuration_api);
    RUN_TEST(test_qos_domain_bind_request_unknown_api);
    RUN_TEST(test_qos_domain_bind_request_element_target);
    RUN_TEST(test_qos_domain_bind_request_null_output);
    RUN_TEST(test_qos_domain_public_module_descriptor);

    return UNITY_END();
}
