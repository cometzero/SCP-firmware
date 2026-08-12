/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#include "cper/cper.h"
#include "cper/cper_types.h"
#include "internal/ap_ras_handler.h"
#include "internal/ras_defines.h"
#include "internal/ras_ffh.h"

#include <mod_ssu.h>

#include <fwk_log.h>
#include <fwk_status.h>

#define TFP_ERROR_SERR          (0x1AUL)
#define TFP_ERROR_STRING_OFFSET (0x4UL)
#define TFP_ERROR_SOURCES_COUNT (0xDUL)

#define ERX_STATUS_V  (1UL << 30)
#define ERX_STATUS_UC (1UL << 29)
#define ERX_STATUS_CE (1UL << 25)
#define ERX_STATUS_DE (1UL << 23)

/* RAS Error status register IERR value */
#define ERX_STATUS_IERR(err_status) (((err_status) >> 8UL) & 0x1FUL)
/* RAS Error status register SERR value */
#define ERX_STATUS_SERR(err_status) ((err_status)&0x1FUL)

static const struct ras_context *ras_ctx;

const struct cpu_cluster_ras_data ap_cpu_cluster_data[4] = {
    {
        .pe_ids = PE_IDS4(0U),
        .error_records = CLUSTER4(CPU_RAS_ERR_RECORD_REG_ADDR, 0),
        .ppu_regs = CLUSTER4(CPU_PPU_REG_ADDR, 0),
    },
    {
        .pe_ids = PE_IDS4(4U),
        .error_records = CLUSTER4(CPU_RAS_ERR_RECORD_REG_ADDR, 1),
        .ppu_regs = CLUSTER4(CPU_PPU_REG_ADDR, 1),
    },
    {
        .pe_ids = PE_IDS4(8U),
        .error_records = CLUSTER4(CPU_RAS_ERR_RECORD_REG_ADDR, 2),
        .ppu_regs = CLUSTER4(CPU_PPU_REG_ADDR, 2),
    },
    {
        .pe_ids = PE_IDS4(12U),
        .error_records = CLUSTER4(CPU_RAS_ERR_RECORD_REG_ADDR, 3),
        .ppu_regs = CLUSTER4(CPU_PPU_REG_ADDR, 3),
    },
};

/* Flop parity Error strings */
static const char *tfp_error_strings[TFP_ERROR_SOURCES_COUNT] = {
    "DSIDE",     "VECTOR_UNIT", "MMU",        "LEVEL_2", "GIC_CPU_INTERFACE",
    "DBG_TRACE", "ISIDE",       "DECODE",     "RENAME",  "COMMIT",
    "ISSUE",     "IEXECUTE",    "AXIS_BRIDGE"
};

/* Check if the TFP error source value is within valid range */
static inline bool is_valid_tfp_ierr(uint64_t tfp_source)
{
    return (
        (tfp_source >= TFP_ERROR_STRING_OFFSET) &&
        (tfp_source < TFP_ERROR_SOURCES_COUNT + TFP_ERROR_STRING_OFFSET));
}

static void check_tfp_error(uint64_t err_status)
{
    /* Check if the error status indicates a Transient Fault error */
    if ((err_status & ERX_STATUS_V) &&
        (ERX_STATUS_SERR(err_status) == TFP_ERROR_SERR)) {
        /* Check if source of TFP is valid */
        if (!is_valid_tfp_ierr(ERX_STATUS_IERR(err_status))) {
            FWK_LOG_WARN("AP detected TFP Error : Unknown");
        } else {
            /* Prints the TFP error source */
            FWK_LOG_WARN(
                "AP detected TFP Error : %s",
                tfp_error_strings
                    [ERX_STATUS_IERR(err_status) - TFP_ERROR_STRING_OFFSET]);
        }
    }
}

mod_ras_handle ap_cpu_ras_init(
    const struct mod_ras_desc *desc,
    const struct ras_context *ctx_in)
{
    (void)desc;

    if (ctx_in == NULL) {
        FWK_LOG_WARN("ctx_in is NULL");
        return NULL;
    }

    ras_ctx = ctx_in;

    return (mod_ras_handle)ctx_in;
}

