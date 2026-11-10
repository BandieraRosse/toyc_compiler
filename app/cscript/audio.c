/* SPDX-License-Identifier: MIT */
#include "cscript.h"

int cs_wait(int pid)
{
    int status=0, result;
    do { result=__waitpid(pid,&status,0); } while (result==-EINTR);
    if (result<0) return 1;
    if (status & 127) return 128+(status & 127);
    return (status>>8)&255;
}

void cs_check_shell(struct Context *ctx)
{
    int status, result;
    if (!ctx->shell_pid || ctx->shell_done) return;
    result=__waitpid(ctx->shell_pid,&status,1 /* WNOHANG */);
    if (result==ctx->shell_pid) {
        ctx->shell_done=1;
        ctx->shell_status=(status&127)?128+(status&127):(status>>8)&255;
    }
}

int cs_play(struct Context *ctx,const char *path)
{
    char absolute[CS_PATH];
    int pid, status=0, result, nullfd;
    char *argv[3];
    if (!cs_path(absolute,ctx->directory,path)) {
        __fprintf(2,"cscript: audio path too long\n"); return 0;
    }
    pid=__fork();
    if (pid<0) { __fprintf(2,"cscript: cannot start player\n"); return 0; }
    if (!pid) {
        syscall(__NR_setpgid,0,0);
        tlibc_sigaction(SIGINT,(void (*)(int))0);
        tlibc_sigaction(SIGTERM,(void (*)(int))0);
        nullfd=__openat(AT_FDCWD,"/dev/null",O_RDONLY,0);
        if (nullfd>=0) { __dup2(nullfd,0); if (nullfd) __close(nullfd); }
        /* Background playback must not print over Bash's active prompt. */
        if (ctx->shell_pid) {
            nullfd=__openat(AT_FDCWD,"/dev/null",O_WRONLY,0);
            if (nullfd<0 || __dup2(nullfd,1)<0) __exit_group(126);
            if (nullfd!=1) __close(nullfd);
        }
        argv[0]=ctx->player; argv[1]=absolute; argv[2]=NULL;
        __execve(ctx->player,argv,global_envp);
        __fprintf(2,"cscript: cannot execute player: %s\n",ctx->player);
        __exit_group(127);
    }
    syscall(__NR_setpgid,pid,pid);
    for (;;) {
        result=__waitpid(pid,&status,1);
        if (result==pid) break;
        if (result<0 && result!=-EINTR) {
            __kill(-pid,SIGKILL); cs_wait(pid); return 0;
        }
        cs_check_shell(ctx);
        if (cs_interrupted || (ctx->shell_pid && ctx->shell_done)) {
            __kill(-pid,SIGKILL); cs_wait(pid); return 0;
        }
        tlibc_msleep(20);
    }
    if (status) __fprintf(2,"cscript: playback failed: %s (wait status %d)\n",absolute,status);
    return status==0;
}
