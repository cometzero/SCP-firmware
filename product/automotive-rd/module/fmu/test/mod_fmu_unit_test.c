/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "scp_unity.h"
#include "unity.h"

#include <Mockfwk_interrupt.h>
#include <Mockfwk_module.h>
#include <Mockfwk_notification.h>

#include <fwk_macros.h>
#include <fwk_mm.h>
#include <fwk_string.h>

#include UNIT_TEST_SRC
#include <config_fmu.h>
#include <control/internal/fmu_control_driver.h>
#include <control/mod_fmu_control.h>

#include <mod_fmu.h>

static bool fault_pending[SCP_FMU_COUNT];
static bool fault_reasserted[SCP_FMU_COUNT];
static unsigned int fault_node[SCP_FMU_COUNT];
static unsigned int ack_order[FMU_MAX_TREE_DEPTH];
static size_t ack_count;
static unsigned int prepare_hardware_call_count;
static int prepare_hardware_status;
static unsigned int set_enabled_call_count;
static bool last_enabled_state;
static unsigned int is_fault_masked_call_count;
static int is_fault_masked_status;
static bool policy_masked;
static const struct mod_fmu_fault *last_policy_fault;
static int snapshot_status;
static bool snapshot_busy;
static unsigned int snapshot_call_count;
static struct mod_fmu_fault_notification_params last_snapshot_params;

static int take_ras_snapshot(
    struct mod_fmu_fault_notification_params *params,
    bool *proc_in_progress)
{
    snapshot_call_count++;
    last_snapshot_params = *params;
    *proc_in_progress = snapshot_busy;

    return snapshot_status;
}

static const struct mod_ras_api test_ras_api = {
    .take_snapshot_and_clear_status = take_ras_snapshot,
};

static int prepare_hardware(void)
{
    prepare_hardware_call_count++;
    return prepare_hardware_status;
}

static int is_fault_masked(const struct mod_fmu_fault *fault, bool *masked)
{
    is_fault_masked_call_count++;
    last_policy_fault = fault;
    *masked = policy_masked;

    return is_fault_masked_status;
}

static int timer_wait(
    fwk_id_t dev_id,
    uint32_t microseconds,
    bool (*condition)(void *),
    void *data)
{
    return condition(data) ? FWK_SUCCESS : FWK_E_TIMEOUT;
}

static const struct mod_timer_api test_timer_api = {
    .wait = timer_wait,
};

static unsigned int get_device_idx(const struct mod_fmu_dev_config *config)
{
    unsigned int device_idx;

    for (device_idx = 0; device_idx < SCP_FMU_COUNT; device_idx++) {
        if (fmu_devices[device_idx].data == config) {
            return device_idx;
        }
    }

    return MOD_FMU_PARENT_NONE;
}

static int32_t system_fault_peek(
    const struct mod_fmu_dev_config *config,
    unsigned int *node_idx,
    bool *fault_is_pending)
{
    unsigned int device_idx = get_device_idx(config);

    if ((device_idx == MOD_FMU_PARENT_NONE) || !fault_pending[device_idx]) {
        *fault_is_pending = false;
        return FWK_SUCCESS;
    }

    *node_idx = fault_node[device_idx];
    *fault_is_pending = true;
    return FWK_SUCCESS;
}

static int32_t system_fault_ack(
    const struct mod_fmu_dev_config *config,
    struct mod_fmu_fault *fault,
    unsigned int node_idx)
{
    unsigned int device_idx = get_device_idx(config);

    fault_pending[device_idx] = fault_reasserted[device_idx];
    if (ack_count < FWK_ARRAY_SIZE(ack_order)) {
        ack_order[ack_count] = device_idx;
    }
    ack_count++;

    fault->node_idx = node_idx;
    fault->sm_idx = 17;

    return FWK_SUCCESS;
}

static uint8_t s_threshold;

