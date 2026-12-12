/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "si0_mmap.h"

#include <cli.h>

#include <mod_einj.h>
#include <mod_einj_ras_r82ae.h>

#include <fwk_macros.h>
#include <fwk_status.h>

#include <arch_reg.h>

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define R82AE_PFG_COUNTDOWN_ONE UINT64_C(1)

#define R82AE_RAS_ERR_FR_CEC_SHIFT     12U
#define R82AE_RAS_ERR_FR_CEC_MASK      (0x7ULL << R82AE_RAS_ERR_FR_CEC_SHIFT)
#define R82AE_RAS_ERR_FR_CEC_8B_COUNT  0x2ULL
#define R82AE_RAS_ERR_FR_CEC_16B_COUNT 0x4ULL

#define R82AE_RAS_ERR_MISC0_CEC_8B_MASK  (0x7FULL << 32)
#define R82AE_RAS_ERR_MISC0_CEC_16B_MASK (0x7FFFULL << 32)

#define R82AE_RAS_ERR_PFG_BASE 0x800U

#define R82AE_RAS_ERR_PFGF_R   (1ULL << 30)
#define R82AE_RAS_ERR_PFGF_CE  (1ULL << 6)
#define R82AE_RAS_ERR_PFGF_DE  (1ULL << 5)
#define R82AE_RAS_ERR_PFGF_UER (1ULL << 3)
#define R82AE_RAS_ERR_PFGF_UEU (1ULL << 2)
#define R82AE_RAS_ERR_PFGF_UC  (1ULL << 1)

#define R82AE_RAS_ERR_PFGCTL_CDNEN (1ULL << 31)
#define R82AE_RAS_ERR_PFGCTL_CE    (1ULL << 6)
#define R82AE_RAS_ERR_PFGCTL_DE    (1ULL << 5)
#define R82AE_RAS_ERR_PFGCTL_UER   (1ULL << 3)
#define R82AE_RAS_ERR_PFGCTL_UEU   (1ULL << 2)
#define R82AE_RAS_ERR_PFGCTL_UC    (1ULL << 1)

#define R82AE_RAS_RECORD_STRIDE (0x40U)
struct r82ae_ras_record_regs {
    FWK_R uint64_t ERRXFR;
    FWK_RW uint64_t ERRXCTLR;
    FWK_RW uint64_t ERRXSTATUS;
    FWK_RW uint64_t ERRXADDR;
    FWK_RW uint64_t ERRXMISC0;
    FWK_RW uint64_t ERRXMISC1;
    FWK_RW uint64_t ERRXMISC2;
    FWK_RW uint64_t ERRXMISC3;
};

#define R82AE_RAS_RECORD_REGS(base, record) \
    ((struct r82ae_ras_record_regs \
          *)((base) + (R82AE_RAS_RECORD_STRIDE * (record))))

#define R82AE_CL0_RECORD_REGS(record) \
    R82AE_RAS_RECORD_REGS((uintptr_t)SI0_CL0_CORE0_RAS_BASE, (record))

#define R82AE_PFG_REGS(base, record) \
    ((struct r82ae_ras_pfg_regs \
          *)((base) + R82AE_RAS_ERR_PFG_BASE + (R82AE_RAS_RECORD_STRIDE * (record))))

struct r82ae_ras_pfg_regs {
    FWK_R uint64_t ERXPFGF;
    FWK_RW uint64_t ERXPFGCTL;
    FWK_RW uint64_t ERXPFGCDN;
};

enum ras_einj_r82ae_error_type {
    RAS_EINJ_R82AE_ERROR_CE = 0,
    RAS_EINJ_R82AE_ERROR_UC = 1,
    RAS_EINJ_R82AE_ERROR_DE = 2,
    RAS_EINJ_R82AE_ERROR_UER = 3,
    RAS_EINJ_R82AE_ERROR_UEU = 4,
    RAS_EINJ_R82AE_ERROR_MAX,
};

struct ras_einj_r82ae_error_desc {
    const char *name;
    uint64_t pfgctl_bit;
    uint64_t pfgf_bit;
};

