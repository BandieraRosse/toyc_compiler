/* SPDX-License-Identifier: MIT */
#include "cscript.h"

/* No temporary file: Bash reads its rc script from an inherited pipe. The
 * notification pipe is nonblocking at the writer: a burst must not stall Bash.
 * A dedicated fd keeps notifications separate from terminal input/output. */
static const char *rc_script =
    "if [[ -r ~/.bashrc ]]; then source ~/.bashrc; fi\n"
    "_cscript_first=1\n"
    "_cscript_notify() {\n"
    "  local code=$?\n"
    "  if (( _cscript_first )); then\n"
    "    _cscript_first=0\n"
    "  else\n"
    "    builtin printf '%s\\n' \"$code\" >&9 2>/dev/null || :\n"
    "  fi\n"
    "  return \"$code\"\n"
    "}\n"
    /* Run first to capture the command status before user prompt hooks. */
    "PROMPT_COMMAND=(_cscript_notify \"${PROMPT_COMMAND[@]}\")\n"
    "exec 8<&-\n";

static void close_pair(int *fds)
{
    if (fds[0]>=0) __close(fds[0]);
    if (fds[1]>=0) __close(fds[1]);
}

int cs_shell(struct Context *ctx,struct Value callback,struct Node *at)
{
    int events[2], rc[2], pid, old_group=0, n, result=1;
    int readfd, writefd, flags, rcfd, ready[2];
    char buf[256];
    int code=0, digits=0, latest=-1;
    struct pollfd pollfd;
    struct termios terminal;
    struct Value arg;
    char *argv[6];
    if (ctx->shell_pid) { cs_error(ctx,at,"nested shell sessions are not supported"); return 1; }
    if (__ioctl(0,TCGETS,&terminal)<0) {
        cs_error(ctx,at,"shell requires an interactive terminal"); return 1;
    }
    events[0]=-1; events[1]=-1; rc[0]=-1; rc[1]=-1; ready[0]=-1; ready[1]=-1;
    if (__pipe2(events,O_CLOEXEC)<0 || __pipe2(rc,O_CLOEXEC)<0 || __pipe2(ready,O_CLOEXEC)<0) {
        close_pair(events); close_pair(rc); close_pair(ready);
        cs_error(ctx,at,"cannot create shell pipes"); return 1;
    }
    /* Move inherited sources above 9 before assigning fd 8/9. */
    rcfd=__fcntl(rc[0],1030 /* F_DUPFD_CLOEXEC */,10);
    writefd=__fcntl(events[1],1030,10);
    flags=__fcntl(events[1],F_GETFL,0);
    if (rcfd<0 || writefd<0 || flags<0 || __fcntl(events[1],F_SETFL,flags|O_NONBLOCK)<0 ||
        __write(rc[1],rc_script,strlen(rc_script))!=(long)strlen(rc_script)) {
        if (rcfd>=0) __close(rcfd);
        if (writefd>=0) __close(writefd);
        close_pair(events); close_pair(rc); close_pair(ready);
        cs_error(ctx,at,"cannot prepare Bash startup"); return 1;
    }
    __close(rc[0]); __close(rc[1]);
    __ioctl(0,0x540f /* TIOCGPGRP */,&old_group);
    tlibc_sigaction(SIGINT,(void (*)(int))1);
    tlibc_sigaction(SIGQUIT,(void (*)(int))1);
    tlibc_sigaction(SIGTSTP,(void (*)(int))1);
    tlibc_sigaction(SIGTTOU,(void (*)(int))1);
    pid=__fork();
    if (!pid) {
        __close(ready[1]);
        /* Parent first gives Bash its own foreground process group. */
        while (__read(ready[0],buf,1)==-EINTR) {}
        __close(ready[0]);
        __close(events[0]); __close(events[1]);
        if (__dup2(rcfd,8)<0 || __dup2(writefd,9)<0) __exit_group(126);
        __close(rcfd); __close(writefd);
        tlibc_sigaction(SIGINT,(void (*)(int))0);
        tlibc_sigaction(SIGQUIT,(void (*)(int))0);
        tlibc_sigaction(SIGTSTP,(void (*)(int))0);
        tlibc_sigaction(SIGTTOU,(void (*)(int))0);
        tlibc_sigaction(SIGTERM,(void (*)(int))0);
        argv[0]="/bin/bash"; argv[1]="--noprofile"; argv[2]="--rcfile";
        argv[3]="/proc/self/fd/8"; argv[4]="-i"; argv[5]=NULL;
        __execve(argv[0],argv,global_envp);
        __fprintf(2,"cscript: cannot execute /bin/bash\n"); __exit_group(127);
    }
    __close(ready[0]);
    __close(rcfd); __close(writefd); __close(events[1]);
    readfd=events[0];
    if (pid<0) cs_error(ctx,at,"cannot start Bash");
    else {
        syscall(__NR_setpgid,pid,pid);
        if (__ioctl(0,0x5410 /* TIOCSPGRP */,&pid)<0) {
            cs_error(ctx,at,"cannot give Bash the foreground terminal");
            __kill(pid,SIGKILL);
        }
        if (!ctx->error) __write(ready[1],"x",1);
        ctx->shell_pid=pid; ctx->shell_done=0;
        pollfd.fd=readfd; pollfd.events=POLLIN;
        while (!ctx->error && !cs_interrupted) {
            cs_check_shell(ctx);
            if (ctx->shell_done) break;
            pollfd.revents=0;
            n=__poll(&pollfd,1,100);
            if (n<0 && n!=-EINTR) { cs_error(ctx,at,"shell notification poll failed"); break; }
            if (n<=0) continue;
            if (pollfd.revents & POLLIN) {
                n=__read(readfd,buf,sizeof(buf));
                latest=-1;
                for (int i=0;i<n;i++) {
                    if (buf[i]=='\n') {
                        if (digits) latest=code;
                        code=0; digits=0;
                    } else if (buf[i]>='0' && buf[i]<='9' && digits<3) {
                        code=code*10+buf[i]-'0'; digits++;
                    } else { cs_error(ctx,at,"invalid shell notification"); break; }
                }
                if (latest>=0 && !ctx->error) {
                    /* Coalesce a burst to the latest result, bounding audio lag. */
                    arg=cs_value(V_INT,latest); ctx->steps=0;
                    cs_call(ctx,callback,&arg,1,at);
                }
            } else if (pollfd.revents & (POLLHUP|POLLERR|POLLNVAL)) {
                /* The shell can close fd 9 explicitly; wait without busy polling. */
                tlibc_msleep(50);
            }
        }
        if (!ctx->shell_done) {
            __kill(-pid,SIGKILL);
            ctx->shell_status=cs_wait(pid);
        }
        result=ctx->shell_status;
        ctx->shell_pid=0; ctx->shell_done=0;
    }
    __close(ready[1]); __close(readfd);
    if (old_group>0) __ioctl(0,0x5410,&old_group);
    tlibc_sigaction(SIGINT,cs_signal);
    tlibc_sigaction(SIGQUIT,(void (*)(int))0);
    tlibc_sigaction(SIGTSTP,(void (*)(int))0);
    tlibc_sigaction(SIGTTOU,(void (*)(int))0);
    return result;
}