static int system_get_threshold(
    const struct mod_fmu_dev_config *config,
    uint16_t node_idx,
    uint8_t *threshold)
{
    *threshold = s_threshold;
    return FWK_SUCCESS;
}

static int system_set_threshold(
    const struct mod_fmu_dev_config *config,
    uint16_t node_idx,
    uint8_t threshold)
{
    s_threshold = threshold;
    return FWK_SUCCESS;
}

static int system_set_enabled(
    const struct mod_fmu_dev_config *config,
    const struct mod_fmu_fault *fault,
    bool enabled)
{
    set_enabled_call_count++;
    last_enabled_state = enabled;

    return FWK_SUCCESS;
}

static const struct fmu_control_driver system_control_driver = {
    .set_enabled = system_set_enabled,
    .get_threshold = system_get_threshold,
    .set_threshold = system_set_threshold,
};

const struct fmu_control_driver *const fmu_control_drivers[SCP_FMU_COUNT] = {
    [SCP_FMU_ROOT] = &system_control_driver,
    [SCP_FMU_1] = &system_control_driver,
};

const size_t fmu_control_driver_count = FWK_ARRAY_SIZE(fmu_control_drivers);

struct mod_fmu_impl_api mod_fmu_system_api = {
    .fault_peek = system_fault_peek,
    .fault_ack = system_fault_ack,
};

struct mod_fmu_impl_api mod_fmu_gic_api = { 0 };
struct mod_fmu_impl_api mod_fmu_mhu320_api = { 0 };
struct mod_fmu_impl_api mod_ni710ae_fmu_api = { 0 };

void setUp(void)
{
    fwk_str_memset(fault_pending, 0, sizeof(fault_pending));
    fwk_str_memset(fault_reasserted, 0, sizeof(fault_reasserted));
    fwk_str_memset(fault_node, 0, sizeof(fault_node));
    fwk_str_memset(ack_order, 0, sizeof(ack_order));
    ack_count = 0;
    prepare_hardware_call_count = 0;
    prepare_hardware_status = FWK_SUCCESS;
    set_enabled_call_count = 0;
    last_enabled_state = false;
    is_fault_masked_call_count = 0;
    is_fault_masked_status = FWK_SUCCESS;
    policy_masked = false;
    last_policy_fault = NULL;
    snapshot_status = FWK_SUCCESS;
    snapshot_busy = false;
    snapshot_call_count = 0;
    fwk_str_memset(&last_snapshot_params, 0, sizeof(last_snapshot_params));
    ((struct mod_fmu_config *)config_fmu.data)->interrupts = fmu_interrupts;
    ((struct mod_fmu_config *)config_fmu.data)->interrupt_count =
        FWK_ARRAY_SIZE(fmu_interrupts);
    ((struct mod_fmu_config *)config_fmu.data)->prepare_hardware = NULL;
    ((struct mod_fmu_config *)config_fmu.data)->is_fault_masked = NULL;
    ctx.ras_api = NULL;
    ctx.timer_api = &test_timer_api;
}

void tearDown(void)
{
    /* Do nothing */
}

void test_fmu_init(void)
{
    int status;

    status = fmu_init(fwk_module_id_fmu, SCP_FMU_COUNT, config_fmu.data);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    TEST_ASSERT_EQUAL(SCP_FMU_COUNT, ctx.num_devices);
}

void test_fmu_device_init(void)
{
    int status;
    unsigned int idx;
    fwk_id_t element_id;

    for (idx = 0; idx < SCP_FMU_COUNT; idx++) {
        element_id = FWK_ID_ELEMENT(FWK_MODULE_IDX_FMU, idx);
        status = fmu_device_init(element_id, 0, fmu_devices[idx].data);
        TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

        TEST_ASSERT_EQUAL(fmu_devices[idx].data, ctx.device_config[idx]);
    }
}

