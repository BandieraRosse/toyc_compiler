/* SPDX-License-Identifier: MIT */
#include "toy_user.h"

static int command(char *line, int *leave, int previous)
{
    char *argv[33];
    int argc = 0, read = 0, write = 0;
    while (line[read]) {
        int quote = 0;
        while (line[read] == ' ' || line[read] == '\t' || line[read] == '\r') ++read;
        if (!line[read] || line[read] == '#') break;
        if (argc == 32) { __eprintf("sh: too many arguments\n"); return 2; }
        argv[argc++] = line + write;
        while (line[read]) {
            char c = line[read++];
            if (!quote && (c == ' ' || c == '\t' || c == '\r')) break;
            if (c == quote) { quote = 0; continue; }
            if (!quote && (c == '\'' || c == '"')) { quote = c; continue; }
            if (c == '\\' && quote != '\'') {
                if (!line[read]) { __eprintf("sh: unfinished escape\n"); return 2; }
                c = line[read++];
            } else if (!quote && (c == '|' || c == '&' || c == ';' || c == '<' || c == '>')) {
                __eprintf("sh: operator not implemented\n"); return 2;
            }
            line[write++] = c;
        }
        if (quote) { __eprintf("sh: unclosed quote\n"); return 2; }
        line[write++] = 0;
    }
    argv[argc] = 0;
    if (!argc) return previous;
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
        __printf("Toyc sh: help, cd DIRECTORY, exit [STATUS]\nPrograms: hello, echo, cat, cp, wc, yes, pwd, ls, mkdir, rm, rmdir, mv\nTools: toyc, toyas, toyld, toyar, toypp\nQuotes and scripts supported; pipelines/redirection are not implemented yet.\n");
        return 0;
    }
    {
        int status = toy_run(argc, argv);
        if (status == 127) __eprintf("sh: cannot run %s\n", argv[0]);
        return status;
    }
}
int main(int argc, char **argv)
{
    int fd = 0, status = 0, leave = 0, used = 0, overflow = 0, stop_on_error = 0;
    const char *script = 0;
    char *line = tlibc_malloc(4096);
    char c;
    long n;
    if (!line) return 1;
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
