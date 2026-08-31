/*
 * Arm SCP/MCP Software
 * Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Description:
 *     Configuration data for module 'cmn_cyprus'.
 */

#include "cmn_node_id.h"
#include "si0_mmap.h"
#include "smd_scr_info.h"

#include <mod_cmn_cyprus.h>
#include <mod_sid.h>

#include <fwk_id.h>
#include <fwk_macros.h>
#include <fwk_module.h>
#include <fwk_module_idx.h>

static const unsigned int snf_table[] = {
    NODE_ID_SBSX1, /* Maps to HN-S logical node 0  */
    NODE_ID_SBSX2, /* Maps to HN-S logical node 1  */
    NODE_ID_SBSX3, /* Maps to HN-S logical node 2  */
    NODE_ID_SBSX4, /* Maps to HN-S logical node 3  */
    NODE_ID_SBSX5, /* Maps to HN-S logical node 4  */
    NODE_ID_SBSX6, /* Maps to HN-S logical node 5  */
    NODE_ID_SBSX7, /* Maps to HN-S logical node 6  */
    NODE_ID_SBSX8, /* Maps to HN-S logical node 7  */
};

enum cmn_cyprus_idx {
    MOD_CMN_CYPRUS_IDX_SYS_CACHE,
    MOD_CMN_CYPRUS_IDX_SHARED_SRAM,
    MOD_CMN_CYPRUS_IDX_PERIPHERALS,
    MOD_CMN_CYPRUS_IDX_SMD,
    MOD_CMN_CYPRUS_IDX_CMN_GPV,
    MOD_CMN_CYPRUS_IDX_CLUSTER_UTILITY,
    MOD_CMN_CYPRUS_IDX_MEMORY_CONTROLLER,
    MOD_CMN_CYPRUS_IDX_IO_BLOCK_0,
    MOD_CMN_CYPRUS_IDX_PCIE4_ECAM,
    MOD_CMN_CYPRUS_IDX_PCIE4_MMIO_LOW,
    MOD_CMN_CYPRUS_IDX_PCIE4_MMIO_HIGH,
    MOD_CMN_CYPRUS_IDX_CFG1_COUNT, /* End of Cfg1 config */
    MOD_CMN_CYPRUS_IDX_VISION_COMPLEX = MOD_CMN_CYPRUS_IDX_CFG1_COUNT,
    MOD_CMN_CYPRUS_IDX_COUNT,
};

static const struct mod_cmn_cyprus_mem_region_map mmap[MOD_CMN_CYPRUS_IDX_COUNT] = {
    [MOD_CMN_CYPRUS_IDX_SYS_CACHE] = {
        /*
         * System cache backed region
         * Map: 0x0000_0000_0000 - 0xFFFF_FFFF_FFFF (256 TiB)
         */
        .base = UINT64_C(0x000000000000),
        .size = UINT64_C(256) * FWK_TIB,
        .type = MOD_CMN_CYPRUS_MEM_REGION_TYPE_SYSCACHE,
        .hns_pos_start = { 0, 0, 0 },
        .hns_pos_end = { MESH_SIZE_X - 1, MESH_SIZE_Y - 1, 1 },
    },
    [MOD_CMN_CYPRUS_IDX_SHARED_SRAM] = {
        /*
         * Shared SRAM
         * Map: 0x0000_0000_0000 - 0x0000_07FF_FFFF (128 MB)
         */
        .base = UINT64_C(0x000000000000),
        .size = UINT64_C(128) * FWK_MIB,
        .type = MOD_CMN_CYPRUS_MEM_REGION_TYPE_SYSCACHE_SUB,
        .node_id = NODE_ID_SBSX0,
    },
    [MOD_CMN_CYPRUS_IDX_PERIPHERALS] = {
        /*
         * Peripherals
         * Map: 0x00_1000_0000 - 0x00_3FFF_FFFF (768 MB)
         */
        .base = UINT64_C(0x0010000000),
        .size = UINT64_C(768) * FWK_MIB,
        .type = MOD_CMN_CYPRUS_MEM_REGION_TYPE_IO,
        .node_id = NODE_ID_HND,
    },
    [MOD_CMN_CYPRUS_IDX_SMD] = {
        /*
         * System Management Domain
         * Map: 0x00_4000_0000 - 0x00_4FFF_FFFF (256 MB)
         */
        .base = UINT64_C(0x0040000000),
        .size = UINT64_C(256) * FWK_MIB,
        .type = MOD_CMN_CYPRUS_MEM_REGION_TYPE_IO,
        .node_id = NODE_ID_HNI2,
    },
    [MOD_CMN_CYPRUS_IDX_CMN_GPV] = {
        /*
         * CMN-S3-AE GPV
         * Map: 0x01_0000_0000 - 0x01_3FFF_FFFF (1 GB)
         */
        .base = UINT64_C(0x0100000000),
        .size = UINT64_C(1) * FWK_GIB,
        .type = MOD_CMN_CYPRUS_MEM_REGION_TYPE_IO,
        .node_id = NODE_ID_HND,
    },
    [MOD_CMN_CYPRUS_IDX_CLUSTER_UTILITY] = {
        /*
         * Cluster Utility Memory region
         * Map: 0x1_4000_0000 - 0x1_7FFF_FFFF (1 GB)
         */
        .base = UINT64_C(0x140000000),
        .size = UINT64_C(1) * FWK_GIB,
        .type = MOD_CMN_CYPRUS_MEM_REGION_TYPE_IO,
        .node_id = NODE_ID_HND,
    },
    [MOD_CMN_CYPRUS_IDX_MEMORY_CONTROLLER] = {
        /*
         * Memory Controller Memory region
         * Map: 0x1_8000_0000 - 0x1_BFFF_FFFF (1 GB)
         */
        .base = UINT64_C(0x180000000),
        .size = UINT64_C(1) * FWK_GIB,
        .type = MOD_CMN_CYPRUS_MEM_REGION_TYPE_IO,
        .node_id = NODE_ID_HND,
    },
    [MOD_CMN_CYPRUS_IDX_IO_BLOCK_0] = {
        /*
         * IO Block 0
         * Map: 0x01_C000_0000 - 0x01_C7FF_FFFF (128 MB)
         */
        .base = UINT64_C(0x01C0000000),
        .size = UINT64_C(128) * FWK_MIB,
        .type = MOD_CMN_CYPRUS_MEM_REGION_TYPE_IO,
        .node_id = NODE_ID_HNP1,
    },
    [MOD_CMN_CYPRUS_IDX_PCIE4_ECAM] = {
        .base = UINT64_C(0x10040000000),
        .size = UINT64_C(256) * FWK_MIB,
        .type = MOD_CMN_CYPRUS_MEM_REGION_TYPE_IO,
        .node_id = NODE_ID_HNP1,
    },
    [MOD_CMN_CYPRUS_IDX_PCIE4_MMIO_LOW] = {
        .base = UINT64_C(0x60000000),
        .size = UINT64_C(512) * FWK_MIB,
        .type = MOD_CMN_CYPRUS_MEM_REGION_TYPE_IO,
        .node_id = NODE_ID_HNP1,
    },
    [MOD_CMN_CYPRUS_IDX_PCIE4_MMIO_HIGH] = {
        .base = UINT64_C(0x10160000000),
        .size = UINT64_C(512) * FWK_MIB,
        .type = MOD_CMN_CYPRUS_MEM_REGION_TYPE_IO,
        .node_id = NODE_ID_HNP1,
    },
    [MOD_CMN_CYPRUS_IDX_VISION_COMPLEX] = {
        /*
         * Vision Complex
         * Map: 0x6_0000_0000 - 0x7_FFFF_FFFF (8 GB)
         */
        .base = UINT64_C(0x600000000),
        .size = UINT64_C(8) * FWK_GIB,
        .type = MOD_CMN_CYPRUS_MEM_REGION_TYPE_IO,
        .node_id = NODE_ID_HNI0,
    },
};