void test_fmu_find_next_device_for_independent_outputs(void)
{
    enum mod_fmu_output_type signal_type;

    TEST_ASSERT_EQUAL(SCP_FMU_2, find_next_fmu(SCP_FMU_ROOT, 2, &signal_type));
    TEST_ASSERT_EQUAL(MOD_FMU_OUTPUT_CRI, signal_type);
    TEST_ASSERT_EQUAL(SCP_FMU_2, find_next_fmu(SCP_FMU_ROOT, 3, &signal_type));
    TEST_ASSERT_EQUAL(MOD_FMU_OUTPUT_FHI, signal_type);
    TEST_ASSERT_EQUAL(SCP_FMU_2, find_next_fmu(SCP_FMU_ROOT, 4, &signal_type));
    TEST_ASSERT_EQUAL(MOD_FMU_OUTPUT_ERI, signal_type);
}

void test_fmu_discover_fault_path(void)
{
    struct fmu_fault_path path = { 0 };
    bool fault_found;
    int status;

    fault_pending[SCP_FMU_ROOT] = true;
    fault_node[SCP_FMU_ROOT] = 4;
    fault_pending[SCP_FMU_2] = true;
    fault_node[SCP_FMU_2] = 33;

    status = discover_fault_path(&path, MOD_FMU_OUTPUT_FHI, &fault_found);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_TRUE(fault_found);
    TEST_ASSERT_EQUAL(2, path.length);
    TEST_ASSERT_EQUAL(SCP_FMU_ROOT, path.entries[0].device_idx);
    TEST_ASSERT_EQUAL(4, path.entries[0].node_idx);
    TEST_ASSERT_EQUAL(MOD_FMU_OUTPUT_FHI, path.entries[0].signal_type);
    TEST_ASSERT_EQUAL(SCP_FMU_2, path.entries[1].device_idx);
    TEST_ASSERT_EQUAL(33, path.entries[1].node_idx);
    TEST_ASSERT_EQUAL(MOD_FMU_OUTPUT_ERI, path.entries[1].signal_type);
}

void test_fmu_acknowledge_fault_path_leaf_to_root(void)
{
    struct mod_fmu_fault fault = { 0 };
    int status;
    const struct fmu_fault_path path = {
        .entries = {
            { .device_idx = SCP_FMU_ROOT, .node_idx = 2 },
            { .device_idx = SCP_FMU_2, .node_idx = 33 },
        },
        .length = 2,
    };

    fault_pending[SCP_FMU_ROOT] = true;
    fault_pending[SCP_FMU_2] = true;

    status = acknowledge_fault_path(&path, &fault);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    TEST_ASSERT_EQUAL(2, ack_count);
    TEST_ASSERT_EQUAL(SCP_FMU_2, ack_order[0]);
    TEST_ASSERT_EQUAL(SCP_FMU_ROOT, ack_order[1]);
    TEST_ASSERT_EQUAL(SCP_FMU_2, fault.device_idx);
    TEST_ASSERT_EQUAL(33, fault.node_idx);
    TEST_ASSERT_EQUAL(17, fault.sm_idx);
}

void test_fmu_start(void)
{
    int status;

    fwk_module_get_data_ExpectAndReturn(fwk_module_id_fmu, config_fmu.data);

    fwk_interrupt_set_isr_ExpectAndReturn(12, fmu_isr_cri, FWK_SUCCESS);
    fwk_interrupt_set_isr_ExpectAndReturn(13, fmu_isr_fhi, FWK_SUCCESS);
    fwk_interrupt_set_isr_ExpectAndReturn(14, fmu_isr_eri, FWK_SUCCESS);
    fwk_interrupt_enable_ExpectAndReturn(12, FWK_SUCCESS);
    fwk_interrupt_enable_ExpectAndReturn(13, FWK_SUCCESS);
    fwk_interrupt_enable_ExpectAndReturn(14, FWK_SUCCESS);

    status = fmu_start(fwk_module_id_fmu);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
}

