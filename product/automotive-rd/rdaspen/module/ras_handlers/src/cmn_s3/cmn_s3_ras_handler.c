/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "cper/cper.h"
#include "cper/cper_types.h"
#include "internal/cmn_s3/cmn_s3_ras_handler.h"
#include "internal/ras_defines.h"
#include "internal/sram_handler.h"

#include <mod_cmn_cyprus.h>

#include <fwk_log.h>
#include <fwk_macros.h>
#include <fwk_mmio.h>
#include <fwk_status.h>

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define CMN_S3_RAS_NAME "[CMN_S3_RAS] "

#define CMN_S3_ERRGSR_SRA_BASE   UINT64_C(0x4E00)
#define CMN_S3_ERRGSR_SRA_STRIDE UINT64_C(0x1000)

#define CMN_S3_ERRSTATUS_SRA_BASE         UINT64_C(0x4000)
#define CMN_S3_ERRSTATUS_SRA_STRIDE_SRA   UINT64_C(0x1000)
#define CMN_S3_ERRSTATUS_SRA_STRIDE_ENTRY UINT64_C(0x40)

#define CMN_S3_SRA_ENTRY_COUNT  56U
#define CMN_S3_ERRGSR_BITS_MASK UINT64_C(0x00FFFFFFFFFFFFFF)

#define CMN_S3_SRA_ERRSTATUS_V   (UINT64_C(1) << 30)
#define CMN_S3_SRA_ERRSTATUS_ERI (UINT64_C(1) << 29)
#define CMN_S3_SRA_ERRSTATUS_FHI (UINT64_C(1) << 24)

#define CMN_S3_NODE_RAS_OFFSET UINT64_C(0xE000)

#define CMN_S3_ERRSTATUS_AV        (UINT64_C(1) << 31)
#define CMN_S3_ERRSTATUS_V         (UINT64_C(1) << 30)
#define CMN_S3_ERRSTATUS_UE        (UINT64_C(1) << 29)
#define CMN_S3_ERRSTATUS_ER        (UINT64_C(1) << 28)
#define CMN_S3_ERRSTATUS_OF        (UINT64_C(1) << 27)
#define CMN_S3_ERRSTATUS_DE        (UINT64_C(1) << 23)
#define CMN_S3_ERRSTATUS_CE        (UINT64_C(1) << 24)
#define CMN_S3_ERRSTATUS_SERR_MASK UINT64_C(0xFF)

#define CMN_S3_ERRCTLR_ED  (UINT64_C(1) << 8)
#define CMN_S3_ERRCTLR_FHI (UINT64_C(1) << 3)
#define CMN_S3_ERRCTLR_EN  (UINT64_C(1) << 0)

#define CMN_S3_ERRCTLR_ENABLE_FHI \
    (CMN_S3_ERRCTLR_ED | CMN_S3_ERRCTLR_FHI | CMN_S3_ERRCTLR_EN)

#define CMN_S3_AP_FFH_NOTIFY_INTID 90U
#define GICD_ISPENDR_BASE          UINT32_C(0x200)
#define GICD_SPI_REG_BITS          32U
#define GICD_SPI_REG_STRIDE        4U

#define CMN_S3_ESTATUS_BLOCK_STATUS_UNCORRECTABLE FWK_BIT(0)
#define CMN_S3_ESTATUS_BLOCK_STATUS_CORRECTABLE   FWK_BIT(1)
#define CMN_S3_ESTATUS_BLOCK_STATUS_ENTRY_COUNT   FWK_BIT(4)

struct cmn_s3_ras_context {
    const struct ras_context *ras_ctx;
    bool processing;
    unsigned int snapshots_pending;
};

struct cmn_s3_sra_status_reg {
    uint8_t RESERVED0[0x10];
    FWK_RW uint64_t ERRSTATUS;
};

struct cmn_s3_sra_group_reg {
    FWK_R uint64_t ERRGSR;
};

