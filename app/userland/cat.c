/* SPDX-License-Identifier: MIT */
#include "toyc_need.h"

static int copy_fd(int fd)
{
    char *buffer = tlibc_malloc(4096);
    int status = 0;
    long n;
    if (!buffer) return 1;
    while ((n = __read(fd, buffer, 4096)) > 0) {
        long at = 0;
        while (at < n) {
            long wrote = __write(1, buffer + at, n - at);
            if (wrote <= 0) { status = 1; break; }
            at += wrote;
        }
        if (status) break;
    }
    if (n < 0) status = 1;
    tlibc_free(buffer);
    return status;
}
int main(int argc, char **argv)
{
    int status = 0;
    if (argc == 1) return copy_fd(0);
    for (int i = 1; i < argc; ++i) {
        int fd = __openat(AT_FDCWD, argv[i], O_RDONLY, 0);
        if (fd < 0) { __eprintf("cat: cannot open %s\n", argv[i]); status = 1; continue; }
        if (copy_fd(fd)) status = 1;
        if (__close(fd)) status = 1;
    }
    return status;
}
