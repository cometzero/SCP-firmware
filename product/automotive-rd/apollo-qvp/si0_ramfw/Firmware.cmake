#
# Arm SCP/MCP Software
# Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#

set(SCP_FIRMWARE "apollo-qvp-si0-bl2")
set(SCP_FIRMWARE_TARGET "apollo-qvp-si0-bl2")

set(SCP_TOOLCHAIN_INIT "GNU")

set(SCP_GENERATE_FLAT_BINARY_INIT TRUE)

set(SCP_ARCHITECTURE "aarch64")

set(SCP_ENABLE_NOTIFICATIONS_INIT TRUE)

set(SCP_ENABLE_IMAGE_INTEGRITY_VERIFICATION TRUE)

set(SCP_ENABLE_OUTBAND_MSG_SUPPORT TRUE)

set(SCP_ENABLE_AE_EXTENSION TRUE)

set(SCP_ENABLE_SCMI_NOTIFICATIONS TRUE)

set(SCP_ENABLE_SCMI_PFDI_MONITOR_INIT FALSE)

set(SCP_ENABLE_SCMI_PERF_FAST_CHANNELS_INIT FALSE)

# Use the interrupt-driven SCMI mailbox instead of polling fast channels.
option(SCP_ENABLE_SCMI_PERF_FAST_CHANNELS
       "Enable the SCMI-perf Fast channels?" OFF)

# Hardware MHU payload channels do not require SCMI shared-memory polling.
set(SCP_ENABLE_MHU3_FAST_CHANNELS TRUE)

set(SCP_ENABLE_EXCEPTION_SYMTAB TRUE)
set(SCP_EXCEPTION_SYMTAB_MAX_SIZE 131072)

option(SCP_ENABLE_WFI_IDLE "Use interrupt-driven framework idle" ON)

option(SCP_APOLLO_QVP_PMIC "Initialize SI CL0 QVP TPS6594 board PMICs" OFF)
option(SCP_APOLLO_QVP_PMIC_GPIO_TEST "Run QVP-only GPIO HAL diagnostics" OFF)

if(SCP_APOLLO_QVP_PMIC_GPIO_TEST AND NOT SCP_APOLLO_QVP_PMIC)
    message(FATAL_ERROR "PMIC GPIO diagnostics require SCP_APOLLO_QVP_PMIC")
endif()

if (NOT DEFINED SCP_PLATFORM_VARIANT)
    set(SCP_PLATFORM_VARIANT "fvp")
endif()

if (NOT DEFINED SCP_PC_CONFIGURED_CORES_COUNT)
    set(SCP_PC_CONFIGURED_CORES_COUNT 4)
endif()

if (NOT DEFINED SCP_APOLLO_QVP_VARIANT_CFG1)
    set(SCP_APOLLO_QVP_VARIANT_CFG1 0)
endif()

if (NOT DEFINED SCP_PFDI_ONLINE_TIMEOUT_US)
    set(SCP_PFDI_ONLINE_TIMEOUT_US 100000UL)
endif()

if (NOT DEFINED SCP_PFDI_OOR_PERIOD_US)
    set(SCP_PFDI_OOR_PERIOD_US 5000000UL)
endif()

if (NOT DEFINED SCP_PFDI_BOOT_TIMEOUT_US)
    set(SCP_PFDI_BOOT_TIMEOUT_US 50000000UL)
endif()

if (NOT DEFINED SCP_SICL1_PFDI_ONLINE_TIMEOUT_US)
    set(SCP_SICL1_PFDI_ONLINE_TIMEOUT_US 100000UL)
endif()

if (NOT DEFINED SCP_SICL1_PFDI_OOR_PERIOD_US)
    set(SCP_SICL1_PFDI_OOR_PERIOD_US 1000000UL)
endif()

if (NOT DEFINED SCP_SICL1_PFDI_BOOT_TIMEOUT_US)
    set(SCP_SICL1_PFDI_BOOT_TIMEOUT_US 10000000UL)
endif()

if (NOT DEFINED SCP_ENABLE_GIC_POWER_TEST)
    set(SCP_ENABLE_GIC_POWER_TEST FALSE)
endif()

list(PREPEND SCP_MODULE_PATHS
     "${CMAKE_CURRENT_LIST_DIR}/../module/si0_platform"
     "${CMAKE_CURRENT_LIST_DIR}/../module/ros_clock"
     "${CMAKE_CURRENT_LIST_DIR}/../module/cluster_control"
     "${CMAKE_CURRENT_LIST_DIR}/../module/ras_handlers"
     "${CMAKE_CURRENT_LIST_DIR}/../module/einj_tool"
     "${CMAKE_CURRENT_LIST_DIR}/../../module/fmu"
     "${CMAKE_CURRENT_LIST_DIR}/../../module/test_fmu"
     "${CMAKE_CURRENT_LIST_DIR}/../../module/ssu"
     "${CMAKE_CURRENT_LIST_DIR}/../../module/test_ssu"
     "${CMAKE_CURRENT_LIST_DIR}/../../module/sbistc"
     "${CMAKE_CURRENT_LIST_DIR}/../../module/test_sbistc"
     "${CMAKE_CURRENT_LIST_DIR}/../../module/gicx00_multiview"
     "${CMAKE_CURRENT_LIST_DIR}/../module/pfdi_monitor"
     "${CMAKE_CURRENT_LIST_DIR}/../module/scmi_pfdi_monitor"
     "${CMAKE_CURRENT_LIST_DIR}/../module/safety_island_platform"
     "${CMAKE_CURRENT_LIST_DIR}/../module/smcf_platform"
     "${CMAKE_CURRENT_LIST_DIR}/../module/smcf_service"
     "${CMAKE_CURRENT_LIST_DIR}/../module/telemetry_client"
     "${CMAKE_CURRENT_LIST_DIR}/../../module/test_smcf"
     "${CMAKE_CURRENT_LIST_DIR}/../module/clear_memory")

