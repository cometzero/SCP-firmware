/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <cli.h>

#include <mod_einj.h>
#include <mod_einj_cmn.h>
#include <mod_einj_fmu.h>
#include <mod_einj_ras_720ae_gic.h>
#include <mod_einj_ras_r82ae.h>

#include <fwk_id.h>
#include <fwk_log.h>
#include <fwk_module.h>
#include <fwk_status.h>

#include <string.h>

/* Help string */
const char einj_help[] =
    "Inject supported errors and FMU faults.\n"
    "\n"
    "Usage: einj -ip <name> <ip-specific arguments>\n"
    "\n";

const char einj_call[] = "einj";

extern struct cli_ctx cli_ctx;

enum einj_ips {
    EINJ_IP_GIC_720AE,
    EINJ_IP_FMU,
    EINJ_IP_CMN,
    EINJ_IP_R82AE,
    EINJ_IP_MAX,
};

static const struct einj_ip_ctx *const einj_backends[EINJ_IP_MAX] = {
    [EINJ_IP_GIC_720AE] = &gic_einj_ip_ctx,
    [EINJ_IP_R82AE] = &ras_einj_r82ae_ip_ctx,
    [EINJ_IP_FMU] = &fmu_einj_ip_ctx,
    [EINJ_IP_CMN] = &cmn_einj_ip_ctx,
};

static enum einj_ips parse_ip_arg(const char *value)
{
    for (enum einj_ips ip = 0; ip < EINJ_IP_MAX; ip++) {
        if (einj_backends[ip] == NULL) {
            continue;
        }

        if (strcmp(value, einj_backends[ip]->name) == 0) {
            return ip;
        }
    }

    cli_printf(NONE, "Unsupported -ip value: %s\n", value);
    return EINJ_IP_MAX;
}

static void print_help_text(const char *help)
{
    const char *line_start = help;
    const char *line_end;
    char line_buf[96];
    size_t line_len;

    while (*line_start != '\0') {
        line_end = strchr(line_start, '\n');
        if (line_end == NULL) {
            cli_printf(NONE, "%s\n", line_start);
            break;
        }

        line_len = (size_t)(line_end - line_start);
        if (line_len >= sizeof(line_buf)) {
            line_len = sizeof(line_buf) - 1;
        }

        memcpy(line_buf, line_start, line_len);
        line_buf[line_len] = '\0';
        cli_printf(NONE, "%s\n", line_buf);
        line_start = line_end + 1;
    }
}

static void print_einj_help(void)
{
    print_help_text(einj_help);
    print_help_text("Supported backends:\n");

    for (enum einj_ips ip = 0; ip < EINJ_IP_MAX; ip++) {
        if (einj_backends[ip] == NULL) {
            continue;
        }

        cli_printf(NONE, "    %s\n", einj_backends[ip]->name);
    }

    for (enum einj_ips ip = 0; ip < EINJ_IP_MAX; ip++) {
        if (einj_backends[ip] == NULL) {
            continue;
        }

        print_help_text(einj_backends[ip]->help);
    }
}

/* Parse and populate input cli parameter */
static int parse_cli_params(int argc, char **argv, enum einj_ips *einj_ip)
{
    if ((einj_ip == NULL) || (argc <= 1)) {
        print_einj_help();
        return FWK_E_PARAM;
    }

    *einj_ip = EINJ_IP_MAX;

    if (argc < 3) {
        print_einj_help();
        return FWK_E_PARAM;
    }

    if (strcmp(argv[1], "-h") == 0) {
        print_einj_help();
        return FWK_E_PARAM;
    }

    if (strcmp(argv[1], "-ip") != 0) {
        cli_printf(NONE, "First arguments must be '-ip <module>'.\n");
        print_einj_help();
        return FWK_E_PARAM;
    }

    *einj_ip = parse_ip_arg(argv[2]);
    if (*einj_ip == EINJ_IP_MAX) {
        return FWK_E_PARAM;
    }

    return einj_backends[*einj_ip]->parse_cli(argc - 3, argv + 3);
}

int32_t einj_fun(int32_t argc, char **argv)
{
    int32_t status;
    enum einj_ips einj_ip;

    status = parse_cli_params(argc, argv, &einj_ip);
    if (status != FWK_SUCCESS) {
        cli_printf(NONE, "parse_cli_params failed\n");
        return FWK_E_PARAM;
    }

    return einj_backends[einj_ip]->inject();
}

static int mod_einj_tool_init(
    fwk_id_t module_id,
    unsigned int element_count,
    const void *unused)
{
    (void)module_id;
    (void)element_count;
    (void)unused;

    return FWK_SUCCESS;
}

static int mod_einj_tool_bind(fwk_id_t id, unsigned int round)
{
    int status;

    if ((round > 0U) || !fwk_id_is_type(id, FWK_ID_TYPE_MODULE)) {
        return FWK_SUCCESS;
    }

    for (enum einj_ips ip = 0; ip < EINJ_IP_MAX; ip++) {
        if (einj_backends[ip]->bind == NULL) {
            continue;
        }

        status = einj_backends[ip]->bind();
        if (status != FWK_SUCCESS) {
            return status;
        }
    }

    return FWK_SUCCESS;
}

static int mod_einj_tool_start(fwk_id_t id)
{
    int status;
    cli_command_st einj_commands_list[] = {
        { einj_call, einj_help, &einj_fun, false },
        { 0, 0, 0 },
    };

    (void)id;

    for (int index = 0; einj_commands_list[index].command != 0; index++) {
        status = cli_command_register(einj_commands_list[index]);
        if (status != FWK_SUCCESS) {
            FWK_LOG_ERR("Failed to Register einj-util command");
            return status;
        }
    }

    return FWK_SUCCESS;
}

const struct fwk_module module_einj_tool = {
    .type = FWK_MODULE_TYPE_SERVICE,
    .init = mod_einj_tool_init,
    .bind = mod_einj_tool_bind,
    .start = mod_einj_tool_start,
};

const struct fwk_module_config config_einj_tool = { 0 };
