/* SPDX-License-Identifier: MIT */
#ifndef CSCRIPT_H
#define CSCRIPT_H
#include "tlibc_everything.h"
#include "syscall.h"
#include "syscall_num.h"

#define CS_LIMIT 256
#define CS_ARGS 16
#define CS_PATH 4096
#define CS_DEPTH 64

enum { T_END=256, T_NAME, T_INT, T_STRING, T_EQ, T_NE, T_LE, T_GE,
       T_LET, T_IF, T_ELSE, T_WHILE, T_FN, T_RETURN, T_TRUE, T_FALSE, T_NULL };
enum { N_INT, N_STRING, N_BOOL, N_NULL, N_NAME, N_CALL, N_BINARY, N_UNARY,
       N_BLOCK, N_LET, N_ASSIGN, N_IF, N_WHILE, N_FN, N_RETURN, N_EXPR };
enum { V_NULL, V_INT, V_BOOL, V_STRING, V_FN, V_BUILTIN };
struct Node;
struct Node {
    int kind, line, col, op, count;
    long number;
    char *text;
    struct Node *a, *b, *c, *next;
    struct Node *args[CS_ARGS];
};
struct Value;
struct Value { int type; long number; char *text; struct Node *fn; };
struct Binding;
struct Binding { char *name; struct Value value; };
struct Env;
struct Env { struct Env *parent; int count; struct Binding vars[CS_LIMIT]; };
struct Context;
struct Context {
    char *file, *source;
    char directory[CS_PATH], player[CS_PATH];
    int error, depth, eval_depth, returning, allocation_count;
    long steps;
    struct Value returned;
    struct Env globals;
    int shell_pid, shell_done, shell_status;
    void *allocations;
};
void *cs_alloc(struct Context *ctx, size_t size);
char *cs_copy(struct Context *ctx, const char *s, int length);
void cs_error(struct Context *ctx, struct Node *node, const char *message);
struct Node *cs_parse(struct Context *ctx);
struct Value cs_eval(struct Context *ctx, struct Env *env, struct Node *node);
struct Value cs_call(struct Context *ctx, struct Value fn, struct Value *args, int count, struct Node *at);
struct Value cs_value(int type, long number);
void cs_install(struct Context *ctx);
int cs_play(struct Context *ctx, const char *path);
int cs_shell(struct Context *ctx, struct Value callback, struct Node *at);
void cs_check_shell(struct Context *ctx);
int cs_wait(int pid);
int cs_path(char *out, const char *base, const char *path);
extern volatile int cs_interrupted;
void cs_signal(int sig);
#endif
