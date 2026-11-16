/* SPDX-License-Identifier: MIT
 * Shared PATH search. Execution success is separate from the child's status;
 * neither exit 127 nor a Windows status with bit 31 set retries a candidate.
 */
int toy_run(int argc, char **argv)
{
    char *path, *candidate;
    int status = 127, start = 0, at = 0;
    if (argc < 1 || !argv || !argv[0] || !argv[0][0]) return 127;
    for (int i = 0; argv[0][i]; ++i) {
        if (argv[0][i] == '/' || argv[0][i] == '\\') {
            int started = 0, result = toy_spawn_path(argv[0], argc, argv, &started);
            return started ? result : -result;
        }
    }
    path = tlibc_malloc(8192); candidate = tlibc_malloc(8192);
    if (!path || !candidate) { tlibc_free(path); tlibc_free(candidate); return 126; }
    if (toy_path_get(path, 8192) < 0) { status = 126; goto path_done; }
    while (1) {
        int end = !path[at] || path[at] == ':';
#ifdef _WIN32
        if (path[at] == ';') end = 1;
        /* A Windows drive colon is part of a directory, not a separator. */
        if (path[at] == ':' && at == start + 1 &&
            ((path[start] >= 'A' && path[start] <= 'Z') || (path[start] >= 'a' && path[start] <= 'z')) &&
            (path[at + 1] == '/' || path[at + 1] == '\\')) end = 0;
#endif
        if (end) {
            int used = 0, n = strlen(argv[0]), result, started = 0;
            for (int i = start; i < at; ++i) candidate[used++] = path[i];
            if (!used) candidate[used++] = '.';
            candidate[used++] = '/';
            if (used + n >= 8192) { status = 126; goto path_done; }
            for (int i = 0; i <= n; ++i) candidate[used + i] = argv[0][i];
            result = toy_spawn_path(candidate, argc, argv, &started);
            if (started) { status = result; goto path_done; }
            if (result == -126) status = 126;
            if (!path[at]) break;
            start = at + 1;
        }
        ++at;
    }
path_done:
    tlibc_free(path); tlibc_free(candidate); return status;
}
