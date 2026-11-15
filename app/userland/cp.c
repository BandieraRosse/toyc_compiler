/* SPDX-License-Identifier: MIT */
#include "toyc_need.h"
int main(int argc, char **argv)
{
    int source, dest, status = 0;
    char *buffer;
    long n;
    if (argc != 3) { __eprintf("usage: cp SOURCE NEW_FILE (no overwrite)\n"); return 2; }
    source = __openat(AT_FDCWD, argv[1], O_RDONLY, 0);
    if (source < 0) { __eprintf("cp: cannot read source\n"); return 1; }
    buffer = tlibc_malloc(4096);
    if (!buffer) { __close(source); return 1; }
    dest = __openat(AT_FDCWD, argv[2], O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (dest < 0) { __eprintf("cp: destination exists or cannot be created\n"); tlibc_free(buffer); __close(source); return 1; }
    while ((n = __read(source, buffer, 4096)) > 0) {
        long at = 0;
        while (at < n) {
            long wrote = __write(dest, buffer + at, n - at);
            if (wrote <= 0) { status = 1; break; }
            at += wrote;
        }
        if (status) break;
    }
    if (n < 0) status = 1;
    if (__close(source)) status = 1;
    if (__close(dest)) status = 1;
    tlibc_free(buffer);
    if (status) __eprintf("cp: copy incomplete\n");
    return status;
}
