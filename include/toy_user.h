/* SPDX-License-Identifier: MIT */
#ifndef TOY_USER_H
#define TOY_USER_H
#include "toyc_need.h"
/* Small platform-neutral process service; ordinary main/argc/argv programs. */
int toy_run(int argc, char **argv);
/* Shell stream scope. NULL means inherit. End restores the original streams. */
void *toy_stream_begin(const char *input,const char *output,int append);
void toy_stream_end(void *scope);
/* Run up to eight concurrent child shells; return last stage's status. */
int toy_pipeline(int count,char **commands);
int toy_path_get(char *data, int capacity);
int toy_path_set(const char *path);
int toy_bindir(char *data, int capacity);
int toy_chdir(const char *path);
int toy_getcwd(char *data, int capacity);
/* Resolve an ordinary file path; Windows SS mode prevents accidental root escape. */
int toy_resolve_path(const char *path,char *data,int capacity);
int toy_list(const char *path);
int toy_mkdir(const char *path);
int toy_unlink(const char *path);
int toy_rmdir(const char *path);
int toy_rename(const char *source, const char *dest);
#endif