struct r82ae_node_desc {
    uint32_t node;
    uint32_t first_record;
    uint32_t last_record;
};

struct ras_einj_r82ae_cli_params {
    uint32_t cluster;
    uint32_t core;
    uint32_t node;
    uint32_t record;
    uint32_t pfg_record;
    uintptr_t ras_base;
    enum ras_einj_r82ae_error_type error_type;
    uint64_t pfgf;
};

static struct ras_einj_r82ae_cli_params params;

static const struct ras_einj_r82ae_error_desc error_descs[] = {
    [RAS_EINJ_R82AE_ERROR_CE] = {
        .name = "ce",
        .pfgctl_bit = R82AE_RAS_ERR_PFGCTL_CE,
        .pfgf_bit = R82AE_RAS_ERR_PFGF_CE,
    },
    [RAS_EINJ_R82AE_ERROR_UC] = {
        .name = "uc",
        .pfgctl_bit = R82AE_RAS_ERR_PFGCTL_UC,
        .pfgf_bit = R82AE_RAS_ERR_PFGF_UC,
    },
    [RAS_EINJ_R82AE_ERROR_DE] = {
        .name = "de",
        .pfgctl_bit = R82AE_RAS_ERR_PFGCTL_DE,
        .pfgf_bit = R82AE_RAS_ERR_PFGF_DE,
    },
    [RAS_EINJ_R82AE_ERROR_UER] = {
        .name = "uer",
        .pfgctl_bit = R82AE_RAS_ERR_PFGCTL_UER,
        .pfgf_bit = R82AE_RAS_ERR_PFGF_UER,
    },
    [RAS_EINJ_R82AE_ERROR_UEU] = {
        .name = "ueu",
        .pfgctl_bit = R82AE_RAS_ERR_PFGCTL_UEU,
        .pfgf_bit = R82AE_RAS_ERR_PFGF_UEU,
    },
};

/*
 * CL0 record/node mapping:
 *   node 0 -> record 0
 *   node 1 -> records 1, 2, 3
 *   node 4 -> records 4, 5, 6
 *   node 7 -> record 7
 *   node 8 -> records 8, 9
 */
static const struct r82ae_node_desc node_descs[] = {
    { .node = 0U, .first_record = 0U, .last_record = 0U },
    { .node = 1U, .first_record = 1U, .last_record = 3U },
    { .node = 4U, .first_record = 4U, .last_record = 6U },
    { .node = 7U, .first_record = 7U, .last_record = 7U },
    { .node = 8U, .first_record = 8U, .last_record = 9U },
};

static const char r82ae_help[] =
    "\nR82AE-specific arguments:\n"
    "    -cluster <n>      R82AE cluster: CL0 (0), CL1 (1)\n"
    "    -core <n>         R82AE core: CL0 core 0, CL1 cores 0..3\n"
    "    -node <n>         node 0, 1, 4, 7, or 8\n"
    "    -record <n>       record 0..9\n"
    "    -type <value>     ce, uc, de, uer, or ueu\n"
    "\n"
    "R82AE record mapping:\n"
    "    node 0: record 0\n"
    "    node 1: records 1, 2, 3\n"
    "    node 4: records 4, 5, 6\n"
    "    node 7: record 7\n"
    "    node 8: records 8, 9\n"
    "\n"
    "R82AE examples:\n"
    "    einj -ip r82ae -cluster 0 -core 0 -node 1 -record 1 -type de\n"
    "    einj -ip r82ae -cluster 0 -core 0 -node 4 -record 4 -type uc\n"
    "    einj -ip r82ae -cluster 1 -core 0 -node 7 -record 7 -type uer\n"
    "    einj -ip r82ae -cluster 1 -core 2 -node 1 -record 1 -type de\n";

static const char *error_type_to_string(enum ras_einj_r82ae_error_type type);

static enum ras_einj_r82ae_error_type parse_error_type(const char *value);

static bool parse_uint(const char *str, uint32_t *value);

static int32_t parse_unique_uint_arg(
    const char *name,
    const char *value,
    bool *provided,
    uint32_t *result);