struct cmn_s3_node_ras_reg {
    FWK_R uint64_t ERRFR;
    FWK_RW uint64_t ERRCTLR;
    FWK_RW uint64_t ERRSTATUS;
    FWK_R uint64_t ERRADDR;
    FWK_R uint64_t ERRMISC0;
    FWK_R uint64_t ERRMISC1;
    uint8_t RESERVED0[0x10];
    FWK_R uint64_t ERRFR_NS;
    FWK_RW uint64_t ERRCTLR_NS;
    FWK_RW uint64_t ERRSTATUS_NS;
    FWK_R uint64_t ERRADDR_NS;
    FWK_R uint64_t ERRMISC0_NS;
    FWK_R uint64_t ERRMISC1_NS;
    uint8_t RESERVED1[0xD90];
    FWK_R uint64_t ERRGSR;
};

#pragma pack(push, 1)
struct cmn_s3_estatus_generic_status {
    uint32_t block_status;
    uint32_t raw_data_offset;
    uint32_t raw_data_length;
    uint32_t data_length;
    uint32_t error_severity;
};

struct cmn_s3_estatus_generic_data {
    uint8_t section_type[CPER_UUID_SIZE];
    uint32_t error_severity;
    uint16_t revision;
    uint8_t validation_bits;
    uint8_t flags;
    uint32_t error_data_length;
    uint8_t fru_id[CPER_UUID_SIZE];
    uint8_t fru_text[CPER_FRU_TEXT_SIZE];
};
#pragma pack(pop)

struct cmn_s3_sra_map {
    unsigned int sra_idx;
    enum mod_cmn_cyprus_ras_node_type node_type;
    unsigned int ldid_base;
    const char *node_name;
};

static const struct cmn_s3_sra_map cmn_s3_sra_map[] = {
    { 3U, MOD_CMN_CYPRUS_RAS_NODE_TYPE_HN_S, 0U, "HN-S" },
    { 4U, MOD_CMN_CYPRUS_RAS_NODE_TYPE_HN_S, 56U, "HN-S" },
    { 5U, MOD_CMN_CYPRUS_RAS_NODE_TYPE_HN_S, 112U, "HN-S" },
    { 6U, MOD_CMN_CYPRUS_RAS_NODE_TYPE_HN_I, 0U, "HN-I" },
    { 7U, MOD_CMN_CYPRUS_RAS_NODE_TYPE_HN_I, 56U, "HN-I" },
};

static struct cmn_s3_ras_context cmn_ctx;

static struct cmn_s3_sra_status_reg *get_sra_status_reg(
    uintptr_t periphbase,
    unsigned int sra_idx,
    unsigned int bit_idx)
{
    return (
        struct cmn_s3_sra_status_reg
            *)(periphbase + CMN_S3_ERRSTATUS_SRA_BASE + (CMN_S3_ERRSTATUS_SRA_STRIDE_SRA * sra_idx) + (CMN_S3_ERRSTATUS_SRA_STRIDE_ENTRY * bit_idx));
}

static struct cmn_s3_sra_group_reg *get_sra_group_reg(
    uintptr_t periphbase,
    unsigned int sra_idx)
{
    return (
        struct cmn_s3_sra_group_reg
            *)(periphbase + CMN_S3_ERRGSR_SRA_BASE + (CMN_S3_ERRGSR_SRA_STRIDE * sra_idx));
}

static struct cmn_s3_node_ras_reg *get_node_ras_reg(uintptr_t node_base)
{
    return (struct cmn_s3_node_ras_reg *)(node_base + CMN_S3_NODE_RAS_OFFSET);
}

static void configure_node_ras_reporting(uintptr_t node_base)
{
    struct cmn_s3_node_ras_reg *ras_reg = get_node_ras_reg(node_base);

    ras_reg->ERRCTLR = CMN_S3_ERRCTLR_ENABLE_FHI;
    ras_reg->ERRCTLR_NS = CMN_S3_ERRCTLR_ENABLE_FHI;
}

static void configure_cmn_ras_reporting(void)
{
    int status;
    uintptr_t node_base;

    for (unsigned int idx = 0U; idx < FWK_ARRAY_SIZE(cmn_s3_sra_map); idx++) {
        for (unsigned int bit_idx = 0U; bit_idx < CMN_S3_SRA_ENTRY_COUNT;
             bit_idx++) {
            status = cmn_ctx.ras_ctx->cmn_ras_api->get_ras_node_base(
                cmn_s3_sra_map[idx].node_type,
                cmn_s3_sra_map[idx].ldid_base + bit_idx,
                &node_base);
            if (status == FWK_SUCCESS) {
                configure_node_ras_reporting(node_base);
            }
        }
    }
}

