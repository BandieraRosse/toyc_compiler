/* SPDX-License-Identifier: MIT */
#include "toy_user.h"

static int parse_command(char *line, char *storage, char *path, int *leave, int previous)
{
    char *argv[33];
    int argc = 0, read = 0, write = 0;
    while (line[read]) {
        int quote = 0;
        while (line[read] == ' ' || line[read] == '\t' || line[read] == '\r') ++read;
        if (!line[read] || line[read] == '#') break;
        if (argc == 32) { __eprintf("sh: too many arguments\n"); return 2; }
        argv[argc++] = storage + write;
        while (line[read]) {
            char c = line[read++];
            if (!quote && (c == ' ' || c == '\t' || c == '\r')) break;
            if (c == quote) { quote = 0; continue; }
            if (!quote && (c == '\'' || c == '"')) { quote = c; continue; }
            if (c == '$' && quote != '\'') {
                int consumed = 0;
                if (line[read] == 'P' && line[read + 1] == 'A' && line[read + 2] == 'T' && line[read + 3] == 'H' &&
                    !((line[read + 4] >= 'a' && line[read + 4] <= 'z') || (line[read + 4] >= 'A' && line[read + 4] <= 'Z') ||
                      (line[read + 4] >= '0' && line[read + 4] <= '9') || line[read + 4] == '_')) consumed = 4;
                else if (line[read] == '{' && line[read + 1] == 'P' && line[read + 2] == 'A' && line[read + 3] == 'T' && line[read + 4] == 'H' && line[read + 5] == '}') consumed = 6;
                if (!consumed) { __eprintf("sh: only $PATH expansion is supported\n"); return 2; }
                read += consumed;
                for (int i = 0; path[i]; ++i) { if (write >= 32700) return 2; storage[write++] = path[i]; }
                continue;
            }
            if (c == '\\' && quote != '\'') {
                if (!line[read]) { __eprintf("sh: unfinished escape\n"); return 2; }
                c = line[read++];
            } else if (!quote && (c == '|' || c == '&' || c == ';' || c == '<' || c == '>')) {
                __eprintf("sh: operator not implemented\n"); return 2;
            }
            if (write >= 32700) return 2;
            storage[write++] = c;
        }
        if (quote) { __eprintf("sh: unclosed quote\n"); return 2; }
        storage[write++] = 0;
    }
    argv[argc] = 0;
    if (!argc) return previous;
    {
        const char *assignment = argv[0];
        if (!strcmp(argv[0], "export")) {
            if (argc != 2) { __eprintf("usage: export PATH=DIR:DIR\n"); return 2; }
            assignment = argv[1];
        }
        if (assignment[0] == 'P' && assignment[1] == 'A' && assignment[2] == 'T' && assignment[3] == 'H' && assignment[4] == '=') {
            if ((strcmp(argv[0], "export") && argc != 1) || strlen(assignment + 5) >= 8192) return 2;
            return toy_path_set(assignment + 5) ? 1 : 0;
        }
        if (!strcmp(argv[0], "export")) { __eprintf("sh: only PATH can be exported yet\n"); return 2; }
    }
    if (!strcmp(argv[0], "exit")) {
        int status = previous;
        if (argc > 2) return 2;
        if (argc == 2) {
            status = 0;
            if (!argv[1][0]) return 2;
            for (int i = 0; argv[1][i]; ++i) {
                if (argv[1][i] < '0' || argv[1][i] > '9') return 2;
                status = status * 10 + argv[1][i] - '0';
                if (status > 255) return 2;
            }
        }
        *leave = 1; return status;
    }
    if (!strcmp(argv[0], "cd")) {
        if (argc != 2) { __eprintf("usage: cd DIRECTORY\n"); return 2; }
        if (toy_chdir(argv[1])) { __eprintf("sh: cannot change directory\n"); return 1; }
        return 0;
    }
    if (!strcmp(argv[0], "help")) {
        __printf("Toyc sh: help, cd DIRECTORY, export PATH=DIR:DIR, exit [STATUS]\nCommands search PATH in order; ./program bypasses PATH. echo \"$PATH\" shows it.\nPrograms: hello, echo, cat, cp, wc, yes, pwd, ls, mkdir, rm, rmdir, mv\nTools: toyc, toyas, toyld, toyar, toypp\nQuotes, scripts, < FILE, > FILE, >> FILE and pipelines (up to 8 stages).\nPipeline status is the last stage; cd/PATH changes stay in that stage.\nNo fd redirection, &&, ||, background jobs or command substitution.\n");
        return 0;
    }
    {
        int status = toy_run(argc, argv);
        if (status == 127) __eprintf("sh: cannot run %s\n", argv[0]);
        return status;
    }
}
/* Preserve ordinary argument parsing while removing stream operators. All
 * stages are syntax-checked before any process starts or file is opened. */