static const struct r82ae_node_desc *find_node_desc(uint32_t node);

static uintptr_t r82ae_ras_base_for_core(uint32_t cluster, uint32_t core);

static int32_t validate_cli_params(
    struct ras_einj_r82ae_cli_params *parsed_params);

static void print_r82ae_usage(void);

const struct einj_ip_ctx ras_einj_r82ae_ip_ctx = {
    .name = "r82ae",
    .help = r82ae_help,
    .parse_cli = mod_einj_ras_r82ae_parse_cli,
    .inject = mod_einj_ras_r82ae_inject,
};

int32_t mod_einj_ras_r82ae_parse_cli(int32_t argc, char **argv)
{
    bool cluster_provided = false;
    bool core_provided = false;
    bool node_provided = false;
    bool record_provided = false;
    bool type_provided = false;
    int32_t status;

    memset(&params, 0, sizeof(struct ras_einj_r82ae_cli_params));

    for (int32_t idx = 0; idx < argc; idx++) {
        if ((idx + 1) >= argc) {
            cli_printf(NONE, "Missing value for %s\n", argv[idx]);
            return FWK_E_PARAM;
        }

        if (strncmp(argv[idx], "-cluster", sizeof("-cluster")) == 0) {
            status = parse_unique_uint_arg(
                "-cluster", argv[++idx], &cluster_provided, &params.cluster);
        } else if (strncmp(argv[idx], "-core", sizeof("-core")) == 0) {
            status = parse_unique_uint_arg(
                "-core", argv[++idx], &core_provided, &params.core);
        } else if (strncmp(argv[idx], "-node", sizeof("-node")) == 0) {
            status = parse_unique_uint_arg(
                "-node", argv[++idx], &node_provided, &params.node);
        } else if (strncmp(argv[idx], "-record", sizeof("-record")) == 0) {
            status = parse_unique_uint_arg(
                "-record", argv[++idx], &record_provided, &params.record);
        } else if (strncmp(argv[idx], "-type", sizeof("-type")) == 0) {
            if (type_provided) {
                cli_printf(NONE, "Duplicate -type\n");
                return FWK_E_PARAM;
            }

            params.error_type = parse_error_type(argv[++idx]);
            if (params.error_type == RAS_EINJ_R82AE_ERROR_MAX) {
                cli_printf(NONE, "Invalid R82AE -type: %s\n", argv[idx]);
                return FWK_E_PARAM;
            }
            type_provided = true;
            status = FWK_SUCCESS;
        } else {
            cli_printf(NONE, "Unknown R82AE argument: %s\n", argv[idx]);
            return FWK_E_PARAM;
        }

        if (status != FWK_SUCCESS) {
            return status;
        }
    }

    if ((cluster_provided == false) || (core_provided == false) ||
        (node_provided == false) || (type_provided == false) ||
        (record_provided == false)) {
        cli_printf(NONE, "Missing required R82AE argument\n");
        print_r82ae_usage();
        return FWK_E_PARAM;
    }

    status = validate_cli_params(&params);
    if (status != FWK_SUCCESS) {
        return status;
    }

    return FWK_SUCCESS;
}

