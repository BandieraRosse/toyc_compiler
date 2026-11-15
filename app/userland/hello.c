/* SPDX-License-Identifier: MIT */
#include "toyc_need.h"

int main(int argc, char **argv)
{
    __printf("Hello from Toyc!\n");
    for (int i = 1; i < argc; ++i) __printf("argv[%d]=%s\n", i, argv[i]);
    return 0;
}
