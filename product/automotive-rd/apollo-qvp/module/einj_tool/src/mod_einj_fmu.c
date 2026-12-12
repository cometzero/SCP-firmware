/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "si0_fmu_idx.h"

#include <cli.h>
#include <control/mod_fmu_control.h>

#include <mod_einj.h>
#include <mod_einj_fmu.h>
#include <mod_fmu.h>

#include <fwk_id.h>
#include <fwk_module.h>
#include <fwk_module_idx.h>
#include <fwk_status.h>

#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

enum einj_fmu_operation {
    EINJ_FMU_OP_INJECT,
    EINJ_FMU_OP_GET_ENABLED,
    EINJ_FMU_OP_SET_ENABLED,
    EINJ_FMU_OP_GET_COUNT,
    EINJ_FMU_OP_SET_COUNT,
    EINJ_FMU_OP_GET_THRESHOLD,
    EINJ_FMU_OP_SET_THRESHOLD,
    EINJ_FMU_OP_GET_UPGRADE_ENABLED,
    EINJ_FMU_OP_SET_UPGRADE_ENABLED,
    EINJ_FMU_OP_SET_CRITICAL,
    EINJ_FMU_OP_COUNT,
};

struct einj_fmu_cli_params {
    uint32_t device_idx;
    uint32_t node_idx;
    uint32_t sm_idx;
    uint32_t iterations;
    uint32_t value;
    enum einj_fmu_operation operation;
    bool critical;
    bool value_set;
};

#define FMU_DEVICE_NAME(_id) [_id] = #_id

static const char *const fmu_device_names[SI0_FMU_COUNT] = {
    FMU_DEVICE_NAME(SI0_FMU_ROOT),
    FMU_DEVICE_NAME(SI0_FMU_1),
    FMU_DEVICE_NAME(SI0_FMU_2),
    FMU_DEVICE_NAME(SI0_FMU_3),
    FMU_DEVICE_NAME(SI0_FMU_4),
    FMU_DEVICE_NAME(SI0_GIC_FMU),
    FMU_DEVICE_NAME(SI0_RSE_CL0_MHU_FMU),
    FMU_DEVICE_NAME(SI0_CL0_RSE_MHU_FMU),
    FMU_DEVICE_NAME(SI0_PC0_CL0_MHU_FMU),
    FMU_DEVICE_NAME(SI0_CL0_PC0_MHU_FMU),
    FMU_DEVICE_NAME(SI0_PC1_CL0_MHU_FMU),
    FMU_DEVICE_NAME(SI0_CL0_PC1_MHU_FMU),
    FMU_DEVICE_NAME(SI0_PC2_CL0_MHU_FMU),
    FMU_DEVICE_NAME(SI0_CL0_PC2_MHU_FMU),
    FMU_DEVICE_NAME(SI0_PC3_CL0_MHU_FMU),
    FMU_DEVICE_NAME(SI0_CL0_PC3_MHU_FMU),
    FMU_DEVICE_NAME(AP_CL0_NI710AE_FMU),
    FMU_DEVICE_NAME(AP_CL1_NI710AE_FMU),
    FMU_DEVICE_NAME(AP_CL2_NI710AE_FMU),
    FMU_DEVICE_NAME(AP_CL3_NI710AE_FMU),
    FMU_DEVICE_NAME(INT_SYS_CTL_NI710AE_FMU),
    FMU_DEVICE_NAME(SMB_NI710AE_FMU),
    FMU_DEVICE_NAME(AP_GIC_FMU),
};

static const char *const operation_names[EINJ_FMU_OP_COUNT] = {
    [EINJ_FMU_OP_INJECT] = "inject",
    [EINJ_FMU_OP_GET_ENABLED] = "get-enabled",
    [EINJ_FMU_OP_SET_ENABLED] = "set-enabled",
    [EINJ_FMU_OP_GET_COUNT] = "get-count",
    [EINJ_FMU_OP_SET_COUNT] = "set-count",
    [EINJ_FMU_OP_GET_THRESHOLD] = "get-threshold",
    [EINJ_FMU_OP_SET_THRESHOLD] = "set-threshold",
    [EINJ_FMU_OP_GET_UPGRADE_ENABLED] = "get-upgrade-enabled",
    [EINJ_FMU_OP_SET_UPGRADE_ENABLED] = "set-upgrade-enabled",
    [EINJ_FMU_OP_SET_CRITICAL] = "set-critical",
};

