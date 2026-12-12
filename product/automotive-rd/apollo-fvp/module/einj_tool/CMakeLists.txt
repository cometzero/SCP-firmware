#
# Arm SCP/MCP Software
# Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#
add_library(${SCP_MODULE_TARGET} SCP_MODULE)

target_include_directories(${SCP_MODULE_TARGET}
                           PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
                                  "${CMAKE_SOURCE_DIR}/module/cmn_cyprus/include")

if(SCP_ENABLE_DEBUGGER)
    target_sources(${SCP_MODULE_TARGET}
                   PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/mod_einj.c"
                           "${CMAKE_CURRENT_SOURCE_DIR}/src/mod_einj_cmn.c"
                           "${CMAKE_CURRENT_SOURCE_DIR}/src/mod_einj_fmu.c"
                           "${CMAKE_CURRENT_SOURCE_DIR}/src/mod_einj_ras_720ae_gic.c"
                           "${CMAKE_CURRENT_SOURCE_DIR}/src/mod_einj_ras_r82ae.c")

    target_link_libraries(${SCP_MODULE_TARGET}
                          PRIVATE fmu-control
                                  module-fmu
                                  module-ssu
                                  debugger)
endif()

include(${CMAKE_CURRENT_LIST_DIR}/../../apollo_fvp_variant.cmake)
apollo_fvp_apply_platform_variant(${SCP_MODULE_TARGET})