static void clear_sra_errstatus(
    uintptr_t periphbase,
    unsigned int sra_idx,
    unsigned int bit_idx)
{
    struct cmn_s3_sra_status_reg *sra_status =
        get_sra_status_reg(periphbase, sra_idx, bit_idx);
    uint64_t status = sra_status->ERRSTATUS;
    uint64_t clear_mask = status &
        (CMN_S3_SRA_ERRSTATUS_V | CMN_S3_SRA_ERRSTATUS_ERI |
         CMN_S3_SRA_ERRSTATUS_FHI);

    if (clear_mask != 0U) {
        sra_status->ERRSTATUS = clear_mask;
    }
}

static void collect_node_record(
    uintptr_t node_base,
    bool ns,
    uint64_t record[CPER_RAS_NODE_ERROR_REGISTERS_COUNT])
{
    struct cmn_s3_node_ras_reg *ras_reg = get_node_ras_reg(node_base);

    record[ARM_RAS_ERROR_REG_INDEX_FR] =
        ns ? ras_reg->ERRFR_NS : ras_reg->ERRFR;
    record[ARM_RAS_ERROR_REG_INDEX_CTLR] =
        ns ? ras_reg->ERRCTLR_NS : ras_reg->ERRCTLR;
    record[ARM_RAS_ERROR_REG_INDEX_STATUS] =
        ns ? ras_reg->ERRSTATUS_NS : ras_reg->ERRSTATUS;
    record[ARM_RAS_ERROR_REG_INDEX_ADDR] =
        ns ? ras_reg->ERRADDR_NS : ras_reg->ERRADDR;
    record[ARM_RAS_ERROR_REG_INDEX_MISC_0] =
        ns ? ras_reg->ERRMISC0_NS : ras_reg->ERRMISC0;
    record[ARM_RAS_ERROR_REG_INDEX_MISC_1] =
        ns ? ras_reg->ERRMISC1_NS : ras_reg->ERRMISC1;
}

static void notify_ap_cper_ready(void)
{
    uint32_t reg_idx = CMN_S3_AP_FFH_NOTIFY_INTID / GICD_SPI_REG_BITS;
    uint32_t bit_idx = CMN_S3_AP_FFH_NOTIFY_INTID % GICD_SPI_REG_BITS;

    fwk_mmio_write_32(
        AP_GICD_BASE_VIEW0 + GICD_ISPENDR_BASE +
            (reg_idx * GICD_SPI_REG_STRIDE),
        FWK_BIT(bit_idx));
}

static int32_t update_cmn_cper_severity(
    cper_record_t *cper_record,
    uint64_t errstatus)
{
    uint32_t severity;

    if (cper_record == NULL) {
        return FWK_E_PARAM;
    }

    if ((errstatus & CMN_S3_ERRSTATUS_CE) != 0U) {
        severity = CPER_ERROR_SEVERITY_CORRECTED;
    } else if ((errstatus & CMN_S3_ERRSTATUS_DE) != 0U) {
        severity = CPER_ERROR_SEVERITY_RECOVERABLE;
    } else if ((errstatus & CMN_S3_ERRSTATUS_UE) != 0U) {
        severity = CPER_ERROR_SEVERITY_FATAL;
    } else {
        return FWK_E_DATA;
    }

    cper_record->cper_header.record_header.error_severity = severity;
    cper_record->cper_header.section_desc[0].section_severity = severity;

    return FWK_SUCCESS;
}

static uint32_t get_estatus_block_status(const cper_record_t *cper_record)
{
    uint32_t status = CMN_S3_ESTATUS_BLOCK_STATUS_ENTRY_COUNT;

    if (cper_record->cper_header.record_header.error_severity ==
        CPER_ERROR_SEVERITY_CORRECTED) {
        status |= CMN_S3_ESTATUS_BLOCK_STATUS_CORRECTABLE;
    } else {
        status |= CMN_S3_ESTATUS_BLOCK_STATUS_UNCORRECTABLE;
    }

    return status;
}