static struct einj_fmu_cli_params params;

static int parse_uint(const char *text, uint32_t *value)
{
    unsigned long parsed;
    char *end;

    if ((text == NULL) || (value == NULL) || (*text == '\0')) {
        return FWK_E_PARAM;
    }

    errno = 0;
    end = NULL;
    parsed = strtoul(text, &end, 0);
    if ((errno != 0) || (end == text) || (*end != '\0') ||
        (parsed > UINT32_MAX)) {
        return FWK_E_PARAM;
    }

    *value = (uint32_t)parsed;
    return FWK_SUCCESS;
}

static int parse_device(const char *text, uint32_t *device_idx)
{
    for (uint32_t idx = 0; idx < SI0_FMU_COUNT; idx++) {
        if (strcmp(text, fmu_device_names[idx]) == 0) {
            *device_idx = idx;
            return FWK_SUCCESS;
        }
    }

    return parse_uint(text, device_idx);
}

static int parse_operation(const char *text, enum einj_fmu_operation *operation)
{
    for (enum einj_fmu_operation op = EINJ_FMU_OP_INJECT;
         op < EINJ_FMU_OP_COUNT;
         op++) {
        if (strcmp(text, operation_names[op]) == 0) {
            *operation = op;
            return FWK_SUCCESS;
        }
    }

    return FWK_E_PARAM;
}

static bool is_system_fmu(uint32_t device_idx)
{
    return device_idx <= SI0_FMU_4;
}

static bool operation_uses_sm(enum einj_fmu_operation operation)
{
    return (operation == EINJ_FMU_OP_INJECT) ||
        (operation == EINJ_FMU_OP_GET_ENABLED) ||
        (operation == EINJ_FMU_OP_SET_ENABLED) ||
        (operation == EINJ_FMU_OP_SET_CRITICAL);
}

static bool operation_requires_sm(void)
{
    if (is_system_fmu(params.device_idx) &&
        ((params.operation == EINJ_FMU_OP_GET_ENABLED) ||
         (params.operation == EINJ_FMU_OP_SET_ENABLED))) {
        return false;
    }

    return operation_uses_sm(params.operation);
}

static bool operation_uses_value(enum einj_fmu_operation operation)
{
    return (operation == EINJ_FMU_OP_SET_ENABLED) ||
        (operation == EINJ_FMU_OP_SET_COUNT) ||
        (operation == EINJ_FMU_OP_SET_THRESHOLD) ||
        (operation == EINJ_FMU_OP_SET_UPGRADE_ENABLED) ||
        (operation == EINJ_FMU_OP_SET_CRITICAL);
}

static bool operation_uses_boolean_value(enum einj_fmu_operation operation)
{
    return (operation == EINJ_FMU_OP_SET_ENABLED) ||
        (operation == EINJ_FMU_OP_SET_UPGRADE_ENABLED) ||
        (operation == EINJ_FMU_OP_SET_CRITICAL);
}

static int validate_params(void)
{
    if (params.device_idx >= SI0_FMU_COUNT) {
        cli_printf(NONE, "Unknown FMU device\n");
        return FWK_E_PARAM;
    }
    if (params.node_idx > UINT16_MAX) {
        cli_printf(NONE, "FMU node must be in range 0-%u\n", UINT16_MAX);
        return FWK_E_PARAM;
    }
    if (operation_requires_sm() && (params.sm_idx > UINT8_MAX)) {
        cli_printf(
            NONE, "FMU safety mechanism must be in range 0-%u\n", UINT8_MAX);
        return FWK_E_PARAM;
    }
    if (operation_uses_value(params.operation) && !params.value_set) {
        cli_printf(
            NONE, "%s requires -value\n", operation_names[params.operation]);
        return FWK_E_PARAM;
    }
    if (params.value_set && (params.value > UINT8_MAX)) {
        cli_printf(NONE, "FMU value must be in range 0-%u\n", UINT8_MAX);
        return FWK_E_PARAM;
    }
    if (operation_uses_boolean_value(params.operation) && (params.value > 1)) {
        cli_printf(
            NONE,
            "%s value must be 0 or 1\n",
            operation_names[params.operation]);
        return FWK_E_PARAM;
    }
    if ((params.operation == EINJ_FMU_OP_INJECT) && (params.iterations == 0)) {
        cli_printf(NONE, "FMU iterations must be greater than zero\n");
        return FWK_E_PARAM;
    }

    return FWK_SUCCESS;
}

