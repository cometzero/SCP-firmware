#
# Arm SCP/MCP Software
# Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#
add_library(${SCP_MODULE_TARGET} SCP_MODULE)

target_include_directories(${SCP_MODULE_TARGET}
                           PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
                           PRIVATE "${CMAKE_SOURCE_DIR}/module/ppu_v1/src")

target_compile_definitions(
    ${SCP_MODULE_TARGET}
    PRIVATE
        -DPC_CONFIGURED_CORES_COUNT=${SCP_PC_CONFIGURED_CORES_COUNT})

target_sources(
    ${SCP_MODULE_TARGET}
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/mod_si0_platform.c"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/platform_power_mgmt.c"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/platform_rse.c")

target_link_libraries(
    ${SCP_MODULE_TARGET}
    PRIVATE module-transport module-timer module-power-domain
    module-scmi module-scmi-system-power module-system-power module-ppu-v1 module-sds
    module-apcontext module-pfdi-monitor)

if("pmic" IN_LIST SCP_MODULES)
    target_link_libraries(${SCP_MODULE_TARGET} PRIVATE module-pmic)
endif()

include(${CMAKE_CURRENT_LIST_DIR}/../../apollo_qvp_variant.cmake)
apollo_qvp_apply_platform_variant(${SCP_MODULE_TARGET})