static int32_t write_estatus_for_cper(const cper_record_t *cper_record)
{
    const cper_section_descriptor_t *section_desc;
    struct cmn_s3_estatus_generic_status *estatus;
    struct cmn_s3_estatus_generic_data *gdata;
    uint8_t *buffer = (uint8_t *)SRAM_RAS_CPER_BASE;
    uint8_t *payload;
    size_t section_length;
    size_t estatus_length;

    if (cper_record == NULL) {
        return FWK_E_PARAM;
    }

    section_desc = &cper_record->cper_header.section_desc[0];
    section_length = section_desc->section_length;

    if ((section_desc->section_offset > sizeof(*cper_record)) ||
        (section_length >
         (sizeof(*cper_record) - section_desc->section_offset))) {
        return FWK_E_DATA;
    }

    estatus_length = sizeof(*estatus) + sizeof(*gdata) + section_length;

    if (estatus_length > SRAM_RAS_CPER_SIZE) {
        FWK_LOG_WARN(
            CMN_S3_RAS_NAME "estatus block is too large len=%zu",
            estatus_length);
        return FWK_E_SIZE;
    }

    memset(buffer, 0, estatus_length);

    estatus = (struct cmn_s3_estatus_generic_status *)buffer;
    gdata = (struct cmn_s3_estatus_generic_data *)(estatus + 1);
    payload = (uint8_t *)(gdata + 1);

    estatus->raw_data_offset = 0U;
    estatus->raw_data_length = 0U;
    estatus->data_length = (uint32_t)(sizeof(*gdata) + section_length);
    estatus->error_severity =
        cper_record->cper_header.record_header.error_severity;

    memcpy(gdata->section_type, section_desc->section_type, CPER_UUID_SIZE);
    gdata->error_severity = section_desc->section_severity;
    gdata->revision = section_desc->revision;
    gdata->validation_bits = section_desc->validation_bits;
    gdata->flags = (uint8_t)section_desc->flags;
    gdata->error_data_length = (uint32_t)section_length;
    memcpy(gdata->fru_id, section_desc->fru_id, CPER_UUID_SIZE);
    memcpy(gdata->fru_text, section_desc->fru_text, CPER_FRU_TEXT_SIZE);
    memcpy(
        payload,
        ((const uint8_t *)cper_record) + section_desc->section_offset,
        section_length);

    __atomic_thread_fence(__ATOMIC_RELEASE);
    estatus->block_status = get_estatus_block_status(cper_record);

    return FWK_SUCCESS;
}

static int32_t generate_cper_for_record(uint64_t *record)
{
    int status;
    cper_record_t cper_record;
    cper_generate_params_t cper_input = {
        .buffer = (uint8_t *)&cper_record,
        .buffer_size = sizeof(cper_record),
        .error_records = record,
        .num_error_records = CPER_RAS_NODE_ERROR_REGISTERS_COUNT,
        .type = CPER_TYPE_ARM_RAS_NODE,
        .component_type = CPER_RAS_COMPONENT_TYPE_VENDOR_DEFINED_ERROR,
        .power_status = 0U,
    };

    status = cper_generate(cper_input);
    if (status != CPER_SUCCESS) {
        FWK_LOG_WARN(CMN_S3_RAS_NAME "cper_generate failed status=%d", status);
        return status;
    }

    status = update_cmn_cper_severity(
        &cper_record, record[ARM_RAS_ERROR_REG_INDEX_STATUS]);
    if (status != FWK_SUCCESS) {
        return status;
    }

    status = write_estatus_for_cper(&cper_record);
    if (status != FWK_SUCCESS) {
        return status;
    }

    notify_ap_cper_ready();

    return FWK_SUCCESS;
}

