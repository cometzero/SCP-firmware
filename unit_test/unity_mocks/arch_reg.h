/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef ARCH_REG_H
#define ARCH_REG_H

#define BARRIER_DSYNC_FENCE_FULL() \
    __atomic_thread_fence(__ATOMIC_SEQ_CST)

#endif /* ARCH_REG_H */
