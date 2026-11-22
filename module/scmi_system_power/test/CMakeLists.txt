#
# Arm SCP/MCP Software
# Copyright (c) 2023, Arm Limited and Contributors. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#

set(TEST_SRC mod_scmi_system_power)
set(TEST_FILE mod_scmi_system_power)

set(UNIT_TEST_TARGET mod_${TEST_MODULE}_unit_test)

set(MODULE_SRC ${MODULE_ROOT}/${TEST_MODULE}/src)
set(MODULE_INC ${MODULE_ROOT}/${TEST_MODULE}/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/scmi/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/power_domain/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/timer/include)
set(MODULE_UT_SRC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_INC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_MOCK_SRC ${CMAKE_CURRENT_LIST_DIR}/mocks)

list(APPEND MOCK_REPLACEMENTS fwk_module)
list(APPEND MOCK_REPLACEMENTS fwk_mm)
list(APPEND MOCK_REPLACEMENTS fwk_id)
list(APPEND MOCK_REPLACEMENTS fwk_core)

include(${SCP_ROOT}/unit_test/module_common.cmake)

target_compile_definitions(${UNIT_TEST_TARGET} PUBLIC "BUILD_HAS_MOD_POWER_DOMAIN")

# Exercise the real notification barrier with real framework IDs.
add_executable(scmi_warm_reset_order_unit_test warm_reset_order_unit_test.c
    ${SCP_ROOT}/framework/src/fwk_id.c)
target_include_directories(scmi_warm_reset_order_unit_test PRIVATE
    ${MODULE_INC} ${MODULE_UT_INC} ${FWK_INC_ROOT} ${OTHER_MODULE_INC})
target_compile_definitions(scmi_warm_reset_order_unit_test PRIVATE
    BUILD_HAS_SCMI_NOTIFICATIONS BUILD_HAS_NOTIFICATION
    BUILD_HAS_MOD_POWER_DOMAIN FWK_LOG_LEVEL=5)
target_compile_options(scmi_warm_reset_order_unit_test PRIVATE
    -ffunction-sections -fdata-sections)
target_link_options(scmi_warm_reset_order_unit_test PRIVATE -Wl,--gc-sections)
add_test(NAME scmi_warm_reset_order_unit_test
    COMMAND scmi_warm_reset_order_unit_test)
set_tests_properties(scmi_warm_reset_order_unit_test PROPERTIES TIMEOUT 5)