#if FWK_LOG_LEVEL <= FWK_LOG_LEVEL_INFO
static void log_node_record(
    const char *node_name,
    unsigned int ldid,
    bool ns,
    const uint64_t *record)
{
    uint64_t errstatus = record[ARM_RAS_ERROR_REG_INDEX_STATUS];

    FWK_LOG_INFO(
        CMN_S3_RAS_NAME
        "%s LDID=%u %s ERRSTATUS=0x%lx ERRADDR=0x%lx ERRMISC0=0x%lx "
        "ERRMISC1=0x%lx",
        node_name,
        ldid,
        ns ? "NS" : "Root",
        (unsigned long)errstatus,
        (unsigned long)record[ARM_RAS_ERROR_REG_INDEX_ADDR],
        (unsigned long)record[ARM_RAS_ERROR_REG_INDEX_MISC_0],
        (unsigned long)record[ARM_RAS_ERROR_REG_INDEX_MISC_1]);
    FWK_LOG_INFO(
        CMN_S3_RAS_NAME
        "%s LDID=%u %s V=%u ER=%u AV=%u OF=%u CE=%u DE=%u UE=%u",
        node_name,
        ldid,
        ns ? "NS" : "Root",
        (errstatus & CMN_S3_ERRSTATUS_V) ? 1U : 0U,
        (errstatus & CMN_S3_ERRSTATUS_ER) ? 1U : 0U,
        (errstatus & CMN_S3_ERRSTATUS_AV) ? 1U : 0U,
        (errstatus & CMN_S3_ERRSTATUS_OF) ? 1U : 0U,
        (errstatus & CMN_S3_ERRSTATUS_CE) ? 1U : 0U,
        (errstatus & CMN_S3_ERRSTATUS_DE) ? 1U : 0U,
        (errstatus & CMN_S3_ERRSTATUS_UE) ? 1U : 0U);
}
#else
#    define log_node_record(...)
#endif

static int32_t handle_node_record(
    const char *node_name,
    unsigned int ldid,
    uintptr_t node_base,
    bool ns)
{
    int reset_status;
    int status;
    struct cmn_s3_node_ras_reg *ras_reg = get_node_ras_reg(node_base);
    uint64_t record[CPER_RAS_NODE_ERROR_REGISTERS_COUNT];
    bool ueu;

    if (node_name == NULL) {
        return FWK_E_PARAM;
    }

    collect_node_record(node_base, ns, record);
    if ((record[ARM_RAS_ERROR_REG_INDEX_STATUS] & CMN_S3_ERRSTATUS_V) == 0U) {
        return FWK_SUCCESS;
    }

    log_node_record(node_name, ldid, ns, record);
    ueu = ((record[ARM_RAS_ERROR_REG_INDEX_STATUS] & CMN_S3_ERRSTATUS_UE) !=
           0U) &&
        (((record[ARM_RAS_ERROR_REG_INDEX_STATUS] &
           ARM_ERROR_STATUS_UET_MASK) >>
          ARM_ERROR_STATUS_UET_BIT) == ARM_ERROR_STATUS_UET_UEU);

    if (ns) {
        status = generate_cper_for_record(record);
    } else {
        FWK_LOG_DEBUG(
            CMN_S3_RAS_NAME "%s LDID=%u Root record is not emitted to CPER",
            node_name,
            ldid);
        status = FWK_SUCCESS;
    }

    if (ns) {
        ras_reg->ERRSTATUS_NS = record[ARM_RAS_ERROR_REG_INDEX_STATUS] &
            ~CMN_S3_ERRSTATUS_SERR_MASK;
    } else {
        ras_reg->ERRSTATUS = record[ARM_RAS_ERROR_REG_INDEX_STATUS] &
            ~CMN_S3_ERRSTATUS_SERR_MASK;
    }

    if (ueu) {
        FWK_LOG_CRIT(
            CMN_S3_RAS_NAME "%s LDID=%u %s UEU detected, requesting cold reset",
            node_name,
            ldid,
            ns ? "NS" : "Root");

        reset_status = mod_ras_request_cold_reset();
        if (reset_status != FWK_SUCCESS) {
            FWK_LOG_ERR(
                CMN_S3_RAS_NAME "cold reset request failed status=%d",
                reset_status);
            return reset_status;
        }
    }

    return status;
}

#if FWK_LOG_LEVEL <= FWK_LOG_LEVEL_INFO
static void log_sra_status(
    uintptr_t periphbase,
    const struct cmn_s3_sra_map *map,
    unsigned int bit_idx)
{
    struct cmn_s3_sra_status_reg *sra_status =
        get_sra_status_reg(periphbase, map->sra_idx, bit_idx);
    uint64_t status = sra_status->ERRSTATUS;

    FWK_LOG_INFO(
        CMN_S3_RAS_NAME "SRA%u LDID=%u node=%s V=%u ERI=%u FHI=%u",
        map->sra_idx,
        map->ldid_base + bit_idx,
        map->node_name,
        (status & CMN_S3_SRA_ERRSTATUS_V) ? 1U : 0U,
        (status & CMN_S3_SRA_ERRSTATUS_ERI) ? 1U : 0U,
        (status & CMN_S3_SRA_ERRSTATUS_FHI) ? 1U : 0U);
}
#else
#    define log_sra_status(...)
#endif

