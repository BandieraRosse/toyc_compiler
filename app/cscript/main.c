/* SPDX-License-Identifier: MIT */
#include "cscript.h"

struct Allocation { struct Allocation *next; };
volatile int cs_interrupted;
void cs_signal(int sig) { cs_interrupted=sig; }

void *cs_alloc(struct Context *ctx, size_t size)
{
    if (++ctx->allocation_count>16384) {
        __fprintf(2,"cscript: script allocation limit exceeded\n"); __exit_group(1);
    }
    struct Allocation *p = tlibc_malloc(sizeof(struct Allocation) + size);
    if (!p) { __fprintf(2, "cscript: out of memory\n"); __exit_group(1); }
    p->next = ctx->allocations;
    ctx->allocations = p;
    __memset(p + 1, 0, size);
    return p + 1;
}

char *cs_copy(struct Context *ctx, const char *s, int length)
{
    char *p = cs_alloc(ctx, length + 1);
    memcpy(p, s, length);
    return p;
}

void cs_error(struct Context *ctx, struct Node *node, const char *message)
{
    if (!ctx->error)
        __fprintf(2, "%s:%d:%d: %s\n", ctx->file,
                  node ? node->line : 1, node ? node->col : 1, message);
    ctx->error = 1;
}

int cs_path(char *out, const char *base, const char *path)
{
    int n = snprintf(out, CS_PATH, "%s%s%s", path[0]=='/' ? "" : base,
                     path[0]=='/' ? "" : "/", path);
    return n >= 0 && n < CS_PATH;
}

int main(int argc, char **argv)
{
    struct Context *ctx;
    struct Node *program;
    char cwd[CS_PATH], absolute[CS_PATH], *slash, *override;
    int fd, used = 0, n, result;
    struct Allocation *p, *next;
    if (argc != 2) {
        __fprintf(2, "Usage: cscript script.cs\n");
        return 1;
    }
    ctx = tlibc_malloc(sizeof(struct Context));
    if (!ctx) return 1;
    __memset(ctx, 0, sizeof(struct Context));
    tlibc_sigaction(SIGINT,cs_signal);
    tlibc_sigaction(SIGTERM,cs_signal);
    ctx->file = argv[1];
    if ((long)__getcwd(cwd, sizeof(cwd))<=0 || !cs_path(absolute, cwd, argv[1])) {
        cs_error(ctx, NULL, "script path too long or cwd unavailable");
        tlibc_free(ctx); return 1;
    }
    strcpy(ctx->directory, absolute);
    slash = strrchr(ctx->directory, '/');
    if (slash) *slash = 0;
    override = get_env_var(global_envp, "CSCRIPT_PLAYER");
    if (override && override[0]) {
        if (!cs_path(ctx->player, cwd, override)) cs_error(ctx,NULL,"player path too long");
    } else {
        n = __readlinkat(AT_FDCWD, "/proc/self/exe", absolute, sizeof(absolute)-1);
        if (n <= 0 || n >= CS_PATH-1) cs_error(ctx,NULL,"cannot resolve executable path");
        else {
            absolute[n] = 0;
            slash = strrchr(absolute, '/');
            if (slash) *slash = 0;
            if (!cs_path(ctx->player, absolute, "mp3_player")) cs_error(ctx,NULL,"player path too long");
        }
    }
    fd = __openat(AT_FDCWD, argv[1], O_RDONLY, 0);
    if (fd < 0 || ctx->error) {
        cs_error(ctx, NULL, "cannot open script or resolve player path");
        if (fd >= 0) __close(fd);
        tlibc_free(ctx); return 1;
    }
    ctx->source = cs_alloc(ctx, 1024*1024+1);
    while (used < 1024*1024) {
        n = __read(fd, ctx->source+used, 1024*1024-used);
        if (n == -EINTR) continue;
        if (n < 0) { cs_error(ctx, NULL, "script read failed"); break; }
        if (!n) break;
        used += n;
    }
    if (used == 1024*1024) cs_error(ctx, NULL, "script exceeds size limit");
    __close(fd);
    for (int i=0;i<used;i++)
        if (!ctx->source[i]) { cs_error(ctx, NULL, "NUL byte in script"); break; }
    program = ctx->error ? NULL : cs_parse(ctx);
    cs_install(ctx);
    if (!ctx->error) {
        struct Node *n=program->a;
        while (n && !ctx->error) { cs_eval(ctx, &ctx->globals, n); n=n->next; }
    }
    result = cs_interrupted ? 128+cs_interrupted : (ctx->error ? 1 : 0);
    p = ctx->allocations;
    while (p) { next = p->next; tlibc_free(p); p = next; }
    tlibc_free(ctx);
    return result;
}
