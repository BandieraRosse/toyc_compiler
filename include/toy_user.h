/* SPDX-License-Identifier: MIT */
#ifndef TOY_USER_H
#define TOY_USER_H
#include "toyc_need.h"
/* Small platform-neutral process service; ordinary main/argc/argv programs. */
int toy_run(int argc, char **argv);
int toy_chdir(const char *path);
int toy_getcwd(char *data, int capacity);
int toy_list(const char *path);
int toy_mkdir(const char *path);
int toy_unlink(const char *path);
int toy_rmdir(const char *path);
int toy_rename(const char *source, const char *dest);
#endif