static int32_t handle_sra_entry(
    const struct cmn_s3_sra_map *map,
    unsigned int bit_idx,
    uintptr_t periphbase)
{
    int status;
    int first_error = FWK_SUCCESS;
    unsigned int ldid;
    uintptr_t node_base;
    uint64_t errgsr;
    uint64_t root_status;
    uint64_t ns_status;
    uint64_t sra_status;
    struct cmn_s3_sra_status_reg *sra_reg;
    struct cmn_s3_node_ras_reg *ras_reg;

    if (map == NULL) {
        return FWK_E_PARAM;
    }

    ldid = map->ldid_base + bit_idx;
    sra_reg = get_sra_status_reg(periphbase, map->sra_idx, bit_idx);
    sra_status = sra_reg->ERRSTATUS;
    if ((sra_status &
         (CMN_S3_SRA_ERRSTATUS_V | CMN_S3_SRA_ERRSTATUS_ERI |
          CMN_S3_SRA_ERRSTATUS_FHI)) == 0U) {
        return FWK_SUCCESS;
    }

    status = cmn_ctx.ras_ctx->cmn_ras_api->get_ras_node_base(
        map->node_type, ldid, &node_base);
    if (status != FWK_SUCCESS) {
        FWK_LOG_INFO(
            CMN_S3_RAS_NAME "skip unmapped %s LDID=%u status=%d",
            map->node_name,
            ldid,
            status);
        clear_sra_errstatus(periphbase, map->sra_idx, bit_idx);
        return status;
    }

    log_sra_status(periphbase, map, bit_idx);

    ras_reg = get_node_ras_reg(node_base);
    errgsr = ras_reg->ERRGSR;
    root_status = ras_reg->ERRSTATUS;
    ns_status = ras_reg->ERRSTATUS_NS;

    /*
     * Clear the reporting SRA status before the downstream node status so
     * newly generated records are not missed.
     */
    clear_sra_errstatus(periphbase, map->sra_idx, bit_idx);

    if (((errgsr & UINT64_C(0x1)) != 0U) ||
        ((root_status & CMN_S3_ERRSTATUS_V) != 0U)) {
        status = handle_node_record(map->node_name, ldid, node_base, false);
        if (status != FWK_SUCCESS) {
            first_error = status;
        }
    }

    if (((errgsr & UINT64_C(0x2)) != 0U) ||
        ((ns_status & CMN_S3_ERRSTATUS_V) != 0U)) {
        status = handle_node_record(map->node_name, ldid, node_base, true);
        if ((status != FWK_SUCCESS) && (first_error == FWK_SUCCESS)) {
            first_error = status;
        }
    }

    return first_error;
}

static int32_t scan_sra_group(
    const struct cmn_s3_sra_map *map,
    uintptr_t periphbase)
{
    int status;
    int first_error = FWK_SUCCESS;
    uint64_t pending;
    bool found_from_errgsr = false;
    struct cmn_s3_sra_group_reg *sra_group =
        get_sra_group_reg(periphbase, map->sra_idx);

    pending = sra_group->ERRGSR;
    pending &= CMN_S3_ERRGSR_BITS_MASK;

    while (pending != 0U) {
        unsigned int bit_idx = __builtin_ctzll(pending);

        pending &= pending - 1U;
        found_from_errgsr = true;

        status = handle_sra_entry(map, bit_idx, periphbase);
        if ((status != FWK_SUCCESS) && (first_error == FWK_SUCCESS)) {
            first_error = status;
        }
    }

    if (found_from_errgsr) {
        return first_error;
    }

    for (unsigned int bit_idx = 0U; bit_idx < CMN_S3_SRA_ENTRY_COUNT;
         bit_idx++) {
        status = handle_sra_entry(map, bit_idx, periphbase);
        if ((status != FWK_SUCCESS) && (first_error == FWK_SUCCESS)) {
            first_error = status;
        }
    }

    return first_error;
}

