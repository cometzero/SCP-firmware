/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <cli.h>

#include <mod_cmn_cyprus.h>
#include <mod_einj.h>
#include <mod_einj_cmn.h>

#include <fwk_id.h>
#include <fwk_log.h>
#include <fwk_mmio.h>
#include <fwk_module.h>
#include <fwk_module_idx.h>
#include <fwk_status.h>

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define CMN_RAS_ERRSTATUS_OFFSET UINT64_C(0xE010)
#define CMN_RAS_ERRADDR_OFFSET   UINT64_C(0xE018)
#define CMN_RAS_ERRMISC0_OFFSET  UINT64_C(0xE020)
#define CMN_RAS_ERRMISC1_OFFSET  UINT64_C(0xE028)

#define CMN_RAS_ERRSTATUS_NS_OFFSET UINT64_C(0xE050)
#define CMN_RAS_ERRADDR_NS_OFFSET   UINT64_C(0xE058)
#define CMN_RAS_ERRMISC0_NS_OFFSET  UINT64_C(0xE060)
#define CMN_RAS_ERRMISC1_NS_OFFSET  UINT64_C(0xE068)

#define CMN_RAS_ERRPFGF_OFFSET   UINT64_C(0xE800)
#define CMN_RAS_ERRPFGCTL_OFFSET UINT64_C(0xE808)
#define CMN_RAS_ERRPFGCDN_OFFSET UINT64_C(0xE810)

#define CMN_RAS_ERRPFGF_NS_OFFSET   UINT64_C(0xE840)
#define CMN_RAS_ERRPFGCTL_NS_OFFSET UINT64_C(0xE848)
#define CMN_RAS_ERRPFGCDN_NS_OFFSET UINT64_C(0xE850)

#define CMN_RAS_ERRSTATUS_AV (UINT64_C(1) << 31)
#define CMN_RAS_ERRSTATUS_V  (UINT64_C(1) << 30)
#define CMN_RAS_ERRSTATUS_UE (UINT64_C(1) << 29)
#define CMN_RAS_ERRSTATUS_ER (UINT64_C(1) << 28)
#define CMN_RAS_ERRSTATUS_OF (UINT64_C(1) << 27)
#define CMN_RAS_ERRSTATUS_DE (UINT64_C(1) << 23)
#define CMN_RAS_ERRSTATUS_CE (UINT64_C(1) << 24)

/*
 * CMN pseudo-fault injection is programmed through ERRPFGCTL:
 * bit 31 arms pseudo-fault generation, bit 9 requests ER=1 for CE/DE
 * records, and bits 6/5/2 select CE/DE/UEU respectively.
 */
#define CMN_RAS_ERRPFGCTL_PFG_EN (UINT64_C(1) << 31)
#define CMN_RAS_ERRPFGCTL_ER     (UINT64_C(1) << 9)
#define CMN_RAS_ERRPFGCTL_CE_SEL (UINT64_C(1) << 6)
#define CMN_RAS_ERRPFGCTL_DE_SEL (UINT64_C(1) << 5)
#define CMN_RAS_ERRPFGCTL_UE_SEL (UINT64_C(1) << 2)

#define CMN_RAS_ERRPFGCTL_CE \
    (CMN_RAS_ERRPFGCTL_PFG_EN | CMN_RAS_ERRPFGCTL_ER | CMN_RAS_ERRPFGCTL_CE_SEL)
#define CMN_RAS_ERRPFGCTL_DE \
    (CMN_RAS_ERRPFGCTL_PFG_EN | CMN_RAS_ERRPFGCTL_ER | CMN_RAS_ERRPFGCTL_DE_SEL)
#define CMN_RAS_ERRPFGCTL_UEU \
    (CMN_RAS_ERRPFGCTL_PFG_EN | CMN_RAS_ERRPFGCTL_UE_SEL)

#define CMN_RAS_DEFAULT_MAX_LDID 144U
#define CMN_RAS_HNI_DEFAULT_LDID 112U

enum cmn_einj_action {
    CMN_EINJ_ACTION_INJECT,
    CMN_EINJ_ACTION_LIST,
};

enum cmn_einj_record_bank {
    CMN_EINJ_RECORD_BANK_ROOT,
    CMN_EINJ_RECORD_BANK_NS,
};

struct cmn_einj_cli_params {
    enum cmn_einj_action action;
    enum mod_cmn_cyprus_ras_node_type node_type;
    const char *node_label;
    uint64_t errpfgctl;
    const char *error_label;
    enum cmn_einj_record_bank record_bank;
    const char *record_label;
    unsigned int ldid;
    unsigned int max_ldid;
    bool list_both;
};

static int32_t mod_einj_cmn_bind(void);

static const struct mod_cmn_cyprus_ras_api *cmn_ras_api;
static struct cmn_einj_cli_params params;