static const char fmu_help[] =
    "\nFMU-specific arguments:\n"
    "    -device <name>    enum name from si0_fmu_idx.h; numeric indices are\n"
    "                      also accepted\n"
    "    -op <name>        inject (default), get-enabled, set-enabled,\n"
    "                      get-count, set-count, get-threshold,\n"
    "                      set-threshold, get-upgrade-enabled,\n"
    "                      set-upgrade-enabled, or set-critical\n"
    "    -node <n>         FMU-specific fault record/node index\n"
    "    -sm <n>           safety mechanism; required by fault operations\n"
    "    -value <n>        required by set operations\n"
    "    -critical <0|1>   inject as non-critical (0) or critical (1),\n"
    "                      default 1; System FMUs use their existing record\n"
    "                      configuration\n"
    "    -iterations <n>   number of times to inject the same fault,\n"
    "                      default 1\n"
    "\n"
    "FMU examples:\n"
    "    einj -ip fmu -device SI0_FMU_1 -node 0 -sm 1\n"
    "    einj -ip fmu -device SI0_GIC_FMU -op set-enabled -node 1\n"
    "        -sm 2 -value 1\n"
    "    einj -ip fmu -device SI0_FMU_ROOT -op set-threshold -node 1\n"
    "        -value 3\n"
    "    einj -ip fmu -device SI0_FMU_ROOT -op get-count -node 1\n";

const struct einj_ip_ctx fmu_einj_ip_ctx = {
    .name = "fmu",
    .help = fmu_help,
    .parse_cli = mod_einj_fmu_parse_cli,
    .inject = mod_einj_fmu_execute,
};

int32_t mod_einj_fmu_parse_cli(int32_t argc, char **argv)
{
    const char *option;
    const char *value_text;
    uint32_t value;

    params = (struct einj_fmu_cli_params){
        .device_idx = UINT32_MAX,
        .node_idx = UINT32_MAX,
        .sm_idx = UINT32_MAX,
        .iterations = 1,
        .operation = EINJ_FMU_OP_INJECT,
        .critical = true,
    };

    for (int32_t idx = 0; idx < argc; idx++) {
        option = argv[idx];
        if ((idx + 1) >= argc) {
            cli_printf(NONE, "Missing value for %s\n", option);
            return FWK_E_PARAM;
        }
        value_text = argv[++idx];

        if (strcmp(option, "-device") == 0) {
            if (parse_device(value_text, &params.device_idx) != FWK_SUCCESS) {
                cli_printf(NONE, "Unknown FMU device: %s\n", value_text);
                return FWK_E_PARAM;
            }
            continue;
        }
        if (strcmp(option, "-op") == 0) {
            if (parse_operation(value_text, &params.operation) != FWK_SUCCESS) {
                cli_printf(NONE, "Unknown FMU operation: %s\n", value_text);
                return FWK_E_PARAM;
            }
            continue;
        }
        if (parse_uint(value_text, &value) != FWK_SUCCESS) {
            cli_printf(NONE, "Invalid value for %s\n", option);
            return FWK_E_PARAM;
        }

        if (strcmp(option, "-node") == 0) {
            params.node_idx = value;
        } else if (strcmp(option, "-sm") == 0) {
            params.sm_idx = value;
        } else if (strcmp(option, "-critical") == 0) {
            if (value > 1) {
                cli_printf(NONE, "FMU critical must be 0 or 1\n");
                return FWK_E_PARAM;
            }
            params.critical = value != 0;
        } else if (strcmp(option, "-iterations") == 0) {
            params.iterations = value;
        } else if (strcmp(option, "-value") == 0) {
            params.value = value;
            params.value_set = true;
        } else {
            cli_printf(NONE, "Unknown FMU argument: %s\n", option);
            return FWK_E_PARAM;
        }
    }

    return validate_params();
}

