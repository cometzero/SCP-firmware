#
# Arm SCP/MCP Software
# Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#

add_library(${SCP_MODULE_TARGET} SCP_MODULE)

target_include_directories(${SCP_MODULE_TARGET}
                           PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")

target_sources(
    ${SCP_MODULE_TARGET} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/mod_fmu.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/fmu_system.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/fmu_gic.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/fmu_mhu320.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/fmu_ni710ae.c")


target_link_libraries(
    ${SCP_MODULE_TARGET}
    PRIVATE
        module-timer
        module-ras-handlers)

include(${CMAKE_CURRENT_LIST_DIR}/../../rdaspen/rdaspen_variant.cmake)
rdaspen_apply_platform_variant(${SCP_MODULE_TARGET})

add_library(fmu-control STATIC EXCLUDE_FROM_ALL)

target_include_directories(
    fmu-control PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")

if(PLATFORM_FMU_PARAMETERS_INCLUDE_DIR)
    target_include_directories(
        fmu-control PRIVATE ${PLATFORM_FMU_PARAMETERS_INCLUDE_DIR})
endif()

target_sources(
    fmu-control PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/control/mod_fmu_control.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/control/fmu_system_control.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/control/fmu_gic_control.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/control/fmu_mhu320_control.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/control/fmu_ni710ae_control.c")

target_link_libraries(fmu-control PUBLIC ${SCP_MODULE_TARGET})

rdaspen_apply_platform_variant(fmu-control)
