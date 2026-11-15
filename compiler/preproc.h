/* SPDX-License-Identifier: MIT */
#ifndef TOYC_PREPROC_H
#define TOYC_PREPROC_H
#include "toyc_need.h"
#define MAX_INCLUDE_PATHS 64
/* The standalone preprocessor does not own parser or code-generator state. */
extern int pp_verbose;
int pp_command_macro(const char *definition, int undefine);
void add_include_path(const char *path);
char *preprocess(const char *src, int len, const char *fname, int *out_len);
#endif
