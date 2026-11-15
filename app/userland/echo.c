/* SPDX-License-Identifier: MIT */
#include "toyc_need.h"

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; ++i) {
        if (i > 1 && __write(1, " ", 1) != 1) return 1;
        int n = strlen(argv[i]);
        if (__write(1, argv[i], n) != n) return 1;
    }
    return __write(1, "\n", 1) == 1 ? 0 : 1;
}
