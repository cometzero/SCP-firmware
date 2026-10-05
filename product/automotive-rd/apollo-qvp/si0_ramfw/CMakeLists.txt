#
# Arm SCP/MCP Software
# Copyright (c) 2025-2026, Arm Limited and Contributors. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#

add_executable(apollo-qvp-si0-bl2)

if(SCP_APOLLO_QVP_PMIC)
    target_sources(apollo-qvp-si0-bl2 PRIVATE
        config_tps6594.c config_gpio.c config_pmic.c config_i2c.c config_dw_apb_i2c.c)
    target_compile_definitions(apollo-qvp-si0-bl2 PRIVATE SCP_APOLLO_QVP_PMIC)
endif()

target_include_directories(apollo-qvp-si0-bl2 PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/include")

target_sources(apollo-qvp-si0-bl2 PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/config_armv8r_mpu.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_cluster_control.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_cmn_cyprus.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_fmu.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_gicx00_multiview.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_gicx00.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_mhu3.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_si0_platform.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_sid.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_system_info.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_pl011.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_power_domain.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_ppu_v1.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_transport.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_system_pll.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_clock.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_ros_clock.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_gtimer.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_timer.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_sds.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_apcontext.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_scmi.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_telemetry.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_scmi_telemetry.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_scmi_power_domain.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_scmi_system_power.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_system_power.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_ni_710ae.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_ras_handlers.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_ssu.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_sbistc.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_safety_island_platform.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_dvfs.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_psu.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_scmi_perf.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_scmi_perf_qos_domain.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_mock_psu.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_clear_memory.c")

if(SCP_PLATFORM_VARIANT STREQUAL "fvp")
target_include_directories(apollo-qvp-si0-bl2 PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../module/telemetry_client/src")

target_sources(apollo-qvp-si0-bl2 PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/config_smcf.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_amu_smcf_drv.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_sensor_smcf_drv.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_sensor.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_smcf_service.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/config_telemetry_client.c")
endif()

if(SCP_PLATFORM_VARIANT STREQUAL "rtl")
    target_sources(apollo-qvp-si0-bl2 PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/fmu_rtl_policy.c")
endif()

if(SCP_ENABLE_SCMI_PERF_FAST_CHANNELS)
    target_sources(apollo-qvp-si0-bl2 PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/config_fch_polled.c"
)
endif()

if(SCP_ENABLE_DEBUGGER)
    target_compile_definitions(apollo-qvp-si0-bl2 PRIVATE BUILD_HAS_DEBUGGER)
    target_sources(apollo-qvp-si0-bl2 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/config_debugger_cli.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/config_integration_test.c")
endif()

target_compile_definitions(apollo-qvp-si0-bl2 PUBLIC
        -DPC_CONFIGURED_CORES_COUNT=${SCP_PC_CONFIGURED_CORES_COUNT})

target_compile_definitions(apollo-qvp-si0-bl2 PUBLIC
    -DAPOLLO_QVP_VARIANT_CFG1=${SCP_APOLLO_QVP_VARIANT_CFG1})

if(SCP_ENABLE_SCMI_PFDI_MONITOR)
    target_compile_definitions(apollo-qvp-si0-bl2 PUBLIC
        -DOOR_PFDI_PERIOD_US=${SCP_PFDI_OOR_PERIOD_US}
        -DPFDI_BOOT_TIMEOUT_US=${SCP_PFDI_BOOT_TIMEOUT_US}
        -DPFDI_ONLINE_TIMEOUT_US=${SCP_PFDI_ONLINE_TIMEOUT_US}
        -DSICL1_OOR_PFDI_PERIOD_US=${SCP_SICL1_PFDI_OOR_PERIOD_US}
        -DSICL1_BOOT_TIMEOUT_US=${SCP_SICL1_PFDI_BOOT_TIMEOUT_US}
        -DSICL1_PFDI_ONLINE_TIMEOUT_US=${SCP_SICL1_PFDI_ONLINE_TIMEOUT_US})
    target_sources(apollo-qvp-si0-bl2 PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/config_scmi_pfdi_monitor.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/config_pfdi_monitor.c"
        )
endif()

include(${CMAKE_CURRENT_LIST_DIR}/../apollo_qvp_variant.cmake)
apollo_qvp_apply_platform_variant(apollo-qvp-si0-bl2)

if(SCP_APOLLO_QVP_VMCU_SAFETY)
    target_sources(apollo-qvp-si0-bl2 PRIVATE config_vmcu_safety.c)
    target_compile_definitions(apollo-qvp-si0-bl2 PUBLIC SCP_APOLLO_QVP_VMCU_SAFETY)
endif()