struct stage {char *raw;char clean[4096],files[16384];char *input,*output;int append;};
static int prefix(const char *s,const char *p){for(int i=0;p[i];i++)if(s[i]!=p[i])return 0;return 1;}
static int prepare(struct stage *s,char *path)
{
    int read=0,write=0,quote=0,used=0;char *line=s->raw;
    s->input=s->output=0;s->append=0;
    while(line[read]){
        char c=line[read++];
        if(c=='\\'&&quote!='\''){s->clean[write++]=c;if(!line[read])return 0;s->clean[write++]=line[read++];continue;}
        if(c==quote){quote=0;s->clean[write++]=c;continue;}
        if(!quote&&(c=='\''||c=='"')){quote=c;s->clean[write++]=c;continue;}
        if(!quote&&(c=='<'||c=='>')){
            int output=c=='>';if((output&&s->output)||(!output&&s->input))return 0;
            /* Numeric fd prefixes are outside this subset, never an argument. */
            int start=write;while(start&&s->clean[start-1]!=' '&&s->clean[start-1]!='\t')start--;
            int numeric=start<write;for(int i=start;i<write;i++)if(s->clean[i]<'0'||s->clean[i]>'9')numeric=0;if(numeric)return 0;
            if(line[read]==c){if(!output)return 0;s->append=1;read++;}
            while(line[read]==' '||line[read]=='\t')read++;
            char *file=s->files+used;int any=0,q=0;
            while(line[read]){
                c=line[read];if(!q&&(c==' '||c=='\t'||c=='<'||c=='>'))break;read++;any=1;
                if(c==q){q=0;continue;}if(!q&&(c=='\''||c=='"')){q=c;continue;}
                if(c=='\\'&&q!='\''){if(!line[read])return 0;c=line[read++];}
                else if(c=='$'&&q!='\''){
                    int n=0;if(prefix(line+read,"PATH")&&!((line[read+4]>='a'&&line[read+4]<='z')||(line[read+4]>='A'&&line[read+4]<='Z')||(line[read+4]>='0'&&line[read+4]<='9')||line[read+4]=='_'))n=4;
                    else if(prefix(line+read,"{PATH}"))n=6;if(!n)return 0;read+=n;
                    for(int i=0;path[i];i++){if(used>=16382)return 0;s->files[used++]=path[i];}continue;
                }
                if(used>=16382)return 0;s->files[used++]=c;
            }
            if(!any||q||s->files+used==file)return 0;s->files[used++]=0;
            if(output)s->output=file;else s->input=file;s->clean[write++]=' ';continue;
        }
        s->clean[write++]=c;
    }
    s->clean[write]=0;return !quote;
}
static int command(char *line, int *leave, int previous)
{
    char *storage = tlibc_malloc(32768), *path = tlibc_malloc(8192);
    struct stage *stages=tlibc_malloc(8*sizeof(struct stage));char *commands[8];
    int result=2,count=1,quote=0,start=0;void *scope=0;
    if(!storage||!path||!stages||toy_path_get(path,8192)<0)goto done;
    stages[0].raw=line;
    for(int i=0;line[i];i++){
        char c=line[i];if(c=='\\'&&quote!='\''){if(line[i+1])i++;else goto syntax;continue;}
        if(c==quote){quote=0;continue;}if(!quote&&(c=='\''||c=='"')){quote=c;continue;}
        if(!quote&&c=='#'&&(i==start||line[i-1]==' '||line[i-1]=='\t')){line[i]=0;break;}
        if(!quote&&(c=='&'||c==';'))goto syntax;
        if(!quote&&c=='|'){if(count==8||i==start)goto syntax;line[i]=0;stages[count++].raw=line+i+1;start=i+1;}
    }
    if(quote)goto syntax;
    for(int i=0;i<count;i++){
        if(!prepare(&stages[i],path))goto syntax;commands[i]=stages[i].raw;
        if(count>1){int n=0;while(stages[i].clean[n]==' '||stages[i].clean[n]=='\t')n++;if(!stages[i].clean[n])goto syntax;}
    }
    if(count>1){result=toy_pipeline(count,commands);goto done;}
    scope=toy_stream_begin(stages[0].input,stages[0].output,stages[0].append);
    if(!scope){__eprintf("sh: cannot open redirection\n");result=1;goto done;}
    result=parse_command(stages[0].clean,storage,path,leave,previous);goto done;
syntax:__eprintf("sh: invalid or unsupported stream syntax\n");
done:toy_stream_end(scope);tlibc_free(stages);tlibc_free(storage); tlibc_free(path); return result;
}
/* Private desktop adapter: one terminal owns this bounded cwd/PATH record.
 * No application pointers or SS runtime ABI enter the user program. */
