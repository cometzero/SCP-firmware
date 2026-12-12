/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "fmu_rtl_policy.h"
#include "internal/fmu_system.h"
#include "si0_fmu_idx.h"
#include "si0_mmap.h"

#include <mod_fmu.h>

#include <fwk_macros.h>
#include <fwk_status.h>

#include <stddef.h>
#include <stdint.h>

#define FMU_ERR_CTRL_ENABLE_MASK \
    (FWK_BIT(0) | FWK_BIT(3) | FWK_BIT(4) | FWK_BIT(8) | FWK_BIT(13))
#define FMU_ERR_STATUS_W1C_MASK \
    (FWK_BIT(30) | FWK_BIT(29) | FWK_BIT(27) | FWK_BIT(26) | \
     FWK_GEN_MASK(25, 24) | FWK_BIT(19))
#define FMU_ERRIMPDEF_IC_MASK FWK_GEN_MASK(3, 2)

struct fmu_record_range {
    uintptr_t base;
    uint8_t device_idx;
    uint16_t start;
    uint16_t count;
};

struct fmu_record {
    uintptr_t base;
    uint16_t node_idx;
};

/*
 * These System FMU records describe known Apollo QVP RTL model limitations.
 * They are platform policy, rather than part of the generic FMU topology.
 */
static const struct fmu_record_range disabled_record_ranges[] = {
    { SI0_FMU1_BASE, SI0_FMU_1, 82, 3 },
    { SI0_FMU1_BASE, SI0_FMU_1, 89, 3 },
    { SI0_FMU1_BASE, SI0_FMU_1, 190, 16 },
    { SI0_FMU1_BASE, SI0_FMU_1, 210, 16 },
    { SI0_FMU3_BASE, SI0_FMU_3, 14, 1 },
    { SI0_FMU4_BASE, SI0_FMU_4, 200, 1 },
    { SI0_FMU4_BASE, SI0_FMU_4, 227, 1 },
#if (APOLLO_QVP_RTL_VARIANT == APOLLO_QVP_RTL_VARIANT_FPGA)
    { SI0_FMU1_BASE, SI0_FMU_1, 4, 1 },
    { SI0_FMU1_BASE, SI0_FMU_1, 19, 1 },
    { SI0_FMU1_BASE, SI0_FMU_1, 111, 3 },
    { SI0_FMU3_BASE,
      SI0_R82AE_CL0_COMPLEX_FHI_FMU,
      SI0_R82AE_CL0_COMPLEX_FHI_NODE_IDX,
      1 },
    { SI0_FMU3_BASE, SI0_R82AE_CL0_COMPLEX_ERI_FMU, 1, 1 },
    { SI0_FMU3_BASE,
      SI0_R82AE_CL0_COMPLEX_CRI_FMU,
      SI0_R82AE_CL0_COMPLEX_CRI_NODE_IDX,
      1 },
    { SI0_FMU4_BASE, SI0_FMU_4, 201, 2 },
#else
    { SI0_FMU1_BASE, SI0_FMU_1, 142, 1 },
#endif
};

/*
 * Clear only the root records carrying outputs from FMU1, FMU3 and FMU4.
 * This removes indications propagated before the child records were masked.
 */
static const struct fmu_record propagated_root_records[] = {
    { SI0_FMU0_BASE, 0 }, { SI0_FMU0_BASE, 1 }, { SI0_FMU0_BASE, 4 },
    { SI0_FMU0_BASE, 5 }, { SI0_FMU0_BASE, 6 }, { SI0_FMU0_BASE, 7 },
};

/*!
 * \brief Validate an RTL FMU record range.
 *
 * \param range Record range to validate.
 *
 * \retval FWK_SUCCESS The range is valid.
 * \retval FWK_E_PARAM The range is invalid.
 */
static int validate_record_range(const struct fmu_record_range *range)
{
    if ((range == NULL) || (range->base == 0U) || (range->count == 0U) ||
        (range->device_idx >= SI0_FMU_COUNT) ||
        (((uint32_t)range->start + range->count) >
         SYSTEM_FMU_ERROR_RECORD_COUNT)) {
        return FWK_E_PARAM;
    }

    return FWK_SUCCESS;
}

