/*
 * Arm SCP/MCP Software
 * Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <cli.c>
#include <cli_platform.h>

#include <fwk_assert.h>
#include <fwk_io.h>
#include <fwk_test.h>
#include <fwk_time.h>

#include <string.h>

static char received_input[CLI_CONFIG_COMMAND_BUF_SIZE];
static size_t input_length;
static size_t input_position;
static unsigned int empty_polls;
static unsigned int delayed_newline_polls;
static unsigned int busy_writes;
static bool require_input_first;
static char echoed_output[CLI_CONFIG_COMMAND_BUF_SIZE * 2];
static size_t output_length;

cli_command_st cli_commands[] = { { 0 } };

/* Return pasted characters before allowing the CLI to echo them. */
static int cli_fake_getch(const struct fwk_io_stream *stream, char *character)
{
    if (input_position < input_length) {
        *character = received_input[input_position++];
        return FWK_SUCCESS;
    }

    if (delayed_newline_polls != 0) {
        empty_polls++;
        if (empty_polls == delayed_newline_polls) {
            assert(output_length != 0);
            *character = '\n';
            return FWK_SUCCESS;
        }
    }

    return FWK_PENDING;
}

/* Model a busy transmitter without hiding unread input. */
static int cli_fake_putch(const struct fwk_io_stream *stream, char character)
{
    if (require_input_first)
        assert(input_position == input_length);

    if (busy_writes != 0) {
        busy_writes--;
        return FWK_E_BUSY;
    }

    assert(output_length + 1 < sizeof(echoed_output));
    echoed_output[output_length++] = character;
    echoed_output[output_length] = '\0';
    return FWK_SUCCESS;
}

static const struct fwk_io_adapter cli_fake_adapter = {
    .getch = cli_fake_getch,
    .putch = cli_fake_putch,
};

static struct fwk_io_stream cli_fake_input = {
    .adapter = &cli_fake_adapter,
    .mode = FWK_IO_MODE_READ,
};

static struct fwk_io_stream cli_fake_output = {
    .adapter = &cli_fake_adapter,
    .mode = FWK_IO_MODE_WRITE,
};

/* Reset CLI state and input/output streams before each test. */
static void test_case_setup(void)
{
    memset(received_input, 0, sizeof(received_input));
    memset(echoed_output, 0, sizeof(echoed_output));
    input_length = 0;
    input_position = 0;
    output_length = 0;
    empty_polls = 0;
    delayed_newline_polls = 0;
    busy_writes = 0;
    require_input_first = false;
    automation_mode = 1;
    cli_prompt_size = 2;
    cli_terminal_width = CLI_CONFIG_DEFAULT_TERM_W;
    fwk_io_stdin = &cli_fake_input;
    fwk_io_stdout = &cli_fake_output;
}

/* Receive a long paste before a busy console can print its echo. */
static void test_cli_reads_long_paste_before_echo(void)
{
    char command[CLI_CONFIG_COMMAND_BUF_SIZE] = { 0 };
    char *history[1] = { command };
    uint32_t command_length = 0;
    bool exit = false;
    int32_t status;
    const char *paste =
        "checkpoint abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
        "0123456789AB -x\n";

    memcpy(received_input, paste, strlen(paste) + 1);
    input_length = strlen(paste);
    require_input_first = true;

    status = cli_get_command(
        command, sizeof(command) - 1, &command_length, history, 0, 1, &exit);

    assert(status == FWK_SUCCESS);
    assert(!exit);
    assert(command_length == input_length - 1);
    assert(strncmp(command, paste, command_length) == 0);
    assert(strncmp(echoed_output, paste, command_length) == 0);
}

/* Retry a busy echo during an input pause without dropping characters. */
static void test_cli_retries_busy_echo_during_pause(void)
{
    char command[CLI_CONFIG_COMMAND_BUF_SIZE] = { 0 };
    char *history[1] = { command };
    uint32_t command_length = 0;
    bool exit = false;
    int32_t status;

    memcpy(received_input, "abc", sizeof("abc"));
    input_length = 3;
    delayed_newline_polls = 6;
    busy_writes = 2;

    status = cli_get_command(
        command, sizeof(command) - 1, &command_length, history, 0, 1, &exit);

    assert(status == FWK_SUCCESS);
    assert(command_length == 3);
    assert(strcmp(command, "abc") == 0);
    assert(strcmp(echoed_output, "abc\r\n") == 0);
    assert(busy_writes == 0);
}

/* Flush outstanding echo before erasing a received character. */
static void test_cli_backspace_after_queued_echo(void)
{
    char command[CLI_CONFIG_COMMAND_BUF_SIZE] = { 0 };
    char *history[1] = { command };
    uint32_t command_length = 0;
    bool exit = false;
    int32_t status;

    memcpy(received_input, "ab\bC\n", sizeof("ab\bC\n"));
    input_length = strlen(received_input);

    status = cli_get_command(
        command, sizeof(command) - 1, &command_length, history, 0, 1, &exit);

    assert(status == FWK_SUCCESS);
    assert(command_length == 2);
    assert(strcmp(command, "aC") == 0);
    assert(strcmp(echoed_output, "ab\x1B[D \x1B[DC\r\n") == 0);
}

static fwk_timestamp_t timestamp;

static fwk_timestamp_t read_timestamp(const void *ctx)
{
    return timestamp;
}

struct fwk_time_driver fmw_time_driver(const void **ctx)
{
    return (struct fwk_time_driver){ .timestamp = read_timestamp };
}

static void test_cli_uptime_rolls_over_at_midnight(void)
{
    cli_timestamp_t time;

    timestamp = FWK_H(24) - FWK_NS(1);
    cli_platform_get_time(&time);
    assert(time.days == 0 && time.hours == 23 && time.minutes == 59);
    assert(time.seconds == 59 && time.fraction == 99);

    timestamp = FWK_H(24) + FWK_MS(10);
    cli_platform_get_time(&time);
    assert(time.days == 1 && time.hours == 0 && time.minutes == 0);
    assert(time.seconds == 0 && time.fraction == 1);
}

static const struct fwk_test_case_desc test_case_table[] = {
    FWK_TEST_CASE(test_cli_uptime_rolls_over_at_midnight),
    FWK_TEST_CASE(test_cli_reads_long_paste_before_echo),
    FWK_TEST_CASE(test_cli_retries_busy_echo_during_pause),
    FWK_TEST_CASE(test_cli_backspace_after_queued_echo),
};

struct fwk_test_suite_desc test_suite = {
    .name = "debugger_cli",
    .test_case_setup = test_case_setup,
    .test_case_count = FWK_ARRAY_SIZE(test_case_table),
    .test_case_table = test_case_table,
};