void test_fmu_start_rejects_missing_config(void)
{
    int status;

    fwk_module_get_data_ExpectAndReturn(fwk_module_id_fmu, NULL);

    status = fmu_start(fwk_module_id_fmu);
    TEST_ASSERT_EQUAL(FWK_E_DATA, status);
}

void test_fmu_start_rejects_missing_interrupt_table(void)
{
    int status;

    ((struct mod_fmu_config *)config_fmu.data)->interrupts = NULL;
    fwk_module_get_data_ExpectAndReturn(fwk_module_id_fmu, config_fmu.data);

    status = fmu_start(fwk_module_id_fmu);
    TEST_ASSERT_EQUAL(FWK_E_PARAM, status);
}

void test_fmu_start_prepares_hardware(void)
{
    int status;

    ((struct mod_fmu_config *)config_fmu.data)->prepare_hardware =
        prepare_hardware;
    fwk_module_get_data_ExpectAndReturn(fwk_module_id_fmu, config_fmu.data);

    fwk_interrupt_set_isr_ExpectAndReturn(12, fmu_isr_cri, FWK_SUCCESS);
    fwk_interrupt_set_isr_ExpectAndReturn(13, fmu_isr_fhi, FWK_SUCCESS);
    fwk_interrupt_set_isr_ExpectAndReturn(14, fmu_isr_eri, FWK_SUCCESS);
    fwk_interrupt_enable_ExpectAndReturn(12, FWK_SUCCESS);
    fwk_interrupt_enable_ExpectAndReturn(13, FWK_SUCCESS);
    fwk_interrupt_enable_ExpectAndReturn(14, FWK_SUCCESS);

    status = fmu_start(fwk_module_id_fmu);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(1, prepare_hardware_call_count);
}

void test_fmu_start_propagates_prepare_failure(void)
{
    int status;

    prepare_hardware_status = FWK_E_DEVICE;
    ((struct mod_fmu_config *)config_fmu.data)->prepare_hardware =
        prepare_hardware;
    fwk_module_get_data_ExpectAndReturn(fwk_module_id_fmu, config_fmu.data);

    status = fmu_start(fwk_module_id_fmu);
    TEST_ASSERT_EQUAL(FWK_E_DEVICE, status);
    TEST_ASSERT_EQUAL(1, prepare_hardware_call_count);
}

void test_fmu_wait_for_transaction(void)
{
    volatile uint32_t status;

    status = 0;
    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, fmu_wait_for_transaction(&status, "test FMU"));

    status = FMU_STATUS_BUSY_MASK;
    TEST_ASSERT_EQUAL(
        FWK_E_TIMEOUT, fmu_wait_for_transaction(&status, "test FMU"));

    status = FMU_STATUS_TIMEOUT_MASK;
    TEST_ASSERT_EQUAL(
        FWK_E_TIMEOUT, fmu_wait_for_transaction(&status, "test FMU"));

    status = FMU_STATUS_BLKID_PWROFF_MASK;
    TEST_ASSERT_EQUAL(
        FWK_E_DEVICE, fmu_wait_for_transaction(&status, "test FMU"));

    status = FMU_STATUS_BLKID_ERR_MASK;
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM, fmu_wait_for_transaction(&status, "test FMU"));

    status = FMU_STATUS_PROTID_ERR_MASK;
    TEST_ASSERT_EQUAL(
        FWK_E_PARAM, fmu_wait_for_transaction(&status, "test FMU"));
}

void test_fmu_isr(void)
{
    struct fwk_event event = { 0 };
    struct mod_fmu_fault_notification_params *params;

    event.id = mod_fmu_notification_id_fault;
    event.source_id = fwk_module_id_fmu;
    params = (struct mod_fmu_fault_notification_params *)event.params;
    params->signal_type = MOD_FMU_OUTPUT_CRI;
    params->fault.device_idx = 0;
    params->fault.node_idx = 33;
    params->fault.sm_idx = 17;
    fwk_notification_notify_ExpectAndReturn(&event, NULL, FWK_SUCCESS);
    fwk_notification_notify_IgnoreArg_count();
    fault_pending[SCP_FMU_ROOT] = true;
    fault_node[SCP_FMU_ROOT] = 33;
    fmu_isr(MOD_FMU_OUTPUT_CRI);
}

