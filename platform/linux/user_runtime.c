/* SPDX-License-Identifier: MIT */
#include "../../compiler/toyc_rt.c"
extern char **toy_environment;
char **toy_environment;
extern int main(int argc, char **argv);
void toy_linux_start(int argc, char **argv, char **environment)
{
    toy_environment = environment;
    __exit(main(argc, argv));
}
int toy_chdir(const char *path) { return syscall(80, path); }
int toy_getcwd(char *data, int capacity) { return syscall(79, data, capacity) > 0 ? 0 : -1; }
int toy_mkdir(const char *path) { return syscall(83, path, 0755); }
int toy_unlink(const char *path) { return syscall(87, path); }
int toy_rmdir(const char *path) { return syscall(84, path); }
int toy_rename(const char *source, const char *dest)
{
    long result = syscall(316, AT_FDCWD, source, AT_FDCWD, dest, 1);
    if (result != -22 && result != -38 && result != -95) return result;
    /* Filesystems such as WSL DrvFs can reject RENAME_NOREPLACE. For files,
     * link+unlink preserves the no-overwrite contract; this is not atomic rename. */
    result = syscall(265, AT_FDCWD, source, AT_FDCWD, dest, 0);
    if (result) return result;
    result = syscall(87, source);
    if (result) syscall(87, dest);
    return result;
}
int toy_list(const char *path)
{
    int fd = __openat(AT_FDCWD, path, O_RDONLY | 0200000, 0), result = 0;
    unsigned char *buffer;
    long n;
    if (fd < 0) return -1;
    buffer = tlibc_malloc(8192);
    if (!buffer) { __close(fd); return -1; }
    while ((n = syscall(217, fd, buffer, 8192)) > 0) {
        int at = 0;
        while (at < n) {
            int size;
            char *name;
            if (n - at < 20) { result = -1; break; }
            size = buffer[at + 16] | (buffer[at + 17] << 8);
            if (size < 20 || size > n - at) { result = -1; break; }
            name = (char *)buffer + at + 19;
            int len = 0;
            while (len < size - 19 && name[len]) ++len;
            if (len == size - 19) { result = -1; break; }
            if (strcmp(name, ".") && strcmp(name, "..")) {
                if (__write(1, name, len) != len || __write(1, "\n", 1) != 1) { result = -1; break; }
            }
            at += size;
        }
        if (result) break;
    }
    if (n < 0) result = -1;
    tlibc_free(buffer); __close(fd); return result;
}
int toy_run(int argc, char **argv)
{
    long pid;
    int status = 0;
    char *path;
    int n;
    if (argc < 1 || !argv || !argv[0]) return 127;
    n = strlen(argv[0]);
    path = tlibc_malloc(4096);
    if (!path) return 126;
    {
        long used = syscall(89, "/proc/self/exe", path, 4095);
        if (used <= 0 || used >= 4095) { tlibc_free(path); return 126; }
        while (used && path[used - 1] != '/') --used;
        if (used + n >= 4096) { tlibc_free(path); return 126; }
        for (int i = 0; i <= n; ++i) path[used + i] = argv[0][i];
    }
    pid = syscall(57);
    if (pid == 0) { syscall(59, path, argv, toy_environment); __exit(127); }
    tlibc_free(path);
    if (pid < 0) return 126;
    while (1) {
        long result = syscall(61, pid, &status, 0, 0);
        if (result == -4) continue;
        if (result != pid) return 126;
        break;
    }
    return (status & 127) ? 128 + (status & 127) : ((status >> 8) & 255);
}
