/* SPDX-License-Identifier: MIT
 * Single translation unit for the repository's app build rules. Components
 * retain separate files; they are excluded from standalone app discovery. */
#include "cscript/main.c"
#include "cscript/parse.c"
#include "cscript/eval.c"
#include "cscript/audio.c"
#include "cscript/shell.c"
