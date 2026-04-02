/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#ifndef GICT_RAS_DEFINES_H
#define GICT_RAS_DEFINES_H

#include <stdint.h>

#define GICT_ERR_STATUS_OFFSET(record_id) (0x0010U + (64U * (record_id)))
#define GICT_ERRGSR_OFFSET                0xE000U
#define GICT_ERR_STATUS_CLEAR_ALL         UINT64_MAX

#endif /* GICT_RAS_DEFINES_H */
