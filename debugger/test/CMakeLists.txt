# SPDX-License-Identifier: BSD-3-Clause
add_executable(cli_nonblocking_unit_test
    cli_nonblocking_unit_test.c
    ${SCP_ROOT}/debugger/src/cli/cli.c
    ${SCP_ROOT}/debugger/src/cli/cli_fifo.c
    ${SCP_ROOT}/framework/src/fwk_slist.c
    ${SCP_ROOT}/framework/src/fwk_status.c)
target_include_directories(cli_nonblocking_unit_test PRIVATE
    ${SCP_ROOT}/debugger/include ${FWK_INC_ROOT})
target_compile_definitions(cli_nonblocking_unit_test PRIVATE BUILD_HAS_DEBUGGER)
add_test(NAME cli_nonblocking_unit_test COMMAND cli_nonblocking_unit_test)
set_tests_properties(cli_nonblocking_unit_test PROPERTIES TIMEOUT 5)
