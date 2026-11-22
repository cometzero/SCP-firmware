/* SPDX-License-Identifier: BSD-3-Clause */
#include <cli.h>
#include <fwk_io.h>
#include <fwk_mm.h>
#include <fwk_status.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>

struct fwk_io_stream *fwk_io_stdin;
struct fwk_io_stream *fwk_io_stdout;
static const char *input = "";
static unsigned int reads;
static unsigned int commands;
static char argument[64];

int fwk_io_getch(const struct fwk_io_stream *stream, char *ch)
{
    reads++;
    if (*input == 0)
        return FWK_PENDING;
    *ch = *input++;
    return FWK_SUCCESS;
}

int fwk_io_putch(const struct fwk_io_stream *stream, char ch)
{
    return FWK_SUCCESS;
}

void *fwk_mm_calloc(size_t count, size_t size)
{
    return calloc(count, size);
}

static int32_t command(int32_t argc, char **argv)
{
    assert(argc == 2);
    assert(strlen(argv[1]) < sizeof(argument));
    strcpy(argument, argv[1]);
    commands++;
    return FWK_SUCCESS;
}

cli_command_st cli_commands[] = {
    { .command = "test", .handler = command }, { 0 },
};

static void poll(const char *text)
{
    input = text;
    reads = 0;
    assert(cli_poll() == FWK_SUCCESS);
    assert(reads <= 32);
}

int main(void)
{
    assert(cli_init() == FWK_SUCCESS);
    assert(cli_begin() == FWK_SUCCESS);
    /* Empty input and incomplete commands return, preserving line state. */
    for (unsigned int i = 0; i < 100; i++)
        poll("");
    poll("te");
    poll("st part");
    poll("ial\n");
    assert(commands == 1 && strcmp(argument, "partial") == 0);
    /* History and escape sequences also span independent poll callbacks. */
    poll("\x1b");
    poll("[");
    poll("A\n");
    assert(commands == 2 && strcmp(argument, "partial") == 0);
    poll("test ab\bcd\n");
    assert(commands == 3 && strcmp(argument, "acd") == 0);
    /* An input stream cannot monopolize the event queue. */
    poll("test abcdefghijklmnopqrstuvwxyz0123456789\n");
    assert(*input != 0);
    assert(cli_poll() == FWK_SUCCESS);
    assert(commands == 4);
    /* Debug-output mode must yield too. */
    poll("\x03");
    for (unsigned int i = 0; i < 100; i++)
        poll("");
    poll("\x03");
    poll("\x04");
    assert(!is_cli_running());
    assert(cli_begin() == FWK_SUCCESS);
    poll("test again\n");
    assert(commands == 5);
    poll("\x04");
    return 0;
}
