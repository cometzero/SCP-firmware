/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef MOD_RAS_EINJ_R82AE_H_
#define MOD_RAS_EINJ_R82AE_H_

#include <mod_ras_einj.h>

extern const struct einj_ip_ctx ras_einj_r82ae_ip_ctx;

int32_t mod_ras_einj_r82ae_parse_cli(int32_t argc, char **argv);

int32_t mod_ras_einj_r82ae_inject(void);

#endif /* MOD_RAS_EINJ_R82AE_H_ */
