/* SPDX-License-Identifier: MIT */
#include "toyc_need.h"
int main(int argc, char **argv)
{
    int fd = 0, words = 0, lines = 0, bytes = 0, in_word = 0;
    char *buffer;
    long n;
    if (argc > 2) { __eprintf("usage: wc [FILE]\n"); return 2; }
    if (argc == 2) fd = __openat(AT_FDCWD, argv[1], O_RDONLY, 0);
    if (fd < 0) { __eprintf("wc: cannot open input\n"); return 1; }
    buffer = tlibc_malloc(4096);
    if (!buffer) { if (fd) __close(fd); return 1; }
    while ((n = __read(fd, buffer, 4096)) > 0) {
        if (bytes > 2147483647 - n) { tlibc_free(buffer); if (fd) __close(fd); __eprintf("wc: input too large\n"); return 1; }
        bytes += n;
        for (int i = 0; i < n; ++i) {
            char c = buffer[i];
            int space = c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';
            if (c == '\n') ++lines;
            if (!space && !in_word) ++words;
            in_word = !space;
        }
    }
    tlibc_free(buffer);
    if (fd) __close(fd);
    if (n < 0) return 1;
    __printf("%d %d %d\n", lines, words, bytes);
    return 0;
}
