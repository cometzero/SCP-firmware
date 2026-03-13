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

/*
 * This variable is used to ensure nested calls do not spuriously enable
 * interrupts.
 */
extern unsigned int critical_section_nest_level;

/*!
 * \brief Enables global CPU interrupts.
 *
 * \note inline is necessary as this call can be used in performance sensitive
 *     path
 */
static inline void arch_interrupt_global_enable(unsigned int not_used)
{
    /*
     * Decrement the nesting counter only when in a critical section.
     */
    if (critical_section_nest_level > 0) {
        critical_section_nest_level--;
    }

    if (critical_section_nest_level == 0) {
        __asm__ volatile("msr DAIFClr, %0" ::"i"(DAIF_FIQ) : "memory");
    }
}

/*!
 * \brief Disables global CPU interrupts.

 * \note inline is necessary as this call can be used in performance sensitive
 *     path
 */
static inline unsigned int arch_interrupt_global_disable()
{
    __asm__ volatile("msr DAIFSet, %0" ::"i"(DAIF_FIQ) : "memory");
    critical_section_nest_level++;

    return 0;
}

/*!
 * \brief Suspend execution of current CPU.

 * \note CPU will be woken up by receiving interrupts.
 *
 */
static inline void arch_suspend(void)
{
    __asm volatile("wfe");
}

#endif /* ARCH_INTERRUPT_H */
