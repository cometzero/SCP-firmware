#
# Arm SCP/MCP Software
# Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#
set(MODULE_SRC ${PRODUCT_ROOT}/${TEST_MODULE}/src)
set(MODULE_INC ${PRODUCT_ROOT}/${TEST_MODULE}/include)

set(MODULE_UT_SRC ${CMAKE_CURRENT_LIST_DIR})
set(MODULE_UT_INC ${CMAKE_CURRENT_LIST_DIR})

list(APPEND OTHER_MODULE_INC
        ${PRODUCT_ROOT}/automotive-rd/module/ssu/include)
list(APPEND OTHER_MODULE_INC
        ${PRODUCT_ROOT}/automotive-rd/module/fmu/include)
list(APPEND OTHER_MODULE_INC
        ${PRODUCT_ROOT}/automotive-rd/apollo-fvp/module/pfdi_monitor/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/transport/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/timer/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/scmi_system_power/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/cmn_cyprus/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/scmi_system_power/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/cmn_cyprus/include)
list(APPEND OTHER_MODULE_INC ${MODULE_ROOT}/scmi_system_power/include)
list(APPEND OTHER_MODULE_INC
        ${PRODUCT_ROOT}/automotive-rd/apollo-fvp/module/si0_platform/include)
list(APPEND OTHER_MODULE_INC ${MODULE_INC}/cper)
list(APPEND OTHER_MODULE_INC ${PRODUCT_ROOT}/automotive-rd/apollo-fvp/si0_ramfw/include)
# Target 1: mod_ras_handlers unit test
# Select RTL (1) or FVP (0) expectations for the variant-specific fixes.
set(SCP_TEST_PLATFORM_VARIANT 1 CACHE STRING "Platform variant for RAS tests")
add_compile_definitions(
    APOLLO_FVP_PLATFORM_VARIANT=${SCP_TEST_PLATFORM_VARIANT}
    APOLLO_FVP_VARIANT_FVP=0
    APOLLO_FVP_VARIANT_RTL=1)

set(TEST_SRC mod_ras_handlers)
set(TEST_FILE mod_ras_handlers)
set(UNIT_TEST_TARGET mod_ras_handlers)

list(APPEND MOCK_REPLACEMENTS fwk_id)
list(APPEND MOCK_REPLACEMENTS fwk_module)
list(APPEND MOCK_REPLACEMENTS fwk_core)
list(APPEND MOCK_REPLACEMENTS fwk_interrupt)
list(APPEND MOCK_REPLACEMENTS fwk_notification)

include(${SCP_ROOT}/unit_test/module_common.cmake)

target_compile_definitions(${UNIT_TEST_TARGET} PUBLIC
                           "BUILD_HAS_MOD_TRANSPORT"
                           "BUILD_HAS_MOD_PFDI_MONITOR"
                           "BUILD_HAS_NOTIFICATION"
                           "BUILD_HAS_SCMI_NOTIFICATIONS"
                           "FWK_MODULE_IDX_FMU=1"
                           "FWK_MODULE_IDX_SCMI_SYSTEM_POWER=2"
                           "FWK_MODULE_IDX_PFDI_MONITOR=2"
                           "FWK_MODULE_IDX_SI0_PLATFORM=3")

target_sources(${UNIT_TEST_TARGET}
        PRIVATE "${MODULE_SRC}/ap_ras_handler.c"
                "${MODULE_SRC}/gic_720ae/gic_720ae_ras_handler.c"
                "${MODULE_SRC}/gic_720ae/gic_720ae_context.c"
                "${MODULE_SRC}/gic_720ae/gic_720ae_spi_error_recovery.c"
                "${MODULE_SRC}/gic_720ae/gic_720ae_sgi_error_recovery.c"
                "${MODULE_SRC}/gic_720ae/gic_720ae_ppi_error_recovery.c"
                "${MODULE_SRC}/ras_ffh.c"
                "${MODULE_SRC}/sram_handler.c"
                "${MODULE_SRC}/cper/cper.c"
                "${MODULE_SRC}/cper/cper_arm_processor.c"
                "${MODULE_SRC}/cper/cper_arm_ras_node.c")

# Target 2: cper unit test
set(TEST_SRC cper/cper)
set(TEST_FILE cper)
set(UNIT_TEST_TARGET cper_unit_test)

list(APPEND MOCK_REPLACEMENTS fwk_id)
list(APPEND MOCK_REPLACEMENTS fwk_module)

include(${SCP_ROOT}/unit_test/module_common.cmake)

target_sources(${UNIT_TEST_TARGET}
               PRIVATE "${MODULE_SRC}/cper/cper_arm_processor.c"
                       "${MODULE_SRC}/cper/cper_arm_ras_node.c")

# Target 3: RAS FFH publisher unit test
set(TEST_SRC ras_ffh)
set(TEST_FILE ras_ffh)
set(UNIT_TEST_TARGET ras_ffh_unit_test)

list(APPEND MOCK_REPLACEMENTS fwk_id)
list(APPEND MOCK_REPLACEMENTS fwk_module)

include(${SCP_ROOT}/unit_test/module_common.cmake)

# GICT record bounds and SPI register-bank indexing.
set(TEST_SRC gic_720ae/gic_720ae_context)
set(TEST_FILE gic_720ae_context)
set(UNIT_TEST_TARGET gic_720ae_context_unit_test)

list(APPEND MOCK_REPLACEMENTS fwk_module)
list(APPEND MOCK_REPLACEMENTS fwk_core)
list(APPEND MOCK_REPLACEMENTS fwk_interrupt)

include(${SCP_ROOT}/unit_test/module_common.cmake)

target_compile_definitions(${UNIT_TEST_TARGET} PRIVATE
    "FWK_MODULE_IDX_FMU=1")

# SPI recovery keeps architectural interrupt banks separate from error banks.
set(TEST_SRC gic_720ae/gic_720ae_spi_error_recovery)
set(TEST_FILE gic_720ae_spi_error_recovery)
set(UNIT_TEST_TARGET gic_720ae_spi_error_recovery_unit_test)

list(APPEND MOCK_REPLACEMENTS fwk_module)
list(APPEND MOCK_REPLACEMENTS fwk_core)
list(APPEND MOCK_REPLACEMENTS fwk_interrupt)

include(${SCP_ROOT}/unit_test/module_common.cmake)

target_compile_definitions(${UNIT_TEST_TARGET} PRIVATE
    "FWK_MODULE_IDX_FMU=1")

# R82AE startup ordering and snapshot preservation.
set(TEST_SRC r82ae/r82ae_ras_handler)
set(TEST_FILE r82ae_ras_handler)
set(UNIT_TEST_TARGET r82ae_ras_handler_unit_test)

list(APPEND MOCK_REPLACEMENTS fwk_module)
list(APPEND MOCK_REPLACEMENTS fwk_core)
list(APPEND MOCK_REPLACEMENTS fwk_interrupt)

include(${SCP_ROOT}/unit_test/module_common.cmake)

target_compile_definitions(${UNIT_TEST_TARGET} PRIVATE
    "FWK_MODULE_IDX_FMU=1"
    "APOLLO_FVP_VARIANT_CFG1=0")