void test_fmu_snapshot_success_sends_notification(void)
{
    bool fault_processed = false;
    struct fwk_event event = {
        .id = mod_fmu_notification_id_fault,
        .source_id = fwk_module_id_fmu,
    };
    struct mod_fmu_fault_notification_params *params =
        (struct mod_fmu_fault_notification_params *)event.params;

    params->signal_type = MOD_FMU_OUTPUT_FHI;
    params->fault.device_idx = SCP_FMU_ROOT;
    params->fault.node_idx = 33;
    params->fault.sm_idx = 17;
    ctx.ras_api = &test_ras_api;
    fault_pending[SCP_FMU_ROOT] = true;
    fault_node[SCP_FMU_ROOT] = 33;
    fwk_notification_notify_ExpectAndReturn(&event, NULL, FWK_SUCCESS);
    fwk_notification_notify_IgnoreArg_count();

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, process_next_fault(MOD_FMU_OUTPUT_FHI, &fault_processed));
    Mockfwk_notification_Verify();

    TEST_ASSERT_TRUE(fault_processed);
    TEST_ASSERT_EQUAL(1, snapshot_call_count);
    TEST_ASSERT_EQUAL(MOD_FMU_OUTPUT_FHI, last_snapshot_params.signal_type);
    TEST_ASSERT_EQUAL(SCP_FMU_ROOT, last_snapshot_params.fault.device_idx);
    TEST_ASSERT_EQUAL(33, last_snapshot_params.fault.node_idx);
    TEST_ASSERT_EQUAL(17, last_snapshot_params.fault.sm_idx);
}

void test_fmu_snapshot_error_skips_notification(void)
{
    bool fault_processed = true;

    ctx.ras_api = &test_ras_api;
    snapshot_status = FWK_E_STATE;
    fault_pending[SCP_FMU_ROOT] = true;
    fault_node[SCP_FMU_ROOT] = 33;

    TEST_ASSERT_EQUAL(
        FWK_E_STATE, process_next_fault(MOD_FMU_OUTPUT_FHI, &fault_processed));

    TEST_ASSERT_FALSE(fault_processed);
    TEST_ASSERT_EQUAL(1, snapshot_call_count);
}

void test_fmu_snapshot_busy_skips_notification(void)
{
    bool fault_processed = true;

    ctx.ras_api = &test_ras_api;
    snapshot_busy = true;
    fault_pending[SCP_FMU_ROOT] = true;
    fault_node[SCP_FMU_ROOT] = 33;

    TEST_ASSERT_EQUAL(
        FWK_E_BUSY, process_next_fault(MOD_FMU_OUTPUT_FHI, &fault_processed));

    TEST_ASSERT_FALSE(fault_processed);
    TEST_ASSERT_EQUAL(1, snapshot_call_count);
}

void test_fmu_isr_returns_when_snapshot_is_busy(void)
{
    ctx.ras_api = &test_ras_api;
    snapshot_busy = true;
    fault_pending[SCP_FMU_ROOT] = true;
    fault_reasserted[SCP_FMU_ROOT] = true;
    fault_node[SCP_FMU_ROOT] = 33;

    fmu_isr(MOD_FMU_OUTPUT_FHI);

    TEST_ASSERT_EQUAL(1, snapshot_call_count);
    TEST_ASSERT_EQUAL(1, ack_count);
    TEST_ASSERT_TRUE(fault_pending[SCP_FMU_ROOT]);
}

