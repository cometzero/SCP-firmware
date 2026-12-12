/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "ppu_v1.h"

#include <fwk_status.h>

int ppu_v1_request_power_mode(
    struct ppu_v1_regs *ppu,
    enum ppu_v1_mode ppu_mode)
{
    (void)ppu;
    (void)ppu_mode;

    return FWK_SUCCESS;
}

void ppu_v1_lock_off_disable(struct ppu_v1_regs *ppu)
{
    (void)ppu;
}

void ppu_v1_off_unlock(struct ppu_v1_regs *ppu)
{
    (void)ppu;
}

void ppu_v1_disable_devactive(struct ppu_v1_regs *ppu)
{
    (void)ppu;
}

void ppu_v1_disable_handshake(struct ppu_v1_regs *ppu)
{
    (void)ppu;
}

void ppu_v1_interrupt_mask(struct ppu_v1_regs *ppu, unsigned int mask)
{
    (void)ppu;
    (void)mask;
}

void ppu_v1_set_input_edge_sensitivity(
    struct ppu_v1_regs *ppu,
    enum ppu_v1_mode ppu_mode,
    enum ppu_v1_edge_sensitivity edge_sensitivity)
{
    (void)ppu;
    (void)ppu_mode;
    (void)edge_sensitivity;
}
