/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#ifndef MOD_RAS_EINJ_H_
#define MOD_RAS_EINJ_H_

#include <stdbool.h>
#include <stdint.h>

#define MOD_NAME_RAS_EINJ "[SCP_RAS_EINJ] "

struct einj_ip_ctx {
    /* parse command line argum`ents function */
    int32_t (*parse_cli)(int32_t argc, char **argv);
    /* inject function */
    int32_t (*inject)(void);
};

#endif /* MOD_RAS_EINJ_H_ */
