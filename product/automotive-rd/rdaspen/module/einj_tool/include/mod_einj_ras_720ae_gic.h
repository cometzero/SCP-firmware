/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef MOD_EINJ_RAS_720AE_GIC_H_
#define MOD_EINJ_RAS_720AE_GIC_H_

#include <mod_einj.h>

#include <stdbool.h>
#include <stdint.h>

extern const struct einj_ip_ctx gic_einj_ip_ctx;

int32_t mod_einj_gic_parse_cli(int32_t argc, char **argv);

int32_t mod_einj_gic_inject(void);

#endif /* MOD_EINJ_RAS_720AE_GIC_H_ */