static const char cmn_help[] =
    "\nCMN-specific arguments:\n"
    "    list [both|hns|hni] [max_ldid]\n"
    "                      list discovered CMN RAS nodes\n"
    "    -node <hns|hni>   CMN RAS node type, default hns\n"
    "    -type <ce|de|ueu> CMN RAS pseudo-fault type, default ce\n"
    "    -ldid <n>         CMN logical device ID, default 0\n"
    "    -record <root|ns>\n"
    "                      CMN RAS record bank, default ns\n"
    "\n"
    "CMN examples:\n"
    "    einj -ip cmn list\n"
    "    einj -ip cmn -node hns -type de -ldid 7 -record ns\n";

const struct einj_ip_ctx cmn_einj_ip_ctx = {
    .name = "cmn",
    .help = cmn_help,
    .bind = mod_einj_cmn_bind,
    .parse_cli = mod_einj_cmn_parse_cli,
    .inject = mod_einj_cmn_inject,
};

static bool parse_uint(const char *str, unsigned int *value)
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

    *value = (unsigned int)parsed;
    return true;
}

static int32_t mod_einj_cmn_bind(void)
{
    int32_t status;

    status = fwk_module_bind(
        FWK_ID_MODULE(FWK_MODULE_IDX_CMN_CYPRUS),
        FWK_ID_API(FWK_MODULE_IDX_CMN_CYPRUS, MOD_CMN_CYPRUS_API_IDX_RAS),
        &cmn_ras_api);
    if (status != FWK_SUCCESS) {
        FWK_LOG_WARN("Failed to bind CMN RAS API: %d", status);
    }

    return status;
}

static int32_t parse_node_type(const char *value)
{
    if (strncmp(value, "hns", sizeof("hns")) == 0) {
        params.node_type = MOD_CMN_CYPRUS_RAS_NODE_TYPE_HN_S;
        params.node_label = "hns";
        return FWK_SUCCESS;
    }

    if (strncmp(value, "hni", sizeof("hni")) == 0) {
        params.node_type = MOD_CMN_CYPRUS_RAS_NODE_TYPE_HN_I;
        params.node_label = "hni";
        return FWK_SUCCESS;
    }

    cli_printf(NONE, "Invalid CMN node type: %s\n", value);
    return FWK_E_PARAM;
}

static int32_t parse_error_type(const char *value)
{
    if (strncmp(value, "ce", sizeof("ce")) == 0) {
        params.errpfgctl = CMN_RAS_ERRPFGCTL_CE;
        params.error_label = "ce";
        return FWK_SUCCESS;
    }

    if (strncmp(value, "de", sizeof("de")) == 0) {
        params.errpfgctl = CMN_RAS_ERRPFGCTL_DE;
        params.error_label = "de";
        return FWK_SUCCESS;
    }

    if (strncmp(value, "ueu", sizeof("ueu")) == 0) {
        params.errpfgctl = CMN_RAS_ERRPFGCTL_UEU;
        params.error_label = "ueu";
        return FWK_SUCCESS;
    }

    cli_printf(NONE, "Invalid CMN error type: %s\n", value);
    return FWK_E_PARAM;
}

static int32_t parse_record_bank(const char *value)
{
    if (strncmp(value, "root", sizeof("root")) == 0) {
        params.record_bank = CMN_EINJ_RECORD_BANK_ROOT;
        params.record_label = "root";
        return FWK_SUCCESS;
    }

    if (strncmp(value, "ns", sizeof("ns")) == 0) {
        params.record_bank = CMN_EINJ_RECORD_BANK_NS;
        params.record_label = "ns";
        return FWK_SUCCESS;
    }

    cli_printf(NONE, "Invalid CMN record bank: %s\n", value);
    return FWK_E_PARAM;
}

static unsigned int default_max_ldid(void)
{
    return (params.node_type == MOD_CMN_CYPRUS_RAS_NODE_TYPE_HN_I) ?
        CMN_RAS_HNI_DEFAULT_LDID :
        CMN_RAS_DEFAULT_MAX_LDID;
}

static int32_t parse_list_cli(int32_t argc, char **argv)
{
    params.action = CMN_EINJ_ACTION_LIST;
    params.list_both = true;
    params.max_ldid = CMN_RAS_DEFAULT_MAX_LDID;

    if (argc >= 2) {
        if (strncmp(argv[1], "both", sizeof("both")) == 0) {
            params.list_both = true;
        } else {
            params.list_both = false;
            if (parse_node_type(argv[1]) != FWK_SUCCESS) {
                return FWK_E_PARAM;
            }
            params.max_ldid = default_max_ldid();
        }
    }

    if ((argc >= 3) && !parse_uint(argv[2], &params.max_ldid)) {
        cli_printf(NONE, "Invalid max_ldid: %s\n", argv[2]);
        return FWK_E_PARAM;
    }

    return FWK_SUCCESS;
}

