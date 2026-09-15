/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Description:
 *     Configuration data for module 'gtimer'.
 */

#include "si0_mmap.h"

#include <mod_gtimer.h>
#include <mod_si0_platform.h>

#include <fwk_element.h>
#include <fwk_id.h>
#include <fwk_log.h>
#include <fwk_macros.h>
#include <fwk_mmio.h>
#include <fwk_module.h>
#include <fwk_time.h>

#include <inttypes.h>

/*
 * Report the nominal SoC counter frequency: 125 MHz with eight counts per
 * reference clock tick gives 1 GHz. FPGA reference clocks run more slowly,
 * so software time advances more slowly than wall time.
 */
#define CLOCK_RATE_REFCLK (125UL * FWK_MHZ)
#define SYSCNT_INCR       8

/*
 * Offsets of the system counter implementation defined registers.
 */
#define SYSCNT_IMPDEF0_CNTENCR 0xC0
#define SYSCNT_IMPDEF0_CNTINCR 0xD0

/*
 * System counter implementation defined register config data.
 */
static struct mod_gtimer_syscounter_impdef_config syscnt_impdef_cfg[] = {
    {
        .offset = SYSCNT_IMPDEF0_CNTENCR,
        .value = 0,
    },
    {
        .offset = SYSCNT_IMPDEF0_CNTINCR,
        .value = SYSCNT_INCR,
    }
};

/* Generic timer driver config */
static const struct fwk_element gtimer_dev_table[] = {
    [0] = { .name = "SI0_TIMER",
            .data = &((struct mod_gtimer_dev_config){
                .hw_timer = SI0_TIMER_CNT_BASE_CL0,
                .hw_counter = SI0_TIMER_CNTCTL_BASE,
                .control = SI0_REFCLK_CNTCONTROL_BASE,
                .frequency = CLOCK_RATE_REFCLK * SYSCNT_INCR,
                .clock_id = FWK_ID_NONE_INIT,
                .syscnt_impdef_cfg = syscnt_impdef_cfg,
                .syscnt_impdef_cfg_cnt = FWK_ARRAY_SIZE(syscnt_impdef_cfg),
            }) },
    [1] = { 0 },
};

const struct fwk_module_config config_gtimer = {
    .elements = FWK_MODULE_STATIC_ELEMENTS_PTR(gtimer_dev_table),
};

void si0_platform_log_system_counter(void)
{
#if FWK_LOG_LEVEL <= FWK_LOG_LEVEL_INFO
    const struct mod_gtimer_dev_config *config = gtimer_dev_table[0].data;
    uint32_t increment;

    increment = fwk_mmio_read_32(config->control + SYSCNT_IMPDEF0_CNTINCR);
    FWK_LOG_INFO(
        "[GTIMER] System Counter: CNTINCR=%" PRIu32 " nominal=%" PRIu64
        " Hz configured=%" PRIu32 " Hz",
        increment,
        (uint64_t)CLOCK_RATE_REFCLK * increment,
        config->frequency);
#endif
}

struct fwk_time_driver fmw_time_driver(const void **ctx)
{
    return mod_gtimer_driver(ctx, config_gtimer.elements.table[0].data);
}
