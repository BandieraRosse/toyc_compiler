/* SPDX-License-Identifier: MIT */
#include "toy_user.h"
int main(int argc, char **argv)
{
    int status = 0;
    if (argc < 2) { __eprintf("usage: rmdir EMPTY_DIRECTORY...\n"); return 2; }
    for (int i = 1; i < argc; ++i) if (toy_rmdir(argv[i])) { __eprintf("rmdir: failed: %s\n", argv[i]); status = 1; }
    return status;
}
