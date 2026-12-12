/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef MOD_EINJ_FMU_H_
#define MOD_EINJ_FMU_H_

#include <mod_einj.h>

#include <fwk_id.h>

#include <stdint.h>

extern const struct einj_ip_ctx fmu_einj_ip_ctx;

int32_t mod_einj_fmu_parse_cli(int32_t argc, char **argv);
int32_t mod_einj_fmu_execute(void);

#endif /* MOD_EINJ_FMU_H_ */
