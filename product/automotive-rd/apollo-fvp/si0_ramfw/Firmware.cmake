#
# Arm SCP/MCP Software
# Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#

set(SCP_FIRMWARE "apollo-fvp-si0-bl2")
set(SCP_FIRMWARE_TARGET "apollo-fvp-si0-bl2")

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

set(SCP_ENABLE_SCMI_PERF_FAST_CHANNELS TRUE)

set(SCP_ENABLE_EXCEPTION_SYMTAB TRUE)
set(SCP_EXCEPTION_SYMTAB_MAX_SIZE 131072)

# Destructive, opt-in AP suspend experiments. Production defaults stay disabled.
option(SCP_APOLLO_FVP_ISOLATE_CL1 "Keep CL1 at its initial powered-off state" OFF)
option(APOLLO_FVP_AP_SRAM_RETAINED
    "AP secure/nonsecure SRAM content is retained across SYS0 OFF" ON)
option(APOLLO_FVP_SUSPEND_KEEP_SYSTOP_ON
    "Keep SYS0 powered during experimental AP core/cluster suspend" ON)
set(APOLLO_FVP_TEST_SUSPEND_WAKE_US "0" CACHE STRING
    "Experimental AP domain-off wake alarm delay in microseconds (0 disables)")
if(NOT APOLLO_FVP_TEST_SUSPEND_WAKE_US MATCHES "^[0-9]+$")
    message(FATAL_ERROR "APOLLO_FVP_TEST_SUSPEND_WAKE_US must be an unsigned integer")
endif()
if(APOLLO_FVP_TEST_SUSPEND_WAKE_US GREATER 60000000)
    message(FATAL_ERROR "Experimental suspend wake delay must not exceed 60 seconds")
endif()
if(APOLLO_FVP_TEST_SUSPEND_WAKE_US GREATER 0 AND NOT SCP_APOLLO_FVP_ISOLATE_CL1)
    message(FATAL_ERROR "Experimental AP suspend requires CL1 isolation")
endif()

if (NOT DEFINED SCP_PLATFORM_VARIANT)
    set(SCP_PLATFORM_VARIANT "fvp")
endif()

if (NOT DEFINED SCP_PC_CONFIGURED_CORES_COUNT)
    set(SCP_PC_CONFIGURED_CORES_COUNT 4)
endif()

if (NOT DEFINED SCP_APOLLO_FVP_VARIANT_CFG1)
    set(SCP_APOLLO_FVP_VARIANT_CFG1 0)
endif()

if (NOT DEFINED SCP_PFDI_ONLINE_TIMEOUT_US)
    set(SCP_PFDI_ONLINE_TIMEOUT_US 100000UL)
endif()

if (NOT DEFINED SCP_SICL1_PFDI_ONLINE_TIMEOUT_US)
    set(SCP_SICL1_PFDI_ONLINE_TIMEOUT_US 100000UL)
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
    "fch-polled"
)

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
    list(APPEND SCP_MODULES "debugger-cli"
        "einj-tool"
        "integration-test"
        "test-fmu"
        "test-ssu"
        "test-sbistc")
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
