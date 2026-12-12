#
# Arm SCP/MCP Software
# Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#

set(TEST_SRC mod_telemetry_client)
set(TEST_FILE mod_telemetry_client)

set(UNIT_TEST_TARGET mod_telemetry_client_unit_test)

set(MODULE_SRC ${PRODUCT_ROOT}/${TEST_MODULE}/src)
set(MODULE_INC ${PRODUCT_ROOT}/${TEST_MODULE}/include)
set(MODULE_UT_SRC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_INC ${CMAKE_CURRENT_LIST_DIR})

list(APPEND MOCK_REPLACEMENTS fwk_id)
list(APPEND MOCK_REPLACEMENTS fwk_mm)
list(APPEND MOCK_REPLACEMENTS fwk_module)

list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/clock/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/scmi_telemetry/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/telemetry/include)
list(APPEND OTHER_MODULE_INC
     ${PRODUCT_ROOT}/automotive-rd/apollo-fvp/module/smcf_service/include)
list(APPEND OTHER_MODULE_INC ${PRODUCT_ROOT}/automotive-rd/apollo-fvp/si0_ramfw)
list(APPEND OTHER_MODULE_INC
     ${PRODUCT_ROOT}/automotive-rd/apollo-fvp/si0_ramfw/include)

include(${SCP_ROOT}/unit_test/module_common.cmake)

target_sources(${UNIT_TEST_TARGET} PRIVATE
    ${MODULE_SRC}/telemetry_client_metrics.c)
