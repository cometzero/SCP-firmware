#
# Arm SCP/MCP Software
# Copyright (c) 2025, Arm Limited and Contributors. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#

# Test mod_si0_platform.c

set(TEST_SRC mod_si0_platform)
set(TEST_FILE mod_si0_platform)

set(UNIT_TEST_TARGET mod_si0_platform_unit_test)

set(MODULE_SRC ${PRODUCT_ROOT}/${TEST_MODULE}/src)
set(MODULE_INC ${PRODUCT_ROOT}/${TEST_MODULE}/include)

set(MODULE_UT_SRC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_INC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_MOCK_SRC ${CMAKE_CURRENT_LIST_DIR}/mocks)

list(APPEND MOCK_REPLACEMENTS fwk_id)
list(APPEND MOCK_REPLACEMENTS fwk_module)
list(APPEND MOCK_REPLACEMENTS fwk_notification)

list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/power_domain/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/ppu_v1/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/system_power/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/scmi/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/scmi_system_power/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/transport/include)

include(${SCP_ROOT}/unit_test/module_common.cmake)

target_compile_definitions(${UNIT_TEST_TARGET} PUBLIC
                           "BUILD_HAS_NOTIFICATION")

target_sources(${UNIT_TEST_TARGET}
    PRIVATE
        ${MODULE_UT_MOCK_SRC}/Mocksi0_platform.c)


# Test platform_power_mgmt.c

set(TEST_SRC platform_power_mgmt)
set(TEST_FILE platform_power_mgmt)

set(UNIT_TEST_TARGET mod_si0_platform_platform_power_mgmt_unit_test)

set(MODULE_SRC ${PRODUCT_ROOT}/${TEST_MODULE}/src)
set(MODULE_INC ${PRODUCT_ROOT}/${TEST_MODULE}/include)

set(MODULE_UT_SRC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_INC ${CMAKE_CURRENT_LIST_DIR})

list(APPEND MOCK_REPLACEMENTS fwk_id)
list(APPEND MOCK_REPLACEMENTS fwk_module)

include(${SCP_ROOT}/unit_test/module_common.cmake)

target_compile_definitions(${UNIT_TEST_TARGET} PUBLIC
                           "BUILD_HAS_MOD_POWER_DOMAIN")

# Cooperative handshake: real state machine with a controllable timer.
add_executable(platform_rse_cooperative_unit_test
    platform_rse_cooperative_unit_test.c
    ${SCP_ROOT}/framework/src/fwk_id.c)
target_include_directories(platform_rse_cooperative_unit_test PRIVATE
    ${MODULE_INC} ${FWK_INC_ROOT} ${CMAKE_CURRENT_LIST_DIR}
    ${MODULE_ROOT}/timer/include ${MODULE_ROOT}/transport/include)
target_compile_definitions(platform_rse_cooperative_unit_test PRIVATE
    FWK_LOG_LEVEL=5)
add_test(NAME platform_rse_cooperative_unit_test
    COMMAND platform_rse_cooperative_unit_test)
set_tests_properties(platform_rse_cooperative_unit_test PROPERTIES TIMEOUT 5)

# End-to-end native policy barrier with real callbacks, IDs and PPU MMIO logic.
add_executable(policy_handshake_unit_test policy_handshake_unit_test.c
    ${MODULE_ROOT}/ppu_v1/src/ppu_v1.c ${SCP_ROOT}/framework/src/fwk_id.c)
target_include_directories(policy_handshake_unit_test PRIVATE
    ${MODULE_INC} ${FWK_INC_ROOT} ${CMAKE_CURRENT_LIST_DIR}
    ${SCP_ROOT}/arch/none/host/include ${OTHER_MODULE_INC}
    ${MODULE_ROOT}/timer/include)
target_compile_definitions(policy_handshake_unit_test PRIVATE
    BUILD_HAS_NOTIFICATION BUILD_HAS_SCMI_NOTIFICATIONS
    BUILD_HAS_MOD_TIMER BUILD_HAS_MOD_POWER_DOMAIN FWK_LOG_LEVEL=5
    SCMI_IMPL="${MODULE_ROOT}/scmi_system_power/src/mod_scmi_system_power.c"
    PPU_IMPL="${MODULE_ROOT}/ppu_v1/src/mod_ppu_v1.c")
target_compile_options(policy_handshake_unit_test PRIVATE -ffunction-sections -fdata-sections)
target_link_options(policy_handshake_unit_test PRIVATE -Wl,--gc-sections)
add_test(NAME policy_handshake_unit_test COMMAND policy_handshake_unit_test)
set_tests_properties(policy_handshake_unit_test PROPERTIES TIMEOUT 5)
