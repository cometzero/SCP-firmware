/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#ifndef RAS_DEFINES_H
#define RAS_DEFINES_H

#include "si0_mmap.h"

#include <fwk_macros.h>

#include <stddef.h>
#include <stdint.h>

#define MOD_NAME            "[RAS_FFH_SERVICE]"
#define CPU_HANDLE_MOD_NAME "[AP_RAS_CPU_INT]"

/* SRAM area which is used to hold CPER records */
#define SRAM_RAS_CPER_BASE SI0_AP_RAS_CPER_SRAM_SHARED_NONSECURE_BASE
#define SRAM_RAS_CPER_SIZE SI0_AP_RAS_CPER_SRAM_SHARED_NONSECURE_SIZE

int32_t mod_ras_request_cold_reset(void);

#endif /* RAS_DEFINES_H */