void test_fmu_isr_returns_when_snapshot_fails(void)
{
    ctx.ras_api = &test_ras_api;
    snapshot_status = FWK_E_STATE;
    fault_pending[SCP_FMU_ROOT] = true;
    fault_reasserted[SCP_FMU_ROOT] = true;
    fault_node[SCP_FMU_ROOT] = 33;

    fmu_isr(MOD_FMU_OUTPUT_FHI);

    TEST_ASSERT_EQUAL(1, snapshot_call_count);
    TEST_ASSERT_EQUAL(1, ack_count);
    TEST_ASSERT_TRUE(fault_pending[SCP_FMU_ROOT]);
}

void test_fmu_control_set_enabled(void)
{
    const struct mod_fmu_fault fault = {
        .device_idx = SCP_FMU_ROOT,
        .node_idx = 33,
    };
    fwk_id_t id = FWK_ID_ELEMENT(FWK_MODULE_IDX_FMU, SCP_FMU_ROOT);
    int status;

    fwk_module_get_data_ExpectAndReturn(id, fmu_devices[SCP_FMU_ROOT].data);
#if (PLATFORM_VARIANT == RD_ASPEN_VARIANT_RTL)
    fwk_module_get_data_ExpectAndReturn(fwk_module_id_fmu, config_fmu.data);
#endif

    status = mod_fmu_control_set_enabled(&fault, true);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(1, set_enabled_call_count);
    TEST_ASSERT_TRUE(last_enabled_state);
}

void test_fmu_control_preserves_platform_mask(void)
{
    const struct mod_fmu_fault fault = {
        .device_idx = SCP_FMU_1,
        .node_idx = 210,
        .sm_idx = MOD_FMU_SM_ALL,
    };
    fwk_id_t id = FWK_ID_ELEMENT(FWK_MODULE_IDX_FMU, SCP_FMU_1);
    int status;

    policy_masked = true;
    ((struct mod_fmu_config *)config_fmu.data)->is_fault_masked =
        is_fault_masked;
    fwk_module_get_data_ExpectAndReturn(id, fmu_devices[SCP_FMU_1].data);
    fwk_module_get_data_ExpectAndReturn(fwk_module_id_fmu, config_fmu.data);

    status = mod_fmu_control_set_enabled(&fault, true);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(1, is_fault_masked_call_count);
    TEST_ASSERT_EQUAL_PTR(&fault, last_policy_fault);
    TEST_ASSERT_EQUAL(0, set_enabled_call_count);
}

void test_fmu_control_enables_unmasked_fault(void)
{
    const struct mod_fmu_fault fault = {
        .device_idx = SCP_FMU_1,
        .node_idx = 33,
        .sm_idx = MOD_FMU_SM_ALL,
    };
    fwk_id_t id = FWK_ID_ELEMENT(FWK_MODULE_IDX_FMU, SCP_FMU_1);
    int status;

    ((struct mod_fmu_config *)config_fmu.data)->is_fault_masked =
        is_fault_masked;
    fwk_module_get_data_ExpectAndReturn(id, fmu_devices[SCP_FMU_1].data);
    fwk_module_get_data_ExpectAndReturn(fwk_module_id_fmu, config_fmu.data);

    status = mod_fmu_control_set_enabled(&fault, true);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(1, is_fault_masked_call_count);
    TEST_ASSERT_EQUAL_PTR(&fault, last_policy_fault);
    TEST_ASSERT_EQUAL(1, set_enabled_call_count);
    TEST_ASSERT_TRUE(last_enabled_state);
}

void test_fmu_control_disables_without_policy_query(void)
{
    const struct mod_fmu_fault fault = {
        .device_idx = SCP_FMU_1,
        .node_idx = 210,
        .sm_idx = MOD_FMU_SM_ALL,
    };
    fwk_id_t id = FWK_ID_ELEMENT(FWK_MODULE_IDX_FMU, SCP_FMU_1);
    int status;

    policy_masked = true;
    is_fault_masked_status = FWK_E_DEVICE;
    ((struct mod_fmu_config *)config_fmu.data)->is_fault_masked =
        is_fault_masked;
    fwk_module_get_data_ExpectAndReturn(id, fmu_devices[SCP_FMU_1].data);

    status = mod_fmu_control_set_enabled(&fault, false);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(0, is_fault_masked_call_count);
    TEST_ASSERT_EQUAL(1, set_enabled_call_count);
    TEST_ASSERT_FALSE(last_enabled_state);
}

