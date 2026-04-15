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

/* SRAM is used to hold CPER records */
#define SCP_SRAM_OFFSET 0x00080000

#define SRAM_BASE (SI0_ATW6_AP_PERIPHERAL_SRAM_BASE + SCP_SRAM_OFFSET)
#define SRAM_SIZE 0x10000

#endif /* RAS_DEFINES_H */
