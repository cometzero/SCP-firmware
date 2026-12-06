/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef TEST_FWK_MODULE_IDX_H
#define TEST_FWK_MODULE_IDX_H

#include <fwk_id.h>

enum fwk_module_idx {
    FWK_MODULE_IDX_TELEMETRY_CLIENT,
    FWK_MODULE_IDX_TELEMETRY,
    FWK_MODULE_IDX_SMCF_SERVICE,
    FWK_MODULE_IDX_PL011,
    FWK_MODULE_IDX_CLOCK,
    FWK_MODULE_IDX_COUNT,
};

static const fwk_id_t fwk_module_id_telemetry_client =
    FWK_ID_MODULE_INIT(FWK_MODULE_IDX_TELEMETRY_CLIENT);

static const fwk_id_t fwk_module_id_telemetry =
    FWK_ID_MODULE_INIT(FWK_MODULE_IDX_TELEMETRY);

#endif /* TEST_FWK_MODULE_IDX_H */
