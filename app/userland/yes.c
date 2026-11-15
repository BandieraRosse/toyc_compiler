/* SPDX-License-Identifier: MIT */
#include "toyc_need.h"
int main(int argc, char **argv)
{
    const char *text = argc > 1 ? argv[1] : "y";
    int length = strlen(text);
    for (;;) {
        if (__write(1, text, length) != length || __write(1, "\n", 1) != 1) return 1;
    }
}
