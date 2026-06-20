/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <cli.h>

#include <mod_ras_einj.h>
#include <mod_ras_einj_gic.h>

#include <fwk_log.h>
#include <fwk_module.h>
#include <fwk_status.h>

#include <string.h>

/* Help string */
const char einj_help[] =
    "Inject supported RAS errors.\n"
    "\n"
    "Usage: ras-einj -ip <name> <ip-specific arguments>\n"
    "\n"
    "-ip:\n"
    "    gic        GIC/GICR/GITS injector backend\n"
    "    r82        reserved for future support\n"
    "\n"
    "GIC-specific arguments:\n"
    "    -comp <n>         GICD family (0), GICR (1), GITS Collection (2),\n"
    "                      GITS Device (3), GITS Event (4)\n"
    "    -subcomp <n>      For -comp 0 only: SGI (0), SPI (1), PPI (2),\n"
    "                      TGT_SPI (3)\n"
    "    -scope <si|ap>    si (default), ap\n"
    "    -type <n>         correctable (0), uncorrectable (1)\n"
    "    -iterations <n>   number of times to inject the same error,\n"
    "                      default 1\n"
    "\n"
    "Examples:\n"
    "    ras-einj -ip gic -comp 0 -subcomp 1 -type 0\n"
    "    ras-einj -ip gic -comp 0 -subcomp 2 -type 1\n"
    "    ras-einj -ip gic -scope ap -comp 0 -subcomp 3 -type 1\n"
    "    ras-einj -ip gic -scope ap -comp 3 -type 1\n";

const char einj_call[] = "ras-einj";

extern struct cli_ctx cli_ctx;

enum einj_ips { EINJ_IP_GIC_720AE, EINJ_IP_MAX };

static enum einj_ips parse_ip_arg(const char *value)
{
    if (strcmp(value, "gic") == 0) {
        return EINJ_IP_GIC_720AE;
    }

    cli_printf(NONE, "Unsupported -ip value: %s\n", value);
    return EINJ_IP_MAX;
}

static void print_einj_help(void)
{
    const char *line_start = einj_help;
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

    if (strncmp(argv[1], "-h", strlen("-h")) == 0) {
        print_einj_help();
        return FWK_E_PARAM;
    }

    if (strncmp(argv[1], "-ip", strlen("-ip")) != 0) {
        cli_printf(NONE, "First arguments must be '-ip <module>'.\n");
        print_einj_help();
        return FWK_E_PARAM;
    }

    *einj_ip = parse_ip_arg(argv[2]);
    if (*einj_ip == EINJ_IP_MAX) {
        return FWK_E_PARAM;
    }

    switch (*einj_ip) {
    case EINJ_IP_GIC_720AE:
        return gic_einj_ip_ctx.parse_cli(argc - 3, argv + 3);
    case EINJ_IP_MAX:
    default:
        return FWK_E_PARAM;
    }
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

    switch (einj_ip) {
    case EINJ_IP_GIC_720AE:
        return gic_einj_ip_ctx.inject();
    case EINJ_IP_MAX:
    default:
        cli_printf(NONE, "Provided IP is not supported\n");
        return FWK_E_PARAM;
    }
}

static int mod_scp_einj_util_init(
    fwk_id_t module_id,
    unsigned int element_count,
    const void *unused)
{
    (void)module_id;
    (void)element_count;
    (void)unused;

    return FWK_SUCCESS;
}

static int mod_scp_einj_util_start(fwk_id_t id)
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

const struct fwk_module module_scp_ras_einj = {
    .type = FWK_MODULE_TYPE_SERVICE,
    .init = mod_scp_einj_util_init,
    .start = mod_scp_einj_util_start,
};

const struct fwk_module_config config_scp_ras_einj = { 0 };