list(APPEND SCP_MODULES
    "armv8r-mpu"
    "pl011"
    "ni-710ae"
    "sid"
    "cmn-cyprus"
    "clear-memory"
    "ppu-v1"
    "gicx00-multiview"
    "gicx00"
)

if(SCP_PLATFORM_VARIANT STREQUAL "fvp")
list(APPEND SCP_MODULES
    "system-pll"
)
endif()

list(APPEND SCP_MODULES
    "ros-clock"
    "clock"
    "gtimer"
    "timer"
    "system-info"
    "pcid"
    "mhu3"
    "transport"
    "system-power"
    "power-domain"
    "fmu"
    "sbistc"
    "apcontext"
    "scmi"
    "sds"
    "scmi-power-domain"
    "scmi-system-power"
    "ssu"
    "cluster-control"
    "si0-platform"
    "ras-handlers"
    "safety-island-platform"
    "dvfs"
    "scmi-perf"
    "scmi-perf-qos-domain"
    "mock-psu"
    "psu"
    "telemetry"
    "scmi-telemetry"
)

if(SCP_ENABLE_SCMI_PERF_FAST_CHANNELS)
    list(APPEND SCP_MODULES "fch-polled")
endif()

if(SCP_APOLLO_QVP_PMIC)
    # Defer SYS0 power-on until start, after timer and PMIC probe succeed.
    list(REMOVE_ITEM SCP_MODULES "ppu-v1")
    list(FIND SCP_MODULES "timer" pmic_timer_index)
    math(EXPR pmic_index "${pmic_timer_index} + 1")
    list(INSERT SCP_MODULES ${pmic_index}
        "dw-apb-i2c" "i2c" "tps6594" "gpio" "pmic" "ppu-v1")
    if(SCP_APOLLO_QVP_PMIC_GPIO_TEST)
        list(APPEND SCP_MODULE_PATHS
            "${CMAKE_CURRENT_LIST_DIR}/../../../../module/tps6594/test/runtime")
        math(EXPR pmic_test_index "${pmic_index} + 5")
        list(INSERT SCP_MODULES ${pmic_test_index} "test-tps6594")
    endif()
endif()

if(SCP_PLATFORM_VARIANT STREQUAL "fvp")
list(APPEND SCP_MODULES
    "smcf"
    "amu-smcf-drv"
    "sensor-smcf-drv"
    "sensor"
    "smcf-platform"
    "smcf-service"
    "telemetry-client"
)
endif()

# Required by the `test-fmu` module
set(PLATFORM_FMU_PARAMETERS_INCLUDE_DIR "${CMAKE_CURRENT_LIST_DIR}/include" CACHE PATH "Include path of platform-specific header file with FMU test parameters")

if(SCP_ENABLE_DEBUGGER)
    list(APPEND SCP_MODULE_PATHS
        "${CMAKE_CURRENT_LIST_DIR}/../module/test_mhu_fce")
    list(APPEND SCP_MODULES "debugger-cli"
        "einj-tool"
        "integration-test"
        "test-fmu"
        "test-ssu"
        "test-sbistc"
        "test-mhu-fce")
    if(SCP_PLATFORM_VARIANT STREQUAL "fvp")
        list(APPEND SCP_MODULES
            "test-smcf")
    endif()
    if(SCP_ENABLE_GIC_POWER_TEST)
        list(APPEND SCP_MODULE_PATHS
            "${CMAKE_CURRENT_LIST_DIR}/../../module/test_gic_power")
        list(APPEND SCP_MODULES "test-gic-power")
    endif()
elseif(SCP_ENABLE_GIC_POWER_TEST)
    message(FATAL_ERROR
        "SCP_ENABLE_GIC_POWER_TEST requires SCP_ENABLE_DEBUGGER")
endif()

if(SCP_ENABLE_SCMI_PFDI_MONITOR)
    list(APPEND SCP_MODULES
        "pfdi-monitor"
        "scmi-pfdi-monitor")
endif()

option(SCP_APOLLO_QVP_VMCU_SAFETY "Report SI CL0 PFDI status to vMCU" OFF)
if(SCP_APOLLO_QVP_VMCU_SAFETY)
    if(NOT SCP_APOLLO_QVP_PMIC)
        message(FATAL_ERROR "vMCU control requires the SI-owned PMIC HAL")
    endif()
    if(NOT SCP_ENABLE_SCMI_PFDI_MONITOR)
        message(FATAL_ERROR "vMCU safety reporting requires PFDI monitoring")
    endif()
    list(APPEND SCP_MODULE_PATHS "${CMAKE_CURRENT_LIST_DIR}/../module/vmcu_safety")
    list(APPEND SCP_MODULES "vmcu-safety")
endif()
