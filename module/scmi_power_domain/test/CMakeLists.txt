#
# Arm SCP/MCP Software
# Copyright (c) 2024, Arm Limited and Contributors. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#

set(TEST_SRC mod_scmi_power_domain)
set(TEST_FILE mod_scmi_power_domain)

set(UNIT_TEST_TARGET mod_${TEST_MODULE}_unit_test)

set(MODULE_SRC ${MODULE_ROOT}/${TEST_MODULE}/src)
set(MODULE_INC ${MODULE_ROOT}/${TEST_MODULE}/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/scmi/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/power_domain/include)
set(MODULE_UT_SRC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_INC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_MOCK_SRC ${CMAKE_CURRENT_LIST_DIR}/mocks)

list(APPEND MOCK_REPLACEMENTS fwk_module)
list(APPEND MOCK_REPLACEMENTS fwk_id)
list(APPEND MOCK_REPLACEMENTS fwk_core)

include(${SCP_ROOT}/unit_test/module_common.cmake)

target_compile_definitions(${UNIT_TEST_TARGET} PUBLIC "BUILD_HAS_MOD_POWER_DOMAIN")
target_compile_definitions(${UNIT_TEST_TARGET} PUBLIC "BUILD_HAS_AGENT_LOGICAL_DOMAIN")

add_executable(scmi_core_off_policy_unit_test
    core_off_policy_unit_test.c ${SCP_ROOT}/framework/src/fwk_id.c
    ${MODULE_ROOT}/ppu_v1/src/ppu_v1.c)
target_include_directories(scmi_core_off_policy_unit_test PRIVATE
    ${MODULE_UT_INC} ${SCP_ROOT}/framework/include
    ${SCP_ROOT}/arch/none/host/include ${MODULE_INC}
    ${MODULE_ROOT}/scmi/include ${MODULE_ROOT}/power_domain/include
    ${MODULE_ROOT}/ppu_v1/include ${MODULE_ROOT}/timer/include)
target_compile_definitions(scmi_core_off_policy_unit_test PRIVATE
    BUILD_HAS_MOD_POWER_DOMAIN BUILD_HAS_MOD_PPU_V1 BUILD_HAS_MOD_TIMER
    FWK_LOG_LEVEL=5
    PPU_IMPL="${MODULE_ROOT}/ppu_v1/src/mod_ppu_v1.c")
target_compile_options(scmi_core_off_policy_unit_test PRIVATE
    -ffunction-sections -fdata-sections)
target_link_options(scmi_core_off_policy_unit_test PRIVATE -Wl,--gc-sections)
add_test(NAME scmi_core_off_policy_unit_test COMMAND scmi_core_off_policy_unit_test)
