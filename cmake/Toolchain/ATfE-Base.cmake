#
# Arm SCP/MCP Software
# Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#

set(CMAKE_ASM_COMPILER clang CACHE FILEPATH "Path to the assembler.")
set(CMAKE_C_COMPILER clang CACHE FILEPATH "Path to the C compiler.")
set(CMAKE_CXX_COMPILER clang++ CACHE FILEPATH "Path to the C++ compiler.")

set(CMAKE_AR llvm-ar CACHE FILEPATH "Path to llvm-ar.")
set(CMAKE_RANLIB llvm-ranlib CACHE FILEPATH "Path to llvm-ranlib.")
set(CMAKE_OBJCOPY
    llvm-objcopy
    CACHE FILEPATH "Path to objcopy tool.")
