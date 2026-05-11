#
# Arm SCP/MCP Software
# Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#

include("${CMAKE_CURRENT_LIST_DIR}/ATfE-Base.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/Generic-Baremetal.cmake")

foreach(language IN ITEMS ASM C CXX)
    string(APPEND CMAKE_${language}_FLAGS_INIT
            "--config=llvmlibc.cfg ")

    if(CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64")
        string(APPEND CMAKE_${language}_FLAGS_INIT
               "-mstrict-align -fno-builtin -fno-omit-frame-pointer -DAARCH64 -D__ASSEMBLY__ ")

        string(APPEND CMAKE_${language}_FLAGS_INIT
            "-mcpu=${SCP_AARCH64_PROCESSOR_TARGET} ")
    else()
        string(APPEND CMAKE_${language}_FLAGS_INIT
               "-mcpu=${CMAKE_SYSTEM_PROCESSOR} ")

        string(APPEND CMAKE_${language}_FLAGS_INIT "-mthumb  ")
        string(APPEND CMAKE_${language}_FLAGS_INIT "-mfloat-abi=soft ")
    endif()

    string(APPEND CMAKE_${language}_FLAGS_INIT
           "--target=${CMAKE_${language}_COMPILER_TARGET} ")

    string(APPEND CMAKE_${language}_FLAGS_INIT "-ffunction-sections ")
    string(APPEND CMAKE_${language}_FLAGS_INIT "-fdata-sections ")
    string(APPEND CMAKE_${language}_FLAGS_INIT "-fshort-enums ")
    string(APPEND CMAKE_${language}_FLAGS_INIT "-Wall -Werror -Wextra ")
    string(APPEND CMAKE_${language}_FLAGS_INIT
           "-Wno-error=deprecated-declarations ")
    string(APPEND CMAKE_${language}_FLAGS_INIT "-Wno-unused-parameter ")
    string(APPEND CMAKE_${language}_FLAGS_INIT
           "-Wno-missing-field-initializers ")
    string(APPEND CMAKE_${language}_FLAGS_INIT "-ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=${CMAKE_SOURCE_DIR} ")
    string(APPEND CMAKE_${language}_FLAGS_DEBUG_INIT "-Og")
endforeach()

string(APPEND CMAKE_EXE_LINKER_FLAGS_INIT "--config=llvmlibc.cfg ")
string(APPEND CMAKE_EXE_LINKER_FLAGS_INIT
       "--target=${CMAKE_C_COMPILER_TARGET} -fuse-ld=lld -nostartfiles ")
if(CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64")
    string(APPEND CMAKE_EXE_LINKER_FLAGS_INIT "-mcpu=${SCP_AARCH64_PROCESSOR_TARGET} ")
endif()
string(APPEND CMAKE_EXE_LINKER_FLAGS_INIT "-Wl,--gc-sections ")