/*!
 * \brief Clear a latched System FMU fault record.
 *
 * \param base System FMU register base address.
 * \param node_idx Fault-record node index.
 *
 * \retval FWK_SUCCESS The record was cleared.
 * \retval FWK_E_PARAM One or more parameters are invalid.
 */
static int clear_record(uintptr_t base, unsigned int node_idx)
{
    volatile struct system_fmu_reg *registers;
    uint32_t value;

    if ((base == 0U) || (node_idx >= SYSTEM_FMU_ERROR_RECORD_COUNT)) {
        return FWK_E_PARAM;
    }

    registers = (volatile struct system_fmu_reg *)base;

    value = registers->impdef.error_record[node_idx].value;
    registers->impdef.key = SYSTEM_FMU_KEY_UNLOCK;
    registers->impdef.error_record[node_idx].value =
        value | FMU_ERRIMPDEF_IC_MASK;

    value = registers->error_record[node_idx].status;
    registers->impdef.key = SYSTEM_FMU_KEY_UNLOCK;
    registers->error_record[node_idx].status = value & FMU_ERR_STATUS_W1C_MASK;

    return FWK_SUCCESS;
}

/*!
 * \brief Disable and clear a System FMU fault record.
 *
 * \param base System FMU register base address.
 * \param node_idx Fault-record node index.
 *
 * \retval FWK_SUCCESS The record was disabled and cleared.
 * \retval FWK_E_PARAM One or more parameters are invalid.
 */
static int disable_record(uintptr_t base, unsigned int node_idx)
{
    volatile struct system_fmu_reg *registers;
    uint32_t value;

    if ((base == 0U) || (node_idx >= SYSTEM_FMU_ERROR_RECORD_COUNT)) {
        return FWK_E_PARAM;
    }

    registers = (volatile struct system_fmu_reg *)base;
    value = registers->error_record[node_idx].control;
    registers->impdef.key = SYSTEM_FMU_KEY_UNLOCK;
    registers->error_record[node_idx].control =
        value & ~FMU_ERR_CTRL_ENABLE_MASK;

    return clear_record(base, node_idx);
}

int32_t apollo_qvp_fmu_prepare_rtl(void)
{
    const struct fmu_record_range *range;
    unsigned int node_idx;
    size_t idx;
    int status;

    for (idx = 0; idx < FWK_ARRAY_SIZE(disabled_record_ranges); idx++) {
        range = &disabled_record_ranges[idx];
        status = validate_record_range(range);
        if (status != FWK_SUCCESS) {
            return status;
        }

        for (node_idx = range->start;
             node_idx < ((unsigned int)range->start + range->count);
             node_idx++) {
            status = disable_record(range->base, node_idx);
            if (status != FWK_SUCCESS) {
                return status;
            }
        }
    }

    for (idx = 0; idx < FWK_ARRAY_SIZE(propagated_root_records); idx++) {
        status = clear_record(
            propagated_root_records[idx].base,
            propagated_root_records[idx].node_idx);
        if (status != FWK_SUCCESS) {
            return status;
        }
    }

    return FWK_SUCCESS;
}

int32_t apollo_qvp_fmu_is_fault_masked(
    const struct mod_fmu_fault *fault,
    bool *masked)
{
    const struct fmu_record_range *range;
    size_t idx;
    int status;

    if ((fault == NULL) || (masked == NULL) ||
        (fault->device_idx >= SI0_FMU_COUNT)) {
        return FWK_E_PARAM;
    }

    *masked = false;

    for (idx = 0; idx < FWK_ARRAY_SIZE(disabled_record_ranges); idx++) {
        range = &disabled_record_ranges[idx];
        status = validate_record_range(range);
        if (status != FWK_SUCCESS) {
            return status;
        }

        if ((fault->device_idx == range->device_idx) &&
            (fault->node_idx >= range->start) &&
            (fault->node_idx < ((unsigned int)range->start + range->count))) {
            *masked = true;
            break;
        }
    }

    return FWK_SUCCESS;
}