static int session_command(const char *file, char *line)
{
    char *state = tlibc_malloc(16384);
    int fd = -1, used = 0, split = -1, result = 125, leave = 0, valid = 0;
    long n = 0;
    if (!state) return 125;
    fd = __openat(AT_FDCWD, file, O_RDONLY, 0);
    if (fd < 0) goto session_done;
    while (used < 16384 && (n = __read(fd, state + used, 16384 - used)) > 0) used += n;
    __close(fd); fd = -1;
    if (n < 0 || used < 2 || used == 16384 || state[used - 1]) goto session_done;
    for (int i = 0; i < used - 1; ++i) if (!state[i]) { split = i; break; }
    if (split < 1 || split >= 4096 || used - split - 2 >= 8192) goto session_done;
    for (int i = split + 1; i < used - 1; ++i) if (!state[i]) goto session_done;
    if (toy_chdir(state) || toy_path_set(state + split + 1)) goto session_done;
    result = command(line, &leave, 0);
    if (toy_getcwd(state, 4096) || toy_path_get(state + 4096, 8192) < 0) { result = 125; goto session_done; }
    split = strlen(state) + 1;
    used = strlen(state + 4096) + 1;
    /* Compact in ascending order; destination never overlaps unread data. */
    for (int i = 0; i < used; ++i) state[split + i] = state[4096 + i];
    fd = __openat(AT_FDCWD, file, O_WRONLY | O_TRUNC, 0);
    if (fd < 0 || __write(fd, state, split + used) != split + used) result = 125;
    else valid = 1;
session_done:
    if (fd >= 0) __close(fd);
    if (!valid) __eprintf("sh: cannot read or save terminal session\n");
    tlibc_free(state); return result;
}
int main(int argc, char **argv)
{
    int fd = 0, status = 0, leave = 0, used = 0, overflow = 0, stop_on_error = 0;
    const char *script = 0;
    char *line = tlibc_malloc(4096);
    char c;
    long n;
    if (!line) return 1;
    if (argc == 4 && !strcmp(argv[1], "--session")) {
        int len = strlen(argv[3]);
        if (len >= 4096) { tlibc_free(line); return 2; }
        for (int i = 0; i <= len; ++i) line[i] = argv[3][i];
        status = session_command(argv[2], line); tlibc_free(line); return status;
    }
    if (argc == 3 && !strcmp(argv[1], "-c")) {
        int len = strlen(argv[2]);
        if (len >= 4096) { tlibc_free(line); return 2; }
        for (int i = 0; i <= len; ++i) line[i] = argv[2][i];
        status = command(line, &leave, 0); tlibc_free(line); return status;
    }
    if (argc == 3 && !strcmp(argv[1], "-e")) { stop_on_error = 1; script = argv[2]; }
    else if (argc == 2 && argv[1][0] != '-') script = argv[1];
    else if (argc != 1) { __eprintf("usage: sh [-c COMMAND | [-e] SCRIPT]\n"); tlibc_free(line); return 2; }
    if (script) fd = __openat(AT_FDCWD, script, O_RDONLY, 0);
    if (fd < 0) { __eprintf("sh: cannot open script\n"); tlibc_free(line); return 1; }
    if (argc == 1) __printf("Toyc sh\n$ ");
    while ((n = __read(fd, &c, 1)) > 0) {
        if (!c) { overflow = 1; continue; }
        if (c != '\n') { if (used < 4095) line[used++] = c; else overflow = 1; continue; }
        line[used] = 0;
        if (overflow) { __eprintf("sh: invalid or overlong line\n"); status = 2; }
        else status = command(line, &leave, status);
        used = 0; overflow = 0;
        if (leave || (stop_on_error && status)) break;
        if (argc == 1) __printf("$ ");
    }
    if (!leave && (used || overflow)) {
        line[used] = 0;
        if (overflow) status = 2; else status = command(line, &leave, status);
    }
    if (n < 0) status = 1;
    if (fd) __close(fd);
    tlibc_free(line);
    return status;
}
