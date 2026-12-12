#
# Arm SCP/MCP Software
# Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#

# Test mod_si0_platform.c

set(TEST_SRC mod_si0_platform)
set(TEST_FILE mod_si0_platform)

set(UNIT_TEST_TARGET apollo_qvp_mod_si0_platform_unit_test)

set(MODULE_SRC ${PRODUCT_ROOT}/${TEST_MODULE}/src)
set(MODULE_INC ${PRODUCT_ROOT}/${TEST_MODULE}/include)

set(MODULE_UT_SRC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_INC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_MOCK_SRC ${CMAKE_CURRENT_LIST_DIR}/mocks)

list(APPEND MOCK_REPLACEMENTS fwk_id)
list(APPEND MOCK_REPLACEMENTS fwk_module)
list(APPEND MOCK_REPLACEMENTS fwk_notification)
list(APPEND MOCK_REPLACEMENTS fwk_interrupt)
list(APPEND MOCK_REPLACEMENTS fwk_core)

list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/power_domain/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/apcontext/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/timer/include)
list(APPEND OTHER_MODULE_INC ${PRODUCT_ROOT}/automotive-rd/apollo-qvp/module/pfdi_monitor/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/ppu_v1/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/ppu_v1/src)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/system_power/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/timer/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/scmi/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/scmi_system_power/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/transport/include)

include(${SCP_ROOT}/unit_test/module_common.cmake)

target_compile_definitions(${UNIT_TEST_TARGET} PUBLIC
                           "BUILD_HAS_NOTIFICATION"
                           "BUILD_HAS_SCMI_NOTIFICATIONS"
                           "FWK_MODULE_IDX_RAS_HANDLERS=1"
                           "PC_CONFIGURED_CORES_COUNT=4")

target_sources(${UNIT_TEST_TARGET}
    PRIVATE
        ${MODULE_UT_MOCK_SRC}/Mocksi0_platform.c
        ${MODULE_UT_MOCK_SRC}/ppu_v1_stub.c)


# Test platform_rse.c

set(TEST_SRC platform_rse)
set(TEST_FILE platform_rse)

set(UNIT_TEST_TARGET apollo_qvp_mod_si0_platform_platform_rse_unit_test)

set(MODULE_SRC ${PRODUCT_ROOT}/${TEST_MODULE}/src)
set(MODULE_INC ${PRODUCT_ROOT}/${TEST_MODULE}/include)

set(MODULE_UT_SRC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_INC ${CMAKE_CURRENT_LIST_DIR})

list(APPEND MOCK_REPLACEMENTS fwk_core)
list(APPEND MOCK_REPLACEMENTS fwk_module)

list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/timer/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/transport/include)

include(${SCP_ROOT}/unit_test/module_common.cmake)


target_compile_definitions(${UNIT_TEST_TARGET} PUBLIC BUILD_HAS_SCMI_NOTIFICATIONS)

# Test platform_power_mgmt.c

set(TEST_SRC platform_power_mgmt)
set(TEST_FILE platform_power_mgmt)

set(UNIT_TEST_TARGET apollo_qvp_mod_si0_platform_platform_power_mgmt_unit_test)

set(MODULE_SRC ${PRODUCT_ROOT}/${TEST_MODULE}/src)
set(MODULE_INC ${PRODUCT_ROOT}/${TEST_MODULE}/include)

set(MODULE_UT_SRC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_INC ${CMAKE_CURRENT_LIST_DIR})

list(APPEND MOCK_REPLACEMENTS fwk_id)
list(APPEND MOCK_REPLACEMENTS fwk_module)

include(${SCP_ROOT}/unit_test/module_common.cmake)

target_compile_definitions(${UNIT_TEST_TARGET} PUBLIC
                           "BUILD_HAS_MOD_POWER_DOMAIN")
