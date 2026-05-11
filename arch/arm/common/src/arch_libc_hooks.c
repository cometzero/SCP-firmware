/*
 * Arm SCP/MCP Software
 * Copyright (c) 2024-2026, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if defined(__LLVM_LIBC__)

#    ifndef ENOSYS
#        define ENOSYS 9942
#    endif

typedef __PTRDIFF_TYPE__ scp_llvmlibc_ssize_t;

struct __llvm_libc_stdio_cookie {
    int unused;
};

struct __llvm_libc_stdio_cookie __llvm_libc_stdin_cookie;
struct __llvm_libc_stdio_cookie __llvm_libc_stdout_cookie;
struct __llvm_libc_stdio_cookie __llvm_libc_stderr_cookie;

scp_llvmlibc_ssize_t __llvm_libc_stdio_read(
    void *cookie,
    char *buf,
    size_t size)
{
    (void)cookie;
    (void)buf;
    (void)size;

    *__llvm_libc_errno() = ENOSYS;
    return -1;
}

scp_llvmlibc_ssize_t __llvm_libc_stdio_write(
    void *cookie,
    const char *buf,
    size_t size)
{
    (void)cookie;
    (void)buf;

    return (scp_llvmlibc_ssize_t)size;
}

#else

#    include <malloc.h>
#    include <sys/stat.h>

extern int errno;

int _kill(int i, int j)
{
    errno = ENOSYS;
    return 0;
}

int _read(int fd, void *buf, int nbytes)
{
    errno = ENOSYS;
    return 0;
}

int _lseek(int file, int ptr, int dir)
{
    errno = ENOSYS;
    return 0;
}

int _close(int fd)
{
    errno = ENOSYS;
    return -1;
}

int _write(int fd, const void *buf, int nbytes)
{
    errno = ENOSYS;
    return 0;
}

int _getpid(void)
{
    errno = ENOSYS;
    return 0;
}

int _isatty(int file)
{
    errno = ENOSYS;
    return 0;
}

int _fstat(int file, struct stat *st)
{
    errno = ENOSYS;
    return 0;
}

#endif

void _exit(int rc)
{
    while (true) {
        __asm volatile("wfe");
    }
}
