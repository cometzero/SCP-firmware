/*
 * Arm SCP/MCP Software
 * Copyright (c) 2024-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef ARCH_INTERRUPT_H
#define ARCH_INTERRUPT_H

#include <fwk_status.h>

#include <arch_reg.h>

/*!
 * \brief Enables global CPU interrupts.
 *
 * \note inline is necessary as this call can be used in performance sensitive
 *     path
 */
static inline void arch_interrupt_global_enable(unsigned int flags)
{
    if ((flags & DAIF_FIQ_MASK) == 0U) {
        __asm__ volatile("msr DAIFClr, %0" ::"i"(DAIF_FIQ) : "memory");
    }
}

/*!
 * \brief Disables global CPU interrupts.

 * \note inline is necessary as this call can be used in performance sensitive
 *     path
 */
static inline unsigned int arch_interrupt_global_disable(void)
{
    unsigned long daif;

    __asm__ volatile("mrs %0, DAIF" : "=r"(daif) : : "memory");
    __asm__ volatile("msr DAIFSet, %0" ::"i"(DAIF_FIQ) : "memory");

    return (unsigned int)daif;
}

/*!
 * \brief Suspend execution of current CPU.

 * \note CPU will be woken up by receiving interrupts.
 *
 */
static inline void arch_suspend(void)
{
#ifdef FWK_IDLE_USE_WFI
    /* The framework keeps interrupts masked until WFI has completed. */
    __asm volatile("dsb sy\n\twfi" ::: "memory");
#else
    __asm volatile("wfe");
#endif
}

#endif /* ARCH_INTERRUPT_H */
