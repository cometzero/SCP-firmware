/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 */

#ifndef MOD_EINJ_H_
#define MOD_EINJ_H_

#include <stdbool.h>
#include <stdint.h>

#define MOD_NAME_EINJ "[EINJ_TOOL] "

struct einj_ip_ctx {
    /* Backend name accepted by the -ip argument. */
    const char *name;
    /* Backend-specific help text. */
    const char *help;
    /* Bind backend dependencies. */
    int32_t (*bind)(void);
    /* Parse command line arguments. */
    int32_t (*parse_cli)(int32_t argc, char **argv);
    /* Execute the requested operation. */
    int32_t (*inject)(void);
};

#endif /* MOD_EINJ_H_ */
