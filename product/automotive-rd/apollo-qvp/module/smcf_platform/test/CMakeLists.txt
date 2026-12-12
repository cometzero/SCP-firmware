#
# Arm SCP/MCP Software
# Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#

set(TEST_SRC mod_smcf_platform)
set(TEST_FILE mod_smcf_platform)

set(UNIT_TEST_TARGET mod_smcf_platform_unit_test)

set(MODULE_SRC ${PRODUCT_ROOT}/${TEST_MODULE}/src)
set(MODULE_INC ${PRODUCT_ROOT}/${TEST_MODULE}/include)
set(MODULE_UT_SRC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_INC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_MOCK_SRC ${CMAKE_CURRENT_LIST_DIR}/mocks)

list(APPEND MOCK_REPLACEMENTS fwk_module)
list(APPEND MOCK_REPLACEMENTS fwk_core)
list(APPEND MOCK_REPLACEMENTS fwk_notification)

list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/smcf/include)
list(APPEND OTHER_MODULE_INC ${PRODUCT_ROOT}/automotive-rd/apollo-qvp/si0_ramfw/include)

include(${SCP_ROOT}/unit_test/module_common.cmake)

target_compile_definitions(${UNIT_TEST_TARGET} PUBLIC
                           "BUILD_HAS_NOTIFICATION"
                           "PC_CONFIGURED_CORES_COUNT=4")

target_sources(${UNIT_TEST_TARGET}
    PRIVATE ${PRODUCT_ROOT}/automotive-rd/apollo-qvp/si0_ramfw/config_smcf.c)
