/* SPDX-License-Identifier: MIT */
#include "toy_user.h"
int main(int argc, char **argv)
{
    if (argc != 3) { __eprintf("usage: mv SOURCE NEW_PATH (no overwrite)\n"); return 2; }
    if (toy_rename(argv[1], argv[2])) { __eprintf("mv: rename failed; existing targets are preserved\n"); return 1; }
    return 0;
}