static int32_t process_cmn_ras(void)
{
    int status;
    int first_error = FWK_SUCCESS;
    uintptr_t periphbase;

    if (cmn_ctx.ras_ctx == NULL) {
        FWK_LOG_ERR(CMN_S3_RAS_NAME "RAS context is not available");
        return FWK_E_STATE;
    }

    if (cmn_ctx.ras_ctx->cmn_ras_api == NULL) {
        FWK_LOG_ERR(CMN_S3_RAS_NAME "CMN RAS API is not available");
        return FWK_E_STATE;
    }

    periphbase = cmn_ctx.ras_ctx->cmn_ras_api->get_periphbase();
    if (periphbase == 0U) {
        return FWK_E_DATA;
    }

    for (unsigned int idx = 0U; idx < FWK_ARRAY_SIZE(cmn_s3_sra_map); idx++) {
        status = scan_sra_group(&cmn_s3_sra_map[idx], periphbase);
        if ((status != FWK_SUCCESS) && (first_error == FWK_SUCCESS)) {
            first_error = status;
        }
    }

    return first_error;
}

static int32_t process_cmn_ras_if_idle(bool *proc_in_progress)
{
    int32_t status;

    if (cmn_ctx.processing) {
        if (proc_in_progress != NULL) {
            *proc_in_progress = true;
        }

        return FWK_SUCCESS;
    }

    if (proc_in_progress != NULL) {
        *proc_in_progress = false;
    }

    cmn_ctx.processing = true;
    status = process_cmn_ras();
    cmn_ctx.processing = false;

    return status;
}

mod_ras_handle cmn_s3_ras_start(
    const struct mod_ras_desc *desc,
    const struct ras_context *ras_ctx)
{
    (void)desc;

    if ((ras_ctx == NULL) || (ras_ctx->cmn_ras_api == NULL)) {
        FWK_LOG_WARN(CMN_S3_RAS_NAME "CMN RAS API is unavailable");
        return NULL;
    }

    if (sram_handler_init(
            SRAM_RAS_CPER_BASE, SRAM_RAS_CPER_SIZE, sizeof(cper_record_t)) !=
        FWK_SUCCESS) {
        FWK_LOG_WARN(CMN_S3_RAS_NAME "sram_handler_init failed");
        return NULL;
    }

    cmn_ctx.ras_ctx = ras_ctx;
    cmn_ctx.processing = false;
    cmn_ctx.snapshots_pending = 0U;

    configure_cmn_ras_reporting();

    return &cmn_ctx;
}

int32_t cmn_s3_ras_interrupt_handler(const struct mod_ras_isr_desc *desc)
{
    if (desc == NULL) {
        return FWK_E_PARAM;
    }

    FWK_LOG_INFO(
        CMN_S3_RAS_NAME "direct RAS interrupt irq=%u", desc->interrupt_no);

    return process_cmn_ras_if_idle(NULL);
}

int32_t cmn_s3_ras_take_snapshot_and_clear_status(
    const mod_ras_handle handle,
    bool *proc_in_progress)
{
    int32_t status;

    if ((handle == NULL) || (proc_in_progress == NULL)) {
        return FWK_E_PARAM;
    }

    status = process_cmn_ras_if_idle(proc_in_progress);
    if ((status == FWK_SUCCESS) && !*proc_in_progress) {
        cmn_ctx.snapshots_pending++;
    }

    return status;
}

int32_t cmn_s3_ras_fmu_notify_handler(
    const mod_ras_handle handle,
    enum mod_ras_event_type event,
    event_params params)
{
    if (handle == NULL) {
        return FWK_E_PARAM;
    }

    if (cmn_ctx.snapshots_pending != 0U) {
        cmn_ctx.snapshots_pending--;
        return FWK_SUCCESS;
    }

    FWK_LOG_INFO(CMN_S3_RAS_NAME "FMU notification");

    switch (event) {
    case MOD_RAS_EVENT_POWER_ON:
        return FWK_SUCCESS;
    case MOD_RAS_EVENT_FAULT:
        return process_cmn_ras_if_idle(NULL);
    default:
        return FWK_E_PARAM;
    }
}