void test_fmu_control_propagates_policy_failure(void)
{
    const struct mod_fmu_fault fault = {
        .device_idx = SCP_FMU_1,
        .node_idx = 210,
        .sm_idx = MOD_FMU_SM_ALL,
    };
    fwk_id_t id = FWK_ID_ELEMENT(FWK_MODULE_IDX_FMU, SCP_FMU_1);
    int status;

    is_fault_masked_status = FWK_E_DEVICE;
    ((struct mod_fmu_config *)config_fmu.data)->is_fault_masked =
        is_fault_masked;
    fwk_module_get_data_ExpectAndReturn(id, fmu_devices[SCP_FMU_1].data);
    fwk_module_get_data_ExpectAndReturn(fwk_module_id_fmu, config_fmu.data);

    status = mod_fmu_control_set_enabled(&fault, true);

    TEST_ASSERT_EQUAL(FWK_E_DEVICE, status);
    TEST_ASSERT_EQUAL(1, is_fault_masked_call_count);
    TEST_ASSERT_EQUAL(0, set_enabled_call_count);
}

void test_fmu_control_enable_rejects_missing_module_config(void)
{
    const struct mod_fmu_fault fault = {
        .device_idx = SCP_FMU_1,
        .node_idx = 210,
        .sm_idx = MOD_FMU_SM_ALL,
    };
    fwk_id_t id = FWK_ID_ELEMENT(FWK_MODULE_IDX_FMU, SCP_FMU_1);
    int status;

    fwk_module_get_data_ExpectAndReturn(id, fmu_devices[SCP_FMU_1].data);
    fwk_module_get_data_ExpectAndReturn(fwk_module_id_fmu, NULL);

    status = mod_fmu_control_set_enabled(&fault, true);

    TEST_ASSERT_EQUAL(FWK_E_DATA, status);
    TEST_ASSERT_EQUAL(0, set_enabled_call_count);
}

void test_fmu_set_count_unsupported(void)
{
    int status;
    fwk_id_t id = FWK_ID_ELEMENT(FWK_MODULE_IDX_FMU, SCP_FMU_ROOT);

    fwk_module_get_data_ExpectAndReturn(id, fmu_devices[SCP_FMU_ROOT].data);
    status = mod_fmu_control_set_count(id, 12, 13);
    TEST_ASSERT_EQUAL(FWK_E_SUPPORT, status);
}

void test_fmu_set_threshold(void)
{
    int status;
    uint8_t count;
    fwk_id_t id = FWK_ID_ELEMENT(FWK_MODULE_IDX_FMU, SCP_FMU_ROOT);

    fwk_module_get_data_ExpectAndReturn(id, fmu_devices[SCP_FMU_ROOT].data);
    status = mod_fmu_control_set_threshold(id, 34, 25);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);

    fwk_module_get_data_ExpectAndReturn(id, fmu_devices[SCP_FMU_ROOT].data);
    status = mod_fmu_control_get_threshold(id, 34, &count);
    TEST_ASSERT_EQUAL(FWK_SUCCESS, status);
    TEST_ASSERT_EQUAL(25, count);
}

void test_fvp_enable_bypasses_platform_mask(void)
{
    const struct mod_fmu_fault fault = {
        .device_idx = SCP_FMU_1,
        .node_idx = 210,
        .sm_idx = MOD_FMU_SM_ALL,
    };
    fwk_id_t id = FWK_ID_ELEMENT(FWK_MODULE_IDX_FMU, SCP_FMU_1);

    policy_masked = true;
    ((struct mod_fmu_config *)config_fmu.data)->is_fault_masked =
        is_fault_masked;
    fwk_module_get_data_ExpectAndReturn(id, fmu_devices[SCP_FMU_1].data);

    TEST_ASSERT_EQUAL(FWK_SUCCESS, mod_fmu_control_set_enabled(&fault, true));
    TEST_ASSERT_EQUAL(0, is_fault_masked_call_count);
    TEST_ASSERT_EQUAL(1, set_enabled_call_count);
}

