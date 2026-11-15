/* SPDX-License-Identifier: MIT */
#include "toy_user.h"
int main(int argc, char **argv)
{
    if (argc > 2) { __eprintf("usage: ls [DIRECTORY]\n"); return 2; }
    if (toy_list(argc == 2 ? argv[1] : ".")) { __eprintf("ls: cannot list directory\n"); return 1; }
    return 0;
}