static struct mod_cmn_cyprus_config cmn_config_table[1] = {
    [0] = {
        .periphbase = SI0_CMN_BASE,
        .mesh_size_x = MESH_SIZE_X,
        .mesh_size_y = MESH_SIZE_Y,
        .mmap_table = mmap,
        .mmap_count = FWK_ARRAY_SIZE(mmap),
        .hnf_sam_config = {
            .snf_table = snf_table,
            .snf_count = FWK_ARRAY_SIZE(snf_table),
            .hnf_sam_mode = MOD_CMN_CYPRUS_HNF_SAM_MODE_DIRECT_MAPPING,
        },
        .rnsam_scg_config = {
            .scg_hashing_mode = MOD_CMN_CYPRUS_RNSAM_SCG_POWER_OF_TWO_HASHING,
            .hash_addr_mask = 0x7,
        },
        .enable_hns_mpam_partitioning = true,
        /*
         * Use CMN-S3(AE) RAS 2.0 register layout. The Apollo FVP CMN RAS handler
         * scans por_errgsr_sra_<n> to map pending HN-S/HN-I LDIDs, then reads
         * and clears the Root and Non-secure ERRSTATUS banks. Leaving this off
         * would make that discovery/clear flow operate on the wrong RAS model.
         */
        .enable_ras_2_0 = true,
    },
};

static struct mod_cmn_cyprus_config_table cmn_config_data = {
    .chip_config_data = cmn_config_table,
    .chip_count = 1U,
    .timer_id = FWK_ID_ELEMENT_INIT(FWK_MODULE_IDX_TIMER, 0),
};

/*
 * An empty element table allows using a generator function with a module that
 * doesn't work with elements.
 */
static const struct fwk_element empty_element_table[1] = {
    [0] = { 0 }, /* Termination description. */
};

static const struct fwk_element *cmn_cyprus_get_table(fwk_id_t module_id)
{
    int status;
    const struct mod_sid_info *system_info;

    status = mod_sid_get_system_info(&system_info);
    fwk_assert(status == FWK_SUCCESS);

    /* Set the mmap size according to the system configuration */
    if ((system_info->config_number & SID_SYSTEM_CFG_VC_PRESENT_MASK) == 0) {
        cmn_config_table[0].mmap_count = MOD_CMN_CYPRUS_IDX_CFG1_COUNT;
    }

    return empty_element_table;
}

const struct fwk_module_config config_cmn_cyprus = {
    .data = (void *)&cmn_config_data,
    .elements = FWK_MODULE_DYNAMIC_ELEMENTS(cmn_cyprus_get_table),
};