int32_t mod_einj_cmn_parse_cli(int32_t argc, char **argv)
{
    memset(&params, 0, sizeof(params));

    params.action = CMN_EINJ_ACTION_INJECT;
    params.node_type = MOD_CMN_CYPRUS_RAS_NODE_TYPE_HN_S;
    params.node_label = "hns";
    params.error_label = "ce";
    params.errpfgctl = CMN_RAS_ERRPFGCTL_CE;
    params.record_bank = CMN_EINJ_RECORD_BANK_NS;
    params.record_label = "ns";

    if (argc <= 0) {
        cli_printf(
            NONE,
            "Usage: einj -ip cmn list [both|hns|hni] [max_ldid]\n"
            "       einj -ip cmn -node <hns|hni> -type <ce|de|ueu> "
            "[-ldid n] [-record <root|ns>]\n");
        return FWK_E_PARAM;
    }

    if (strncmp(argv[0], "list", sizeof("list")) == 0) {
        return parse_list_cli(argc, argv);
    }

    for (int32_t idx = 0; idx < argc; idx++) {
        if ((idx + 1) >= argc) {
            cli_printf(NONE, "Missing value for %s\n", argv[idx]);
            return FWK_E_PARAM;
        }

        if (strncmp(argv[idx], "-node", sizeof("-node")) == 0) {
            if (parse_node_type(argv[++idx]) != FWK_SUCCESS) {
                return FWK_E_PARAM;
            }
        } else if (strncmp(argv[idx], "-type", sizeof("-type")) == 0) {
            if (parse_error_type(argv[++idx]) != FWK_SUCCESS) {
                return FWK_E_PARAM;
            }
        } else if (strncmp(argv[idx], "-ldid", sizeof("-ldid")) == 0) {
            if (!parse_uint(argv[++idx], &params.ldid)) {
                cli_printf(NONE, "Invalid LDID: %s\n", argv[idx]);
                return FWK_E_PARAM;
            }
        } else if (strncmp(argv[idx], "-record", sizeof("-record")) == 0) {
            if (parse_record_bank(argv[++idx]) != FWK_SUCCESS) {
                return FWK_E_PARAM;
            }
        } else {
            cli_printf(NONE, "Unknown CMN argument: %s\n", argv[idx]);
            return FWK_E_PARAM;
        }
    }

    return FWK_SUCCESS;
}

static int32_t list_nodes(
    enum mod_cmn_cyprus_ras_node_type type,
    const char *label,
    unsigned int max_ldid)
{
    bool found = false;

    cli_printf(
        NONE,
        "%sCMN RAS list: node=%s max_ldid=%u\n",
        MOD_NAME_EINJ,
        label,
        max_ldid);

    for (unsigned int ldid = 0U; ldid < max_ldid; ldid++) {
        uintptr_t node_base;

        if (cmn_ras_api->get_ras_node_base(type, ldid, &node_base) ==
            FWK_SUCCESS) {
            cli_printf(
                NONE,
                "%sCMN RAS node=%s ldid=%u base=0x%lx\n",
                MOD_NAME_EINJ,
                label,
                ldid,
                (unsigned long)node_base);
            found = true;
        }
    }

    if (!found) {
        cli_printf(NONE, "%sNo CMN %s nodes found\n", MOD_NAME_EINJ, label);
    }

    return FWK_SUCCESS;
}

static void log_errstatus(const char *label, uint64_t errstatus)
{
    FWK_LOG_INFO(
        MOD_NAME_EINJ
        "CMN %s ERRSTATUS fields: V=%u ER=%u AV=%u OF=%u CE=%u DE=%u UE=%u",
        label,
        (errstatus & CMN_RAS_ERRSTATUS_V) ? 1U : 0U,
        (errstatus & CMN_RAS_ERRSTATUS_ER) ? 1U : 0U,
        (errstatus & CMN_RAS_ERRSTATUS_AV) ? 1U : 0U,
        (errstatus & CMN_RAS_ERRSTATUS_OF) ? 1U : 0U,
        (errstatus & CMN_RAS_ERRSTATUS_CE) ? 1U : 0U,
        (errstatus & CMN_RAS_ERRSTATUS_DE) ? 1U : 0U,
        (errstatus & CMN_RAS_ERRSTATUS_UE) ? 1U : 0U);
}

struct cmn_ras_record_bank_reg {
    const char *label;
    uint64_t errstatus_offset;
    uint64_t erraddr_offset;
    uint64_t errmisc0_offset;
    uint64_t errmisc1_offset;
    uint64_t errpfgf_offset;
    uint64_t errpfgctl_offset;
    uint64_t errpfgcdn_offset;
};

