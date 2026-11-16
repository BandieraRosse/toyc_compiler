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
int toy_resolve_path(const char *path,char *data,int capacity)
{int n=strlen(path);if(n>=capacity)return -1;for(int i=0;i<=n;i++)data[i]=path[i];return 0;}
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
    int colors=0;
    for(int i=0;toy_environment&&toy_environment[i];i++)if(!strcmp(toy_environment[i],"TOYC_COLORS=1"))colors=1;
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
                int directory=buffer[at+18]==4;
                if(colors){const char *style=directory?"\033[1;34m":len>2&&(!strcmp(name+len-2,".c")||!strcmp(name+len-2,".h"))?"\033[36m":len>3&&!strcmp(name+len-3,".sh")?"\033[32m":"\033[0m";__write(1,style,strlen(style));}
                if (__write(1, name, len) != len || (colors&&directory&&__write(1,"/",1)!=1) || (colors&&__write(1,"\033[0m",4)!=4) || __write(1, "\n", 1) != 1) { result = -1; break; }
            }
            at += size;
        }
        if (result) break;
    }
    if (n < 0) result = -1;
    tlibc_free(buffer); __close(fd); return result;
}
int toy_bindir(char *data, int capacity)
{
    long used;
    if (capacity < 2) return -1;
    used = syscall(89, "/proc/self/exe", data, capacity - 1);
    if (used <= 0 || used >= capacity - 1) return -1;
    while (used && data[used - 1] != '/') --used;
    data[used] = 0; return used;
}
int toy_path_get(char *data, int capacity)
{
    for (int i = 0; toy_environment && toy_environment[i]; ++i) {
        char *entry = toy_environment[i];
        if (entry[0] == 'P' && entry[1] == 'A' && entry[2] == 'T' && entry[3] == 'H' && entry[4] == '=') {
            int n = strlen(entry + 5);
            if (n >= capacity) return -1;
            for (int j = 0; j <= n; ++j) data[j] = entry[j + 5];
            return n;
        }
    }
    return toy_bindir(data, capacity);
}
static char **toy_owned_environment;
static char *toy_owned_path;
int toy_path_set(const char *path)
{
    int count = 0, used = 0, n = strlen(path);
    char **entries;
    char *entry;
    while (toy_environment && toy_environment[count]) ++count;
    entries = tlibc_malloc((count + 2) * sizeof(char *)); entry = tlibc_malloc(n + 6);
    if (!entries || !entry) { tlibc_free(entries); tlibc_free(entry); return -1; }
    entry[0] = 'P'; entry[1] = 'A'; entry[2] = 'T'; entry[3] = 'H'; entry[4] = '=';
    for (int i = 0; i <= n; ++i) entry[i + 5] = path[i];
    for (int i = 0; i < count; ++i) {
        char *s = toy_environment[i];
        if (s[0] == 'P' && s[1] == 'A' && s[2] == 'T' && s[3] == 'H' && s[4] == '=') continue;
        entries[used++] = s;
    }
    entries[used++] = entry; entries[used] = 0;
    tlibc_free(toy_owned_path); tlibc_free(toy_owned_environment);
    toy_owned_path = entry; toy_owned_environment = entries; toy_environment = entries;
    return 0;
}
static int toy_spawn_path(const char *path, int argc, char **argv, int *started)
{
    long pid;
    int status = 0, descriptors[2], failure = 0;
    long received;
    /* CLOEXEC closes the report pipe on successful exec, distinguishing a
     * child's exit 127 from a failed exec (including directories/permissions). */
    if (syscall(293, descriptors, 0x80000) < 0) return -126;
    pid = syscall(57);
    if (pid == 0) {
        long error;
        __close(descriptors[0]);
        error = syscall(59, path, argv, toy_environment);
        failure = error == -2 || error == -20 ? 127 : 126;
        __write(descriptors[1], &failure, sizeof(failure)); __exit(failure);
    }
    __close(descriptors[1]);
    if (pid < 0) { __close(descriptors[0]); return -126; }
    do { received = __read(descriptors[0], &failure, sizeof(failure)); } while (received == -4);
    __close(descriptors[0]);
    while (1) {
        long result = syscall(61, pid, &status, 0, 0);
        if (result == -4) continue;
        if (result != pid) return 126;
        break;
    }
    if (received != 0) return received == sizeof(failure) ? -failure : -126;
    *started = 1;
    return (status & 127) ? 128 + (status & 127) : ((status >> 8) & 255);
}

#include "../user_path.c"
#include "user_streams.c"
