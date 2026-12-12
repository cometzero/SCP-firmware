/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Description:
 *     Configuration data for module 'sid'.
 */

#include "si0_mmap.h"

#include <mod_sid.h>

#include <fwk_element.h>
#include <fwk_id.h>
#include <fwk_module.h>

#define APOLLO_FVP_PART_NUMBER 0x73C

static const struct fwk_element subsystem_table[] = {
    { .name = "Apollo FVP",
      .data =
          &(struct mod_sid_subsystem_config){
              .part_number = APOLLO_FVP_PART_NUMBER,
          } },
    { 0 },
};

const struct fwk_module_config config_sid = {
    .data = &(struct mod_sid_config) {
        .sid_base = SI0_SID_BASE,
        .valid_pcid_registers =
            MOD_PCID_REGISTER_PID0 |
            MOD_PCID_REGISTER_PID1 |
            MOD_PCID_REGISTER_PID2 |
            MOD_PCID_REGISTER_PID3 |
            MOD_PCID_REGISTER_PID4 |
            MOD_PCID_REGISTER_CID0 |
            MOD_PCID_REGISTER_CID1 |
            MOD_PCID_REGISTER_CID2 |
            MOD_PCID_REGISTER_CID3,
        .pcid_expected = {
            .PID0 = 0x3CU,
            .PID1 = 0xB7U,
            .PID2 = 0x0BU,
            .PID3 = 0x00U,
            .PID4 = 0x04U,
            .CID0 = 0x0DU,
            .CID1 = 0xF0U,
            .CID2 = 0x05U,
            .CID3 = 0xB1U,
        },
    },
    .elements = FWK_MODULE_STATIC_ELEMENTS_PTR(subsystem_table),
};
