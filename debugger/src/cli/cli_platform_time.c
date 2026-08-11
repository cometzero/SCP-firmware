/*
 * Arm SCP/MCP Software
 * Copyright (c) 2020-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <cli.h>
#include <cli_platform.h>

#include <fwk_attributes.h>
#include <fwk_time.h>

#include <stdint.h>

FWK_WEAK void cli_platform_get_time(cli_timestamp_t *t)
{
    fwk_timestamp_t timestamp = fwk_time_current();

    t->days = (uint32_t)(timestamp / FWK_H(24));
    timestamp %= FWK_H(24);

    t->hours = (uint8_t)(timestamp / FWK_H(1));
    timestamp %= FWK_H(1);

    t->minutes = (uint8_t)(timestamp / FWK_M(1));
    timestamp %= FWK_M(1);

    t->seconds = (uint8_t)(timestamp / FWK_S(1));
    timestamp %= FWK_S(1);

    t->fraction = (uint8_t)(timestamp / FWK_MS(10));
}

FWK_WEAK void cli_platform_delay_ms(uint32_t ms)
{
}
