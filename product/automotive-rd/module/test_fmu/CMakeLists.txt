#
# Arm SCP/MCP Software
# Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#
add_library(${SCP_MODULE_TARGET} SCP_MODULE)

target_sources(
    ${SCP_MODULE_TARGET}
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/mod_test_fmu.c")

target_link_libraries(
    ${SCP_MODULE_TARGET}
    PRIVATE module-integration-test fmu-control module-fmu module-timer)

set(PLATFORM_FMU_PARAMETERS_INCLUDE_DIR "" CACHE PATH "Include path of platform-specific header file with FMU test parameters")

if(PLATFORM_FMU_PARAMETERS_INCLUDE_DIR)
    target_include_directories(
        ${SCP_MODULE_TARGET}
        PRIVATE
            ${PLATFORM_FMU_PARAMETERS_INCLUDE_DIR})
else()
    message(FATAL_ERROR "PLATFORM_FMU_PARAMETERS_INCLUDE_DIR must be defined")
endif()
