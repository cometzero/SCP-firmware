#
# Arm SCP/MCP Software
# Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#
add_library(${SCP_MODULE_TARGET} SCP_MODULE)

target_include_directories(${SCP_MODULE_TARGET}
                           PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
                                  "${CMAKE_SOURCE_DIR}/module/cmn_cyprus/include"
                                  "${PRODUCT_ROOT}/automotive-rd/apollo-qvp/si0_ramfw/include")

file(GLOB_RECURSE SRC_FILES "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c")

target_sources(${SCP_MODULE_TARGET}
               PRIVATE
                        ${SRC_FILES})

target_link_libraries(${SCP_MODULE_TARGET}
                PRIVATE module-fmu
                        module-pfdi-monitor
                        module-ssu
                        module-scmi-system-power
                        module-si0-platform)

include(${CMAKE_CURRENT_LIST_DIR}/../../apollo_qvp_variant.cmake)
apollo_qvp_apply_platform_variant(${SCP_MODULE_TARGET})
