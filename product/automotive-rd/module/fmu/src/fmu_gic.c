/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "internal/fmu_gic.h"

#include <mod_fmu.h>
#include <mod_timer.h>

#include <fwk_assert.h>
#include <fwk_log.h>
#include <fwk_math.h>
#include <fwk_module.h>
#include <fwk_status.h>
#include <fwk_time.h>

#include <stddef.h>
#include <stdint.h>

#define MOD_NAME       "[FMU] "
#define LSB_GET(value) ((value) & -(value))

#define FMU_ERRSTATUS_V_MASK            FWK_BIT(30)
#define FMU_ERRSTATUS_SMID_MASK         FWK_GEN_MASK(15, 8)
#define FMU_ERRSTATUS_SMID_SHIFT        8
#define FMU_STATUS_OFX_MASK             FWK_BIT_64(47)
#define FMU_ERRUPDATE_RECORD_PAIR_SHIFT 28
#define FMU_ERRUPDATE_CRITICAL_MASK     FWK_BIT(2)
#define FMU_ERRUPDATE_NON_CRITICAL_MASK FWK_BIT(1)
#define FMU_STATUS_BUSY_MASK            FWK_BIT(0)
#define FMU_STATUS_TIMEOUT_MASK         FWK_BIT(1)
#define FMU_STATUS_BLKID_PWROFF_MASK    FWK_BIT(2)
#define FMU_STATUS_BLKID_ERR_MASK       FWK_BIT(3)
#define FMU_STATUS_PROTID_ERR_MASK      FWK_BIT(4)

static fwk_id_t timer_id;
static struct mod_timer_api *timer_api;

static bool fmu_busy(void *data)
{
    const struct mod_fmu_dev_config *config = data;
    volatile struct gic_fmu_reg *registers;

    fwk_assert(config != NULL);

    registers = (volatile struct gic_fmu_reg *)config->hardware->base;
    return (registers->status & FMU_STATUS_BUSY_MASK) == 0;
}

int fmu_gic_wait_busy(const struct mod_fmu_dev_config *config)
{
    volatile struct gic_fmu_reg *registers;
    uint32_t status;

    fwk_assert(config != NULL);

    /* Poll while busy */
    timer_api->wait(timer_id, FWK_MS(100), fmu_busy, (void *)config);

    registers = (volatile struct gic_fmu_reg *)config->hardware->base;
    status = registers->status;

    /* Inspect the resultant status */
    if (status & FMU_STATUS_TIMEOUT_MASK) {
        FWK_LOG_ERR(MOD_NAME "FMU transaction timed out\n");
        return FWK_E_TIMEOUT;
    } else if (status & FMU_STATUS_BLKID_PWROFF_MASK) {
        FWK_LOG_ERR(MOD_NAME "FMU block powered off\n");
        return FWK_E_DEVICE;
    } else if (status & FMU_STATUS_BLKID_ERR_MASK) {
        FWK_LOG_ERR(MOD_NAME "Invalid FMU block ID\n");
        return FWK_E_PARAM;
    } else if (status & FMU_STATUS_PROTID_ERR_MASK) {
        FWK_LOG_ERR(MOD_NAME "Invalid FMU protection ID\n");
        return FWK_E_PARAM;
    }

    return FWK_SUCCESS;
}

static int fmu_device_update(
    const struct mod_fmu_dev_config *config,
    uint32_t record_id)
{
    volatile struct gic_fmu_reg *registers;
    uint32_t errupdate;

    fwk_assert(config != NULL);

    registers = (volatile struct gic_fmu_reg *)config->hardware->base;
    errupdate = (record_id << FMU_ERRUPDATE_RECORD_PAIR_SHIFT) |
        ((record_id % 2 == 0) ? FMU_ERRUPDATE_CRITICAL_MASK :
                                FMU_ERRUPDATE_NON_CRITICAL_MASK);

    registers->key = GIC_FMU_KEY_UNLOCK;
    registers->errupdate = errupdate;
    return fmu_gic_wait_busy(config);
}

static bool fault_peek(
    const struct mod_fmu_dev_config *config,
    unsigned int *node_idx)
{
    volatile struct gic_fmu_reg *registers;
    uint64_t errgsr, status;
    uint32_t record_id;

    fwk_assert(config != NULL);

    registers = (volatile struct gic_fmu_reg *)config->hardware->base;
    errgsr = registers->errgsr;
    /* Check if there is a record */
    if (errgsr == 0) {
        return false;
    }

    record_id = fwk_math_log2(LSB_GET(errgsr));
    status = registers->error_record[record_id].status;
    /* Check for spurious fault */
    if ((status & FMU_ERRSTATUS_V_MASK) == 0) {
        return false;
    }
    return true;
}

static void fault_ack(
    const struct mod_fmu_dev_config *config,
    struct mod_fmu_fault *fault,
    unsigned int node_idx,
    bool *fault_tracked)
{
    volatile struct gic_fmu_reg *registers;
    uint64_t errgsr, status;
    uint32_t record_id, blktype, smid;

    fwk_assert(config != NULL);
    fwk_assert(fault != NULL);
    fwk_assert(fault_tracked != NULL);

    registers = (volatile struct gic_fmu_reg *)config->hardware->base;
    errgsr = registers->errgsr;
    record_id = fwk_math_log2(LSB_GET(errgsr));
    status = registers->error_record[record_id].status;
    status &= ~FMU_ERRSTATUS_V_MASK;
    registers->key = GIC_FMU_KEY_UNLOCK;
    registers->error_record[record_id].status = status;
    fmu_gic_wait_busy(config);

    /* 2 error records per BLKTYPE, one critical and one non-critical */
    blktype = record_id / 2;
    smid = (status & FMU_ERRSTATUS_SMID_MASK) >> FMU_ERRSTATUS_SMID_SHIFT;
    if (!(*fault_tracked)) {
        fault->node_idx = blktype;
        fault->sm_idx = smid;
        *fault_tracked = true;
    }

    /* Check if error buffer has overflowed and should be updated */
    if (status & FMU_STATUS_OFX_MASK) {
        fmu_device_update(config, record_id);
    }
}

static int configure(const struct mod_fmu_config *config)
{
    fwk_assert(config != NULL);

    timer_id = config->timer_id;

    return FWK_SUCCESS;
}

static int bind(fwk_id_t id)
{
    int status;

    status = fwk_module_bind(
        timer_id,
        FWK_ID_API(FWK_MODULE_IDX_TIMER, MOD_TIMER_API_IDX_TIMER),
        &timer_api);
    if (status != FWK_SUCCESS) {
        fwk_unexpected();
        return status;
    }

    return FWK_SUCCESS;
}

struct mod_fmu_impl_api mod_fmu_gic_api = {
    .configure = configure,
    .bind = bind,
    .fault_peek = fault_peek,
    .fault_ack = fault_ack,
};
