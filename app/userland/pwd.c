/* SPDX-License-Identifier: MIT */
#include "toy_user.h"
int main(int argc, char **argv)
{
    char *path = tlibc_malloc(131072);
    int status = 1;
    (void)argv;
    if (argc != 1) { __eprintf("usage: pwd\n"); tlibc_free(path); return 2; }
    if (path && !toy_getcwd(path, 131072)) { __printf("%s\n", path); status = 0; }
    else __eprintf("pwd: cannot read directory\n");
    tlibc_free(path); return status;
}
