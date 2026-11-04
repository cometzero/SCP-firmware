#
# Arm SCP/MCP Software
# Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#

# Select RTL (1) or FVP (0) expectations for the variant-specific fixes.
set(SCP_TEST_PLATFORM_VARIANT 1 CACHE STRING "Platform variant for RAS tests")
add_compile_definitions(
    PLATFORM_VARIANT=${SCP_TEST_PLATFORM_VARIANT}
    RD_ASPEN_VARIANT_FVP=0
    RD_ASPEN_VARIANT_RTL=1)

set(TEST_SRC mod_fmu)
set(TEST_FILE mod_fmu)
set(UNIT_TEST_TARGET mod_fmu_unit_test)

set(MODULE_SRC ${PRODUCT_ROOT}/${TEST_MODULE}/src)
set(MODULE_INC ${PRODUCT_ROOT}/${TEST_MODULE}/include)
set(MODULE_UT_SRC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_INC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_MOCK_SRC ${CMAKE_CURRENT_LIST_DIR}/mocks)

list(APPEND OTHER_MODULE_INC ${PRODUCT_ROOT}/automotive-rd/rdaspen/module/ras_handlers/include)
list(APPEND OTHER_MODULE_INC ${PRODUCT_ROOT}/automotive-rd/module/ssu/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/timer/include)
list(APPEND MOCK_REPLACEMENTS fwk_module)
list(APPEND MOCK_REPLACEMENTS fwk_core)
list(APPEND MOCK_REPLACEMENTS fwk_interrupt)
list(APPEND MOCK_REPLACEMENTS fwk_notification)

include(${SCP_ROOT}/unit_test/module_common.cmake)

target_sources(
    ${UNIT_TEST_TARGET}
    PRIVATE "${MODULE_SRC}/control/mod_fmu_control.c")

target_compile_definitions(${UNIT_TEST_TARGET} PUBLIC "BUILD_HAS_NOTIFICATION")

set(TEST_SRC fmu_system)
set(TEST_FILE fmu_system)
set(UNIT_TEST_TARGET fmu_system_unit_test)

set(MODULE_SRC ${PRODUCT_ROOT}/${TEST_MODULE}/src)
set(MODULE_INC ${PRODUCT_ROOT}/${TEST_MODULE}/include)
set(MODULE_UT_SRC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_INC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_MOCK_SRC ${CMAKE_CURRENT_LIST_DIR}/mocks)

list(APPEND MOCK_REPLACEMENTS fwk_module)
list(APPEND MOCK_REPLACEMENTS fwk_core)
list(APPEND MOCK_REPLACEMENTS fwk_interrupt)

include(${SCP_ROOT}/unit_test/module_common.cmake)

target_sources(
    ${UNIT_TEST_TARGET}
    PRIVATE "${MODULE_SRC}/control/fmu_system_control.c")

set(TEST_SRC fmu_gic)
set(TEST_FILE fmu_gic)
set(UNIT_TEST_TARGET fmu_gic_unit_test)

set(MODULE_SRC ${PRODUCT_ROOT}/${TEST_MODULE}/src)
set(MODULE_INC ${PRODUCT_ROOT}/${TEST_MODULE}/include)
set(MODULE_UT_SRC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_INC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_MOCK_SRC ${CMAKE_CURRENT_LIST_DIR}/mocks)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/timer/include)

list(APPEND MOCK_REPLACEMENTS fwk_module)
list(APPEND MOCK_REPLACEMENTS fwk_core)
list(APPEND MOCK_REPLACEMENTS fwk_interrupt)

include(${SCP_ROOT}/unit_test/module_common.cmake)

target_sources(
    ${UNIT_TEST_TARGET}
    PRIVATE "${MODULE_SRC}/control/fmu_gic_control.c")

set(TEST_SRC fmu_mhu320)
set(TEST_FILE fmu_mhu320)
set(UNIT_TEST_TARGET fmu_mhu320_unit_test)

set(MODULE_SRC ${PRODUCT_ROOT}/${TEST_MODULE}/src)
set(MODULE_INC ${PRODUCT_ROOT}/${TEST_MODULE}/include)
set(MODULE_UT_SRC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_INC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_MOCK_SRC ${CMAKE_CURRENT_LIST_DIR}/mocks)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/timer/include)

list(APPEND MOCK_REPLACEMENTS fwk_module)
list(APPEND MOCK_REPLACEMENTS fwk_core)
list(APPEND MOCK_REPLACEMENTS fwk_interrupt)

include(${SCP_ROOT}/unit_test/module_common.cmake)

target_sources(
    ${UNIT_TEST_TARGET}
    PRIVATE "${MODULE_SRC}/control/fmu_mhu320_control.c")

set(TEST_SRC fmu_ni710ae)
set(TEST_FILE fmu_ni710ae)
set(UNIT_TEST_TARGET fmu_ni710ae_unit_test)

set(MODULE_SRC ${PRODUCT_ROOT}/${TEST_MODULE}/src)
set(MODULE_INC ${PRODUCT_ROOT}/${TEST_MODULE}/include)
set(MODULE_UT_SRC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_INC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_MOCK_SRC ${CMAKE_CURRENT_LIST_DIR}/mocks)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/timer/include)

list(APPEND MOCK_REPLACEMENTS fwk_module)
list(APPEND MOCK_REPLACEMENTS fwk_core)
list(APPEND MOCK_REPLACEMENTS fwk_interrupt)

include(${SCP_ROOT}/unit_test/module_common.cmake)

target_sources(
    ${UNIT_TEST_TARGET}
    PRIVATE "${MODULE_SRC}/control/fmu_ni710ae_control.c")