static const struct cmn_ras_record_bank_reg cmn_root_bank = {
    .label = "root",
    .errstatus_offset = CMN_RAS_ERRSTATUS_OFFSET,
    .erraddr_offset = CMN_RAS_ERRADDR_OFFSET,
    .errmisc0_offset = CMN_RAS_ERRMISC0_OFFSET,
    .errmisc1_offset = CMN_RAS_ERRMISC1_OFFSET,
    .errpfgf_offset = CMN_RAS_ERRPFGF_OFFSET,
    .errpfgctl_offset = CMN_RAS_ERRPFGCTL_OFFSET,
    .errpfgcdn_offset = CMN_RAS_ERRPFGCDN_OFFSET,
};

static const struct cmn_ras_record_bank_reg cmn_ns_bank = {
    .label = "ns",
    .errstatus_offset = CMN_RAS_ERRSTATUS_NS_OFFSET,
    .erraddr_offset = CMN_RAS_ERRADDR_NS_OFFSET,
    .errmisc0_offset = CMN_RAS_ERRMISC0_NS_OFFSET,
    .errmisc1_offset = CMN_RAS_ERRMISC1_NS_OFFSET,
    .errpfgf_offset = CMN_RAS_ERRPFGF_NS_OFFSET,
    .errpfgctl_offset = CMN_RAS_ERRPFGCTL_NS_OFFSET,
    .errpfgcdn_offset = CMN_RAS_ERRPFGCDN_NS_OFFSET,
};

static int32_t inject_record_bank(
    uintptr_t node_base,
    const struct cmn_ras_record_bank_reg *bank)
{
    uint64_t errstatus;
    uint64_t erraddr;
    uint64_t errmisc0;
    uint64_t errmisc1;

    FWK_LOG_INFO(
        MOD_NAME_EINJ "CMN %s ERRPFGF=0x%lx",
        bank->label,
        (unsigned long)fwk_mmio_read_64(node_base + bank->errpfgf_offset));

    fwk_mmio_write_64(node_base + bank->errstatus_offset, UINT64_MAX);
    fwk_mmio_write_64(node_base + bank->errpfgcdn_offset, 1U);
    fwk_mmio_write_64(node_base + bank->errpfgctl_offset, params.errpfgctl);

    errstatus = fwk_mmio_read_64(node_base + bank->errstatus_offset);
    erraddr = fwk_mmio_read_64(node_base + bank->erraddr_offset);
    errmisc0 = fwk_mmio_read_64(node_base + bank->errmisc0_offset);
    errmisc1 = fwk_mmio_read_64(node_base + bank->errmisc1_offset);

    FWK_LOG_INFO(
        MOD_NAME_EINJ
        "CMN %s ERRSTATUS=0x%lx ERRADDR=0x%lx "
        "ERRMISC0=0x%lx ERRMISC1=0x%lx",
        bank->label,
        (unsigned long)errstatus,
        (unsigned long)erraddr,
        (unsigned long)errmisc0,
        (unsigned long)errmisc1);
    log_errstatus(bank->label, errstatus);

    return FWK_SUCCESS;
}

int32_t mod_einj_cmn_inject(void)
{
    int32_t status;
    uintptr_t node_base;

    if (cmn_ras_api == NULL) {
        cli_printf(NONE, "%sCMN RAS API is not bound\n", MOD_NAME_EINJ);
        return FWK_E_STATE;
    }

    if (params.action == CMN_EINJ_ACTION_LIST) {
        if (params.list_both) {
            status = list_nodes(
                MOD_CMN_CYPRUS_RAS_NODE_TYPE_HN_S, "hns", params.max_ldid);
            if (status != FWK_SUCCESS) {
                return status;
            }

            return list_nodes(
                MOD_CMN_CYPRUS_RAS_NODE_TYPE_HN_I, "hni", params.max_ldid);
        }

        return list_nodes(params.node_type, params.node_label, params.max_ldid);
    }

    status = cmn_ras_api->get_ras_node_base(
        params.node_type, params.ldid, &node_base);
    if (status != FWK_SUCCESS) {
        cli_printf(
            NONE,
            "%sNo CMN node base for %s LDID=%u status=%d\n",
            MOD_NAME_EINJ,
            params.node_label,
            params.ldid,
            status);
        return status;
    }

    FWK_LOG_INFO(
        MOD_NAME_EINJ "CMN inject node=%s ldid=%u base=0x%lx type=%s record=%s",
        params.node_label,
        params.ldid,
        (unsigned long)node_base,
        params.error_label,
        params.record_label);

    if (params.record_bank == CMN_EINJ_RECORD_BANK_ROOT) {
        return inject_record_bank(node_base, &cmn_root_bank);
    }

    return inject_record_bank(node_base, &cmn_ns_bank);
}
