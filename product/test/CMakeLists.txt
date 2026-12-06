#
# Arm SCP/MCP Software
# Copyright (c) 2024-2026, Arm Limited and Contributors. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#

cmake_minimum_required(VERSION 3.18.3)

project(
    SCP_PRODUCT_UNIT_TEST
    VERSION 2.16.0
    DESCRIPTION "Arm SCP/MCP Software Product Unit Test"
    HOMEPAGE_URL
        "https://developer.arm.com/tools-and-software/open-source-software/firmware/scp-firmware"
    LANGUAGES C ASM)

find_package(Git)

if(LOG_LEVEL)
    set(SCP_LOG_LEVEL
        ${LOG_LEVEL}
        CACHE STRING "Set SCP Firmware log Level")
endif()

set(SCP_PRODUCT_UNIT_TEST_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(SCP_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../")

if(GIT_FOUND)
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" describe --tags --dirty --always
        WORKING_DIRECTORY "${SCP_PRODUCT_UNIT_TEST_DIR}"
        OUTPUT_VARIABLE SCP_UNIT_TEST_DESCRIBE
        OUTPUT_STRIP_TRAILING_WHITESPACE)
endif()

if(NOT SCP_FWK_TEST_DESCRIBE)
    set(SCP_FWK_TEST_DESCRIBE "v${SCP_FWK_TEST_VERSION}-<unknown>")
endif()

# Setup top level paths.

# Curent test directory
set(TEST_ROOT ${CMAKE_CURRENT_SOURCE_DIR})

# Common framework sources
set(FWK_SRC_ROOT ${SCP_ROOT}/framework/src)
set(FWK_INC_ROOT ${SCP_ROOT}/framework/include)

# CMSIS
set(CMSIS_ROOT ${SCP_ROOT}/contrib/cmsis/git/CMSIS/RTOS2)

# Source module directory
set(MODULE_ROOT ${SCP_ROOT}/module)

# Source product directory
set(PRODUCT_ROOT ${SCP_ROOT}/product)

# Unity and CMock sources
set(CMOCK_ROOT ${SCP_ROOT}/contrib/cmock/git)
set(UNITY_ROOT ${CMOCK_ROOT}/vendor/unity)
set(UNITY_SRC_ROOT ${UNITY_ROOT}/src)
set(CMOCK_SRC_ROOT ${CMOCK_ROOT}/src)

# Framework mock sources
set(FWK_MOCKS_SRC_ROOT ${SCP_ROOT}/unit_test/unity_mocks/mocks)

set(TEST_ON_HOST TRUE)

# Architecture sources
set(ARCH_ROOT ${SCP_ROOT}/arch/none/host)
set(ARCH_SRC_ROOT ${ARCH_ROOT}/src)

# Common flags
list(APPEND EXTRA_COMPILE_FLAGS -g3)
list(APPEND EXTRA_COMPILE_FLAGS -Wall)
list(APPEND EXTRA_COMPILE_FLAGS -Wextra)
list(APPEND EXTRA_COMPILE_FLAGS -Werror)
list(APPEND EXTRA_COMPILE_FLAGS -Wno-missing-field-initializers)
list(APPEND EXTRA_COMPILE_FLAGS -Wno-error=deprecated-declarations)
list(APPEND EXTRA_COMPILE_FLAGS -Wno-unused-parameter)
list(APPEND EXTRA_COMPILE_FLAGS -Wno-strict-aliasing)
list(APPEND EXTRA_COMPILE_FLAGS -std=gnu11)
list(APPEND EXTRA_COMPILE_FLAGS -DBUILD_MODE_DEBUG)
list(APPEND EXTRA_COMPILE_FLAGS -DBUILD_TESTS)
list(APPEND EXTRA_COMPILE_FLAGS -p)
list(APPEND EXTRA_COMPILE_FLAGS --coverage)
if(SCP_LOG_LEVEL)
    list(APPEND EXTRA_COMPILE_FLAGS -DFWK_LOG_LEVEL=${SCP_LOG_LEVEL})
endif()

set(CMAKE_CXX_FLAGS_DEBUG_INIT ${EXTRA_COMPILE_CFLAGS_STR})

# Create a list of common framework sources.
list(APPEND FWK_SRC ${CMOCK_SRC_ROOT}/cmock.c)
list(APPEND FWK_SRC ${FWK_SRC_ROOT}/fwk_arch.c)
list(APPEND FWK_SRC ${FWK_SRC_ROOT}/fwk_core.c)
list(APPEND FWK_SRC ${FWK_SRC_ROOT}/fwk_dlist.c)
list(APPEND FWK_SRC ${FWK_SRC_ROOT}/fwk_id.c)
list(APPEND FWK_SRC ${FWK_SRC_ROOT}/fwk_interrupt.c)
list(APPEND FWK_SRC ${FWK_SRC_ROOT}/fwk_io.c)
list(APPEND FWK_SRC ${FWK_SRC_ROOT}/fwk_log.c)
list(APPEND FWK_SRC ${FWK_SRC_ROOT}/fwk_mm.c)
list(APPEND FWK_SRC ${FWK_SRC_ROOT}/fwk_module.c)
list(APPEND FWK_SRC ${FWK_SRC_ROOT}/fwk_ring.c)
list(APPEND FWK_SRC ${FWK_SRC_ROOT}/fwk_slist.c)
list(APPEND FWK_SRC ${FWK_SRC_ROOT}/fwk_status.c)
list(APPEND FWK_SRC ${FWK_SRC_ROOT}/fwk_string.c)
list(APPEND FWK_SRC ${FWK_SRC_ROOT}/fwk_delayed_resp.c)
list(APPEND FWK_SRC ${FWK_SRC_ROOT}/fwk_time.c)
list(APPEND FWK_SRC ${ARCH_ROOT}/src/arch_interrupt.c)
list(APPEND FWK_SRC ${UNITY_SRC_ROOT}/unity.c)

list(APPEND SCP_UNITY_SRC ${SCP_ROOT}/unit_test/unity_mocks/scp_unity.c)

#Append common unit tests under product/ below here (alphabetical order)
list(APPEND UNIT_PRODUCT automotive-rd/module/fmu)
list(APPEND UNIT_PRODUCT automotive-rd/module/gicx00_multiview)
list(APPEND UNIT_PRODUCT automotive-rd/module/test_gic_power)
list(APPEND UNIT_PRODUCT automotive-rd/module/sbistc)
list(APPEND UNIT_PRODUCT automotive-rd/module/ssu)
list(APPEND UNIT_PRODUCT automotive-rd/module/pcie_discovery)
list(APPEND UNIT_PRODUCT automotive-rd/module/pcie_setup)
list(APPEND UNIT_PRODUCT automotive-rd/rd1ae/module/safety_island_platform)
list(APPEND UNIT_PRODUCT automotive-rd/rdaspen/module/cluster_control)
list(APPEND UNIT_PRODUCT automotive-rd/rdaspen/module/pfdi_monitor)
list(APPEND UNIT_PRODUCT automotive-rd/rdaspen/module/platform_smcf)
list(APPEND UNIT_PRODUCT automotive-rd/rdaspen/module/ras_handlers)
list(APPEND UNIT_PRODUCT automotive-rd/rdaspen/module/ros_clock)
list(APPEND UNIT_PRODUCT automotive-rd/rdaspen/module/si0_platform)
list(APPEND UNIT_PRODUCT automotive-rd/module/smcf_service)
list(APPEND UNIT_PRODUCT automotive-rd/module/telemetry_client)
list(APPEND UNIT_PRODUCT automotive-rd/rdaspen/module/smcf_client)
list(APPEND UNIT_PRODUCT optee/common/module/mbx)

list(LENGTH UNIT_PRODUCT UNIT_PRODUCT_MAX)

enable_testing()
include(CTest)

add_test(
    NAME automotive_rd_pcie_module_paths
    COMMAND ${CMAKE_COMMAND} -DSCP_ROOT=${SCP_ROOT} -P
            ${CMAKE_CURRENT_SOURCE_DIR}/check_automotive_rd_pcie_module_paths.cmake)

add_executable(apollo_fvp_pcie_cmn_routes_test
    ${SCP_ROOT}/product/automotive-rd/apollo-fvp/si0_ramfw/test/test_pcie_cmn_routes.c)
target_include_directories(apollo_fvp_pcie_cmn_routes_test PRIVATE
    ${SCP_ROOT}/framework/include
    ${SCP_ROOT}/framework/test/include
    ${SCP_ROOT}/module/cmn_cyprus/include
    ${SCP_ROOT}/product/automotive-rd/apollo-fvp/si0_ramfw/include
    ${SCP_ROOT}/product/automotive-rd/apollo-fvp/si0_ramfw/test)
target_compile_options(apollo_fvp_pcie_cmn_routes_test PRIVATE
    ${EXTRA_COMPILE_FLAGS})
target_link_options(apollo_fvp_pcie_cmn_routes_test PRIVATE --coverage)
add_test(
    NAME apollo_fvp_pcie_cmn_routes_test
    COMMAND apollo_fvp_pcie_cmn_routes_test)

add_executable(apollo_qvp_gic_multiview_map_test
    ${SCP_ROOT}/product/automotive-rd/apollo-qvp/si0_ramfw/test/test_gic_multiview_map.c)
target_include_directories(apollo_qvp_gic_multiview_map_test PRIVATE
    ${SCP_ROOT}/framework/include
    ${SCP_ROOT}/framework/test/include
    ${SCP_ROOT}/product/automotive-rd/module/gicx00_multiview/include
    ${SCP_ROOT}/product/automotive-rd/apollo-qvp/si0_ramfw/include)
target_compile_options(apollo_qvp_gic_multiview_map_test PRIVATE
    ${EXTRA_COMPILE_FLAGS} -UNDEBUG)
target_link_options(apollo_qvp_gic_multiview_map_test PRIVATE --coverage)
add_test(
    NAME apollo_qvp_gic_multiview_map_test
    COMMAND apollo_qvp_gic_multiview_map_test)

# cmake-lint: disable=E1120
foreach(idx RANGE ${UNIT_PRODUCT_MAX})
    if(idx EQUAL UNIT_PRODUCT_MAX)
        break()
    endif()

    list(GET UNIT_PRODUCT ${idx} TEST_MODULE)

    add_subdirectory(${SCP_ROOT}/product/${TEST_MODULE}/test
        ${CMAKE_BINARY_DIR}/${TEST_MODULE})

endforeach()

# Exercise the private FMU implementation selected by the QVP firmware.
foreach(TEST_SRC mod_fmu fmu_system fmu_gic_mhu fmu_ni710ae)
    set(TEST_FILE ${TEST_SRC})
    set(UNIT_TEST_TARGET apollo_qvp_${TEST_SRC}_unit_test)
    set(MODULE_SRC ${PRODUCT_ROOT}/automotive-rd/apollo-qvp/module/fmu/src)
    set(MODULE_INC ${PRODUCT_ROOT}/automotive-rd/apollo-qvp/module/fmu/include)
    set(MODULE_UT_SRC ${PRODUCT_ROOT}/automotive-rd/apollo-qvp/module/fmu/test)
    set(MODULE_UT_INC ${MODULE_UT_SRC})
    set(MODULE_UT_MOCK_SRC ${MODULE_UT_SRC}/mocks)
    set(OTHER_MODULE_INC ${MODULE_ROOT}/timer/include)
    set(MOCK_REPLACEMENTS fwk_module fwk_core fwk_interrupt fwk_notification)
    unset(${TEST_FILE}_FWK_SRC)
    unset(${TEST_FILE}_MOCK_SRC)
    include(${SCP_ROOT}/unit_test/module_common.cmake)
    target_compile_definitions(${UNIT_TEST_TARGET} PUBLIC BUILD_HAS_NOTIFICATION)
endforeach()

foreach(TEST_SRC mod_test_ae mod_test_mhu_fce mod_test_fmu)
    string(REPLACE "mod_" "" AE_MODULE ${TEST_SRC})
    set(TEST_FILE ${TEST_SRC})
    set(UNIT_TEST_TARGET apollo_qvp_${TEST_SRC}_unit_test)
    set(MODULE_SRC ${PRODUCT_ROOT}/automotive-rd/apollo-qvp/module/${AE_MODULE}/src)
    if(TEST_SRC STREQUAL "mod_test_fmu")
        set(MODULE_SRC ${PRODUCT_ROOT}/automotive-rd/module/test_fmu/src)
    endif()
    set(MODULE_INC ${PRODUCT_ROOT}/automotive-rd/apollo-qvp/module/fmu/include)
    set(MODULE_UT_SRC ${PRODUCT_ROOT}/automotive-rd/apollo-qvp/module/test_ae/test)
    set(MODULE_UT_INC ${MODULE_UT_SRC})
    set(MODULE_UT_MOCK_SRC ${MODULE_UT_SRC}/mocks)
    set(OTHER_MODULE_INC
        ${MODULE_ROOT}/timer/include ${MODULE_ROOT}/mhu3/include
        ${MODULE_ROOT}/transport/include ${MODULE_ROOT}/integration_test/include
        ${PRODUCT_ROOT}/automotive-rd/apollo-qvp/si0_ramfw/include)
    set(MOCK_REPLACEMENTS fwk_module fwk_core fwk_interrupt fwk_notification)
    include(${SCP_ROOT}/unit_test/module_common.cmake)
    target_compile_definitions(${UNIT_TEST_TARGET} PUBLIC BUILD_HAS_NOTIFICATION
        BUILD_HAS_FAST_CHANNELS BUILD_HAS_MOD_TRANSPORT BUILD_HAS_MOD_TEST_AE
        BUILD_HAS_MOD_TEST_MHU_FCE BUILD_HAS_MOD_TEST_FMU)
endforeach()