int32_t mod_einj_ras_r82ae_inject(void)
{
    struct r82ae_ras_record_regs *status_regs;
    struct r82ae_ras_pfg_regs *pfg_regs;
    uint64_t inject_pfgctl;
    uint64_t ce_misc0_mask;
    uint64_t errxfr;
    uint64_t cec_type;

    pfg_regs = R82AE_PFG_REGS(params.ras_base, params.pfg_record);
    status_regs = R82AE_RAS_RECORD_REGS(params.ras_base, params.pfg_record);

    if (params.error_type == RAS_EINJ_R82AE_ERROR_CE) {
        errxfr = status_regs->ERRXFR;
        cec_type =
            (errxfr & R82AE_RAS_ERR_FR_CEC_MASK) >> R82AE_RAS_ERR_FR_CEC_SHIFT;

        if (cec_type == R82AE_RAS_ERR_FR_CEC_8B_COUNT) {
            ce_misc0_mask = R82AE_RAS_ERR_MISC0_CEC_8B_MASK;
        } else if (cec_type == R82AE_RAS_ERR_FR_CEC_16B_COUNT) {
            ce_misc0_mask = R82AE_RAS_ERR_MISC0_CEC_16B_MASK;
        } else {
            cli_printf(
                NONE,
                "%sR82AE CE prime record %u unsupported ERRXFR.CEC=0x%llx "
                "ERRXFR=0x%llx\n",
                MOD_NAME_EINJ,
                params.pfg_record,
                (unsigned long long)cec_type,
                (unsigned long long)errxfr);
            return FWK_E_SUPPORT;
        }

        status_regs->ERRXMISC0 = status_regs->ERRXMISC0 | ce_misc0_mask;
        BARRIER_DSYNC_FENCE_FULL();
    }

    inject_pfgctl =
        R82AE_RAS_ERR_PFGCTL_CDNEN | error_descs[params.error_type].pfgctl_bit;

    pfg_regs->ERXPFGCDN = R82AE_PFG_COUNTDOWN_ONE;
    pfg_regs->ERXPFGCTL = inject_pfgctl;
    BARRIER_DSYNC_FENCE_FULL();

    return FWK_SUCCESS;
}

static int32_t validate_cli_params(
    struct ras_einj_r82ae_cli_params *parsed_params)
{
    const struct r82ae_node_desc *node_desc;
    struct r82ae_ras_pfg_regs *pfg_regs;
    uint64_t requested_type;

    if (parsed_params == NULL) {
        return FWK_E_PARAM;
    }

#if (APOLLO_QVP_PLATFORM_VARIANT == APOLLO_QVP_VARIANT_FVP) && (APOLLO_QVP_VARIANT_CFG1)
    if (parsed_params->cluster == 1U) {
        cli_printf(NONE, "injecting to CL1 while on CFG1 is not allowed\n");
        return FWK_E_PARAM;
    }
#endif

    parsed_params->ras_base =
        r82ae_ras_base_for_core(parsed_params->cluster, parsed_params->core);
    if (parsed_params->ras_base == 0U) {
        cli_printf(
            NONE,
            "Invalid R82AE cluster/core: CL%u core %u\n",
            parsed_params->cluster,
            parsed_params->core);
        return FWK_E_PARAM;
    }

    if (parsed_params->node > UINT8_MAX) {
        cli_printf(NONE, "Invalid R82AE -node: %u\n", parsed_params->node);
        return FWK_E_PARAM;
    }
    if (parsed_params->record > UINT8_MAX) {
        cli_printf(NONE, "Invalid R82AE -record: %u\n", parsed_params->record);
        return FWK_E_PARAM;
    }
    node_desc = find_node_desc(parsed_params->node);
    if (node_desc == NULL) {
        cli_printf(
            NONE,
            "R82AE CL%u core %u node %u has no injection target\n",
            parsed_params->cluster,
            parsed_params->core,
            parsed_params->node);
        return FWK_E_SUPPORT;
    }

    if ((parsed_params->record < node_desc->first_record) ||
        (parsed_params->record > node_desc->last_record)) {
        cli_printf(
            NONE,
            "R82AE CL%u core %u node %u record %u has no injection target\n",
            parsed_params->cluster,
            parsed_params->core,
            parsed_params->node,
            parsed_params->record);
        return FWK_E_SUPPORT;
    }

    parsed_params->pfg_record = parsed_params->record;

    pfg_regs =
        R82AE_PFG_REGS(parsed_params->ras_base, parsed_params->pfg_record);
    parsed_params->pfgf = pfg_regs->ERXPFGF;
    requested_type = error_descs[parsed_params->error_type].pfgf_bit;

    if ((parsed_params->pfgf & R82AE_RAS_ERR_PFGF_R) == 0U) {
        cli_printf(
            NONE,
            "R82AE CL%u core %u node %u pfg_record %u has no runtime PFG "
            "control (PFGF=0x%llx)\n",
            parsed_params->cluster,
            parsed_params->core,
            parsed_params->node,
            parsed_params->pfg_record,
            (unsigned long long)parsed_params->pfgf);
        return FWK_E_SUPPORT;
    }

