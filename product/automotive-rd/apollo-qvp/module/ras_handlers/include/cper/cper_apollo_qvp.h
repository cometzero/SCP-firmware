/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

/*!
 * \file
 * \brief CPER apollo_qvp definitions
 */

#ifndef CPER_APOLLO_QVP_H
#define CPER_APOLLO_QVP_H

#include "cper_types.h"

#include <stdint.h>

/* According to Zena CSS reference manual the system ID register for SI (Table
 * D-79) that contains matching content. Partition ID -> PART_NUMBER (0x73D)
 * Creator ID -> DESIGNER_ID (0x477 or "Arm") Platform ID -> using
 * 00000000-0000-0000-0000-000000000000 , which matches both the CSS part number
 * and the current value of SMBIOS UUID. This value should be changed in future
 * when a more meaningful value is identified.
 */
static const uint8_t cper_partition_id[CPER_UUID_SIZE] = {
    0x2F, 0xF9, 0xEB, 0x49, 0x51, 0x9E, 0xF1, 0x53,
    0xB2, 0xB5, 0xC3, 0x7B, 0x5D, 0x5F, 0x8F, 0xEE
};
static const uint8_t cper_creator_id[CPER_UUID_SIZE] = {
    0xEE, 0x44, 0xD9, 0x04, 0x43, 0x99, 0xF4, 0x53,
    0x85, 0x47, 0x79, 0x2B, 0x3F, 0x32, 0x12, 0xB0
};
static const uint8_t cper_platform_id[CPER_UUID_SIZE] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

#endif // CPER_APOLLO_QVP_H