static int inject_fault(const struct mod_fmu_fault *fault)
{
    struct mod_fmu_fault enable_fault = *fault;
    const bool system_fmu = is_system_fmu(params.device_idx);
    int status;

    if (system_fmu) {
        enable_fault.sm_idx = MOD_FMU_SM_ALL;
    }

    status = mod_fmu_control_set_enabled(&enable_fault, true);
    if ((status != FWK_SUCCESS) && (status != FWK_E_SUPPORT)) {
        return status;
    }

    status = mod_fmu_control_set_critical(fault, params.critical);
    if ((status != FWK_SUCCESS) && (status != FWK_E_SUPPORT)) {
        return status;
    }

    for (uint32_t iteration = 0; iteration < params.iterations; iteration++) {
        status = mod_fmu_control_inject(fault);
        if (status != FWK_SUCCESS) {
            return status;
        }

        cli_printf(
            NONE,
            "Injected %s, node %u, SM %u, iteration %u\n",
            fmu_device_names[params.device_idx],
            params.node_idx,
            params.sm_idx,
            iteration + 1);
    }

    return FWK_SUCCESS;
}

static int execute_control_operation(const struct mod_fmu_fault *fault)
{
    struct mod_fmu_fault control_fault = *fault;
    fwk_id_t device_id = FWK_ID_ELEMENT(FWK_MODULE_IDX_FMU, params.device_idx);
    bool enabled;
    uint8_t value;
    int status;

    if (is_system_fmu(params.device_idx) &&
        ((params.operation == EINJ_FMU_OP_GET_ENABLED) ||
         (params.operation == EINJ_FMU_OP_SET_ENABLED))) {
        control_fault.sm_idx = MOD_FMU_SM_ALL;
    }

    switch (params.operation) {
    case EINJ_FMU_OP_GET_ENABLED:
        status = mod_fmu_control_get_enabled(&control_fault, &enabled);
        value = enabled;
        break;
    case EINJ_FMU_OP_SET_ENABLED:
        return mod_fmu_control_set_enabled(&control_fault, params.value != 0);
    case EINJ_FMU_OP_GET_COUNT:
        status = mod_fmu_control_get_count(device_id, fault->node_idx, &value);
        break;
    case EINJ_FMU_OP_SET_COUNT:
        return mod_fmu_control_set_count(
            device_id, fault->node_idx, params.value);
    case EINJ_FMU_OP_GET_THRESHOLD:
        status =
            mod_fmu_control_get_threshold(device_id, fault->node_idx, &value);
        break;
    case EINJ_FMU_OP_SET_THRESHOLD:
        return mod_fmu_control_set_threshold(
            device_id, fault->node_idx, params.value);
    case EINJ_FMU_OP_GET_UPGRADE_ENABLED:
        status = mod_fmu_control_get_upgrade_enabled(
            device_id, fault->node_idx, &enabled);
        value = enabled;
        break;
    case EINJ_FMU_OP_SET_UPGRADE_ENABLED:
        return mod_fmu_control_set_upgrade_enabled(
            device_id, fault->node_idx, params.value != 0);
    case EINJ_FMU_OP_SET_CRITICAL:
        return mod_fmu_control_set_critical(fault, params.value != 0);
    case EINJ_FMU_OP_INJECT:
    case EINJ_FMU_OP_COUNT:
    default:
        return FWK_E_PARAM;
    }

    if (status == FWK_SUCCESS) {
        cli_printf(
            NONE,
            "%s %s: %u\n",
            fmu_device_names[params.device_idx],
            operation_names[params.operation],
            value);
    }

    return status;
}

int32_t mod_einj_fmu_execute(void)
{
    struct mod_fmu_fault fault = {
        .device_idx = (uint8_t)params.device_idx,
        .node_idx = (uint16_t)params.node_idx,
        .sm_idx = (uint8_t)params.sm_idx,
    };
    int status;

    status = (params.operation == EINJ_FMU_OP_INJECT) ?
        inject_fault(&fault) :
        execute_control_operation(&fault);
    if (status != FWK_SUCCESS) {
        cli_printf(
            NONE,
            "%s failed for %s: %d\n",
            operation_names[params.operation],
            fmu_device_names[params.device_idx],
            status);
        return status;
    }

    if (operation_uses_value(params.operation)) {
        cli_printf(
            NONE,
            "%s %s set to %u\n",
            fmu_device_names[params.device_idx],
            operation_names[params.operation],
            params.value);
    }

    return FWK_SUCCESS;
}