    if ((parsed_params->pfgf & requested_type) == 0U) {
        cli_printf(
            NONE,
            "R82AE CL%u core %u node %u pfg_record %u runtime PFG does not "
            "advertise %s (PFGF=0x%llx)\n",
            parsed_params->cluster,
            parsed_params->core,
            parsed_params->node,
            parsed_params->pfg_record,
            error_type_to_string(parsed_params->error_type),
            (unsigned long long)parsed_params->pfgf);
        return FWK_E_SUPPORT;
    }

    return FWK_SUCCESS;
}

static uintptr_t r82ae_ras_base_for_core(uint32_t cluster, uint32_t core)
{
    static const uintptr_t cl1_core_bases[] = {
        SI0_CL1_CORE0_RAS_BASE,
        SI0_CL1_CORE1_RAS_BASE,
        SI0_CL1_CORE2_RAS_BASE,
        SI0_CL1_CORE3_RAS_BASE,
    };

    if ((cluster == 0U) && (core == 0U)) {
        return SI0_CL0_CORE0_RAS_BASE;
    }

    if ((cluster == 1U) && (core < FWK_ARRAY_SIZE(cl1_core_bases))) {
        return cl1_core_bases[core];
    }

    return 0U;
}

static const struct r82ae_node_desc *find_node_desc(uint32_t node)
{
    for (uint32_t idx = 0U; idx < FWK_ARRAY_SIZE(node_descs); idx++) {
        if (node_descs[idx].node == node) {
            return &node_descs[idx];
        }
    }

    return NULL;
}

static enum ras_einj_r82ae_error_type parse_error_type(const char *value)
{
    if (value == NULL) {
        return RAS_EINJ_R82AE_ERROR_MAX;
    }

    for (uint32_t type = 0U; type < FWK_ARRAY_SIZE(error_descs); type++) {
        if (strncmp(
                value,
                error_descs[type].name,
                strlen(error_descs[type].name) + 1U) == 0) {
            return (enum ras_einj_r82ae_error_type)type;
        }
    }

    return RAS_EINJ_R82AE_ERROR_MAX;
}

static bool parse_uint(const char *str, uint32_t *value)
{
    char *endptr;
    const char *parse_str;
    unsigned long parsed;

    if ((str == NULL) || (value == NULL)) {
        return false;
    }

    parse_str = str;
    while (isspace((unsigned char)*parse_str)) {
        parse_str++;
    }

    if (*parse_str == '-') {
        return false;
    }

    errno = 0;
    parsed = strtoul(parse_str, &endptr, 0);
    if ((parse_str == endptr) || (*endptr != '\0') || (errno == ERANGE) ||
        (parsed > UINT_MAX)) {
        return false;
    }

    *value = (uint32_t)parsed;
    return true;
}

static int32_t parse_unique_uint_arg(
    const char *name,
    const char *value,
    bool *provided,
    uint32_t *result)
{
    if ((name == NULL) || (provided == NULL) || (result == NULL)) {
        return FWK_E_PARAM;
    }

    if (*provided) {
        cli_printf(NONE, "Duplicate %s\n", name);
        return FWK_E_PARAM;
    }

    if (!parse_uint(value, result)) {
        cli_printf(NONE, "Invalid R82AE %s\n", name);
        return FWK_E_PARAM;
    }

    *provided = true;
    return FWK_SUCCESS;
}

static const char *error_type_to_string(enum ras_einj_r82ae_error_type type)
{
    if (type >= FWK_ARRAY_SIZE(error_descs)) {
        return "unknown";
    }

    return error_descs[type].name;
}

static void print_r82ae_usage(void)
{
    cli_printf(
        NONE,
        "Usage: einj -ip r82ae -cluster 0 -core 0 | "
        "-cluster 1 -core <0..3> "
        "-node <0|1|4|7|8> "
        "-record <0..9> "
        "-type <ce|uc|de|uer|ueu>\n");
}