int32_t ap_cpu_intr_handler(const struct mod_ras_isr_desc *desc)
{
    unsigned int cpu_idx = 0;
    uint64_t erx_status;
    struct ext_cpu_ras_cluster_regs *ras_cluster_regs = NULL;
    const volatile uint32_t *ppu_cluster_pwsr_reg = NULL;
    uint8_t power_status = PROC_PPU_POWER_STATUS_OFF;
    cper_record_t cper_record;
    cper_generate_params_t cper_input = { 0 };
    struct acpi_generic_error_status status_block;
    int32_t status;

    if (NULL == desc) {
        FWK_LOG_WARN("desc in NULL");
        return -1;
    }

    for (; cpu_idx < desc->cpu.err_record_count; cpu_idx++) {
        ras_cluster_regs = (struct ext_cpu_ras_cluster_regs *)
                               desc->cpu.err_records_base[cpu_idx];

        if (ras_cluster_regs == NULL) {
            FWK_LOG_WARN(
                "%s Malformed Error record for CPU 0x%x",
                CPU_HANDLE_MOD_NAME,
                cpu_idx);
            continue;
        }

        /* The Faulty CPU has been found in the Cluster */
        if (ras_cluster_regs->ERRXSTATUS & ERX_STATUS_V) {
            /* get the correct ppu power status register */
            ppu_cluster_pwsr_reg =
                (const volatile uint32_t
                     *)(desc->cpu.ppu_base[cpu_idx] + PPU_PWSR_REG_OFFSET);
            power_status = (uint8_t)(*ppu_cluster_pwsr_reg & 0x0f);
            break;
        }
    }

    /* Spurious Interrupt - Ignore */
    if ((cpu_idx >= desc->cpu.err_record_count) || (ras_cluster_regs == NULL)) {
        FWK_LOG_INFO("%s spurious fwk_int ", CPU_HANDLE_MOD_NAME);
        return FWK_SUCCESS;
    }

    FWK_LOG_INFO(
        "%s Faulty CPU Identified: 0x%x", CPU_HANDLE_MOD_NAME, cpu_idx);
    /* Record the Erx status */
    erx_status = ras_cluster_regs->ERRXSTATUS;

    FWK_LOG_INFO(
        "%s ERXSTATUS = 0x%lx",
        CPU_HANDLE_MOD_NAME,
        ras_cluster_regs->ERRXSTATUS);
    FWK_LOG_INFO(
        "%s ERXMISC0 = 0x%lx",
        CPU_HANDLE_MOD_NAME,
        ras_cluster_regs->ERRXMISC0);

    /* Only Outband Errors SSU triggered */
    FWK_LOG_INFO("%s Fault Type = Uncontainable Error", CPU_HANDLE_MOD_NAME);
    ras_ctx->ssu_sys_reg_api_ctx->set_sys_ctrl(
        ras_ctx->ras_config->ssu_sys_elem_id, MOD_SSU_FSM_CE_STATE);

    /* Check if Transient fault */
    check_tfp_error(erx_status);

    cper_input.buffer = (uint8_t *)&cper_record;
    cper_input.buffer_size = sizeof(cper_record);
    cper_input.error_records = (uint64_t *)ras_cluster_regs;
    cper_input.num_error_records =
        (sizeof(struct ext_cpu_ras_cluster_regs) / sizeof(uint64_t));
    cper_input.type = CPER_TYPE_ARM_PROCESSOR;
    cper_input.power_status = power_status;
    cper_input.record_id = 0x00;

    status = cper_generate(cper_input);
    if (status != CPER_SUCCESS) {
        FWK_LOG_WARN("cper_generate failed: %d", status);
        status = FWK_E_PARAM;
    } else {
        status =
            cper_to_estatus(&cper_record, sizeof(cper_record), &status_block);
        if (status != FWK_SUCCESS) {
            FWK_LOG_WARN("AP status block creation failed: %d", status);
        } else {
            status = generic_error_store(&status_block);
            if (status != FWK_SUCCESS) {
                FWK_LOG_WARN("AP status block storage failed: %d", status);
            }
        }
    }

    erx_status = ras_cluster_regs->ERRXSTATUS;
    ras_cluster_regs->ERRXSTATUS = erx_status;
    ras_cluster_regs->ERRXMISC0 = 0x0;

    FWK_LOG_WARN("%s SI Clears Error record", CPU_HANDLE_MOD_NAME);
    FWK_LOG_WARN(
        "%s ERXSTATUS = 0x%lx",
        CPU_HANDLE_MOD_NAME,
        ras_cluster_regs->ERRXSTATUS);
    FWK_LOG_WARN(
        "%s ERXMISC0 = 0x%lx",
        CPU_HANDLE_MOD_NAME,
        ras_cluster_regs->ERRXMISC0);

    return status;
}