void test_fvp_snapshot_failure_still_sends_notification(void)
{
    bool processed = false;
    struct fwk_event event = {
        .id = mod_fmu_notification_id_fault,
        .source_id = fwk_module_id_fmu,
    };
    struct mod_fmu_fault_notification_params *params =
        (struct mod_fmu_fault_notification_params *)event.params;

    params->signal_type = MOD_FMU_OUTPUT_FHI;
    params->fault.device_idx = SCP_FMU_ROOT;
    params->fault.node_idx = 33;
    params->fault.sm_idx = 17;
    ctx.ras_api = &test_ras_api;
    snapshot_status = FWK_E_STATE;
    snapshot_busy = true;
    fault_pending[SCP_FMU_ROOT] = true;
    fault_node[SCP_FMU_ROOT] = 33;
    fwk_notification_notify_ExpectAndReturn(&event, NULL, FWK_SUCCESS);
    fwk_notification_notify_IgnoreArg_count();

    TEST_ASSERT_EQUAL(
        FWK_SUCCESS, process_next_fault(MOD_FMU_OUTPUT_FHI, &processed));
    TEST_ASSERT_TRUE(processed);
    TEST_ASSERT_EQUAL(1, snapshot_call_count);
}

int fmu_test_main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_fmu_init);
    RUN_TEST(test_fmu_device_init);
    RUN_TEST(test_fmu_find_next_device_for_independent_outputs);
    RUN_TEST(test_fmu_discover_fault_path);
    RUN_TEST(test_fmu_acknowledge_fault_path_leaf_to_root);
    RUN_TEST(test_fmu_start);
    RUN_TEST(test_fmu_start_rejects_missing_config);
    RUN_TEST(test_fmu_start_rejects_missing_interrupt_table);
    RUN_TEST(test_fmu_start_prepares_hardware);
    RUN_TEST(test_fmu_start_propagates_prepare_failure);
    RUN_TEST(test_fmu_wait_for_transaction);
    RUN_TEST(test_fmu_isr);
    RUN_TEST(test_fmu_snapshot_success_sends_notification);
#if (PLATFORM_VARIANT == RD_ASPEN_VARIANT_RTL)
    RUN_TEST(test_fmu_snapshot_error_skips_notification);
    RUN_TEST(test_fmu_snapshot_busy_skips_notification);
    RUN_TEST(test_fmu_isr_returns_when_snapshot_is_busy);
    RUN_TEST(test_fmu_isr_returns_when_snapshot_fails);
#else
    RUN_TEST(test_fvp_snapshot_failure_still_sends_notification);
#endif
    RUN_TEST(test_fmu_control_set_enabled);
#if (PLATFORM_VARIANT == RD_ASPEN_VARIANT_RTL)
    RUN_TEST(test_fmu_control_preserves_platform_mask);
    RUN_TEST(test_fmu_control_enables_unmasked_fault);
    RUN_TEST(test_fmu_control_disables_without_policy_query);
    RUN_TEST(test_fmu_control_propagates_policy_failure);
    RUN_TEST(test_fmu_control_enable_rejects_missing_module_config);
#else
    RUN_TEST(test_fvp_enable_bypasses_platform_mask);
    RUN_TEST(test_fmu_control_disables_without_policy_query);
#endif
    RUN_TEST(test_fmu_set_count_unsupported);
    RUN_TEST(test_fmu_set_threshold);

    return UNITY_END();
}

#if !defined(TEST_ON_TARGET)
int main(void)
{
    return fmu_test_main();
}
#endif
