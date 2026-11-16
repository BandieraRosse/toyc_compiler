/* SPDX-License-Identifier: MIT
 * Windows host services for the compiler tools. No external C runtime DLL.
 * Included by toyc_rt.c; all file contents are bytes, paths/argv are UTF-8.
 */
typedef void *WinHandle;
typedef unsigned int WinDword;
typedef unsigned short WinChar;
#ifdef __TOYC_TARGET__
#include "imports.h"
#define WIN_IMPORT
#else
#define WIN_IMPORT __declspec(dllimport)
#endif
WIN_IMPORT WinHandle GetStdHandle(WinDword);
WIN_IMPORT int ReadFile(WinHandle, void *, WinDword, WinDword *, void *);
WIN_IMPORT int WriteFile(WinHandle, const void *, WinDword, WinDword *, void *);
WIN_IMPORT WinHandle CreateFileW(const WinChar *, WinDword, WinDword, void *, WinDword, WinDword, WinHandle);
WIN_IMPORT int CloseHandle(WinHandle);
WIN_IMPORT int SetFilePointerEx(WinHandle, int64_t, int64_t *, WinDword);
WIN_IMPORT void *VirtualAlloc(void *, size_t, WinDword, WinDword);
WIN_IMPORT int VirtualFree(void *, size_t, WinDword);
WIN_IMPORT void ExitProcess(unsigned int);
WIN_IMPORT int MultiByteToWideChar(unsigned int, WinDword, const char *, int, WinChar *, int);
WIN_IMPORT int WideCharToMultiByte(unsigned int, WinDword, const WinChar *, int, char *, int, const char *, int *);
WIN_IMPORT WinChar *GetCommandLineW(void);
WIN_IMPORT WinChar **CommandLineToArgvW(const WinChar *, int *);
WIN_IMPORT void *LocalFree(void *);
WIN_IMPORT WinDword GetLastError(void);
WIN_IMPORT int CreateProcessW(const WinChar *, WinChar *, void *, void *, int, WinDword, void *, const WinChar *, void *, void *);
WIN_IMPORT WinDword WaitForSingleObject(WinHandle, WinDword);
WIN_IMPORT int GetExitCodeProcess(WinHandle, WinDword *);
WIN_IMPORT WinDword GetModuleFileNameW(WinHandle, WinChar *, WinDword);
WIN_IMPORT int SetCurrentDirectoryW(const WinChar *);
WIN_IMPORT WinDword GetCurrentDirectoryW(WinDword, WinChar *);
WIN_IMPORT int CreateDirectoryW(const WinChar *, void *);
WIN_IMPORT int DeleteFileW(const WinChar *);
WIN_IMPORT int RemoveDirectoryW(const WinChar *);
WIN_IMPORT int MoveFileW(const WinChar *, const WinChar *);
WIN_IMPORT WinHandle FindFirstFileW(const WinChar *, void *);
WIN_IMPORT int FindNextFileW(WinHandle, void *);
WIN_IMPORT int FindClose(WinHandle);
WIN_IMPORT WinDword GetEnvironmentVariableW(const WinChar *, WinChar *, WinDword);
WIN_IMPORT int SetEnvironmentVariableW(const WinChar *, const WinChar *);

static WinHandle tool_files[256];
static WinChar *tool_file_wide(const char *path);
static WinHandle tool_handle(int fd)
{
    if (fd < 0 || fd >= 256) return (WinHandle)-1;
    if (fd < 3) return GetStdHandle((WinDword)(-10 - fd));
    return tool_files[fd] ? tool_files[fd] : (WinHandle)-1;
}
long __write(int fd, const void *buf, size_t len)
{
    WinDword done = 0;
    if (len > 0x7fffffff) len = 0x7fffffff;
    return WriteFile(tool_handle(fd), buf, (WinDword)len, &done, 0) ? (long)done : -1;
}
long __read(int fd, void *buf, size_t len)
{
    WinDword done = 0;
    if (len > 0x7fffffff) len = 0x7fffffff;
    if (ReadFile(tool_handle(fd), buf, (WinDword)len, &done, 0)) return (long)done;
    return GetLastError() == 109 ? 0 : -1; /* pipe EOF */
}
void __exit(int code) { ExitProcess((unsigned int)code); for (;;) {} }
int __openat(int dirfd, const char *path, int flags, int mode)
{
    WinChar *wide;
    WinHandle handle;
    int fd;
    WinDword access = (flags & O_RDWR) ? 0xc0000000 : ((flags & O_WRONLY) ? 0x40000000 : 0x80000000);
    WinDword creation = (flags & O_CREAT) ? ((flags & O_TRUNC) ? 2 : 4) : ((flags & O_TRUNC) ? 5 : 3);
    if ((flags & (O_CREAT | O_EXCL)) == (O_CREAT | O_EXCL)) creation = 1;
    (void)mode;
    if (dirfd != AT_FDCWD || !path) return -1;
    for (fd = 3; fd < 256 && tool_files[fd]; ++fd) {}
    if (fd == 256) return -1;
    wide = tool_file_wide(path);
    if (!wide) return -1;
    handle = CreateFileW(wide, access, 7, 0, creation, 0x80, 0);
    tlibc_free(wide);
    if (handle == (WinHandle)-1) return -1;
    if ((flags & O_APPEND) && !SetFilePointerEx(handle, 0, 0, 2)) {
        CloseHandle(handle); return -1;
    }
    tool_files[fd] = handle;
    return fd;
}
int __close(int fd)
{
    if (fd < 3 || fd >= 256 || !tool_files[fd]) return -1;
    if (!CloseHandle(tool_files[fd])) return -1;
    tool_files[fd] = 0;
    return 0;
}
off_t __lseek(int fd, off_t offset, int whence)
{
    int64_t result;
    if (whence < 0 || whence > 2) return -1;
    return SetFilePointerEx(tool_handle(fd), offset, &result, (WinDword)whence) ? result : -1;
}
void *__mmap(void *addr, size_t length, int prot, int flags, int fd, off_t offset)
{
    void *memory;
    (void)addr;
    if (!length || (prot & PROT_EXEC) || !(flags & MAP_PRIVATE)) return MAP_FAILED;
    memory = VirtualAlloc(0, length, 0x3000, 4);
    if (!memory) return MAP_FAILED;
    if (!(flags & MAP_ANONYMOUS)) {
        off_t saved = __lseek(fd, 0, SEEK_CUR);
        size_t used = 0;
        if (saved < 0 || __lseek(fd, offset, SEEK_SET) < 0) {
            VirtualFree(memory, 0, 0x8000); return MAP_FAILED;
        }
        while (used < length) {
            long n = __read(fd, (char *)memory + used, length - used);
            if (n < 0) { VirtualFree(memory, 0, 0x8000); __lseek(fd, saved, SEEK_SET); return MAP_FAILED; }
            if (!n) break;
            used += n;
        }
        if (__lseek(fd, saved, SEEK_SET) < 0) { VirtualFree(memory, 0, 0x8000); return MAP_FAILED; }
    }
    return memory;
}
int __munmap(void *addr, size_t length)
{
    (void)length;
    return VirtualFree(addr, 0, 0x8000) ? 0 : -1;
}

static WinChar *tool_wide(const char *text)
{
    int n = MultiByteToWideChar(65001, 8, text, -1, 0, 0);
    WinChar *wide;
    if (n <= 0 || n > 32767) return 0;
    wide = tlibc_malloc((size_t)n * 2);
    if (!wide) return 0;
    if (!MultiByteToWideChar(65001, 8, text, -1, wide, n)) { tlibc_free(wide); return 0; }
    return wide;
}
#include "path_guard.c"
int toy_resolve_path(const char *path,char *data,int capacity)
{
    WinChar *wide=tool_file_wide(path);if(!wide)return -1;
    int ok=WideCharToMultiByte(65001,0,wide,-1,data,capacity,0,0);tlibc_free(wide);return ok?0:-1;
}
int toy_chdir(const char *path)
{
    WinChar *wide = tool_guard_wide(path,1);
    int result;
    if (!wide) return -1;
    result = SetCurrentDirectoryW(wide);
    tlibc_free(wide);
    return result ? 0 : -1;
}
int toy_getcwd(char *data, int capacity)
{
    WinDword n = GetCurrentDirectoryW(0, 0);
    WinChar *wide;
    int result = -1;
    if (!n || n > 32768 || capacity <= 0) return -1;
    wide = tlibc_malloc((size_t)n * 2);
    if (!wide) return -1;
    WinDword used = GetCurrentDirectoryW(n, wide);
    if (used > 0 && used < n &&
        WideCharToMultiByte(65001, 0, wide, -1, data, capacity, 0, 0)) result = 0;
    tlibc_free(wide); return result;
}
static int tool_path_action(const char *path, int action)
{
    WinChar *wide = tool_file_wide(path);
    int ok;
    if (!wide) return -1;
    if (action == 0) ok = CreateDirectoryW(wide, 0);
    else if (action == 1) ok = DeleteFileW(wide);
    else ok = RemoveDirectoryW(wide);
    tlibc_free(wide); return ok ? 0 : -1;
}
int toy_mkdir(const char *path) { return tool_path_action(path, 0); }
int toy_unlink(const char *path) { return tool_path_action(path, 1); }
int toy_rmdir(const char *path) { return tool_path_action(path, 2); }
int toy_rename(const char *source, const char *dest)
{
    WinChar *a = tool_file_wide(source), *b = tool_file_wide(dest);
    int result = a && b && MoveFileW(a, b);
    tlibc_free(a); tlibc_free(b); return result ? 0 : -1;
}
int toy_list(const char *path)
{
    char *resolved=tlibc_malloc(32768);if(!resolved)return -1;
    if(toy_resolve_path(path,resolved,32768)){tlibc_free(resolved);return -1;}path=resolved;
    int len = strlen(path), result = -1;
    WinChar color_name[12]={'T','O','Y','C','_','C','O','L','O','R','S',0},color_value[4];
    int colors=GetEnvironmentVariableW(color_name,color_value,4)==1&&color_value[0]=='1';
    char *pattern = 0, *name = 0;
    WinChar *wide = 0;
    unsigned char *entry = 0;
    WinHandle handle = (WinHandle)-1;
    if (len > 32000) {tlibc_free(resolved);return -1;}
    pattern = tlibc_malloc(len + 3); name = tlibc_malloc(2048); entry = tlibc_malloc(592);
    if (!pattern || !name || !entry) goto done_list;
    for (int i = 0; i < len; ++i) pattern[i] = path[i];
    pattern[len] = '/'; pattern[len + 1] = '*'; pattern[len + 2] = 0;
    wide = tool_wide(pattern);
    if (!wide) goto done_list;
    handle = FindFirstFileW(wide, entry);
    if (handle == (WinHandle)-1) goto done_list;
    result = 0;
    do {
        WinChar *filename = (WinChar *)(entry + 44);
        if (filename[0] == '.' && (!filename[1] || (filename[1] == '.' && !filename[2]))) continue;
        int n = WideCharToMultiByte(65001, 0, filename, -1, name, 2048, 0, 0);
        int directory=(*(WinDword *)entry&16)!=0;
        if(colors&&n>0){
            const char *style=directory?"\033[1;34m":n>5&&!strcmp(name+n-5,".exe")?"\033[32m":n>3&&(!strcmp(name+n-3,".c")||!strcmp(name+n-3,".h"))?"\033[36m":"\033[0m";
            __write(1,style,strlen(style));
        }
        if (!n || __write(1, name, n - 1) != n - 1 || (colors&&directory&&__write(1,"/",1)!=1) || (colors&&__write(1,"\033[0m",4)!=4) || __write(1, "\n", 1) != 1) { result = -1; break; }
    } while (FindNextFileW(handle, entry));
    if (result == 0 && GetLastError() != 18) result = -1;
done_list:
    if (handle != (WinHandle)-1) FindClose(handle);
    tlibc_free(pattern); tlibc_free(name); tlibc_free(entry); tlibc_free(wide);tlibc_free(resolved);
    return result;
}
int toy_bindir(char *data, int capacity)
{
    WinChar *wide = tlibc_malloc(65536);
    WinDword n;
    int result = -1;
    if (!wide) return -1;
    n = GetModuleFileNameW(0, wide, 32768);
    if (!n || n >= 32768) goto bindir_done;
    while (n && wide[n - 1] != '/' && wide[n - 1] != '\\') --n;
    wide[n] = 0;
    if (WideCharToMultiByte(65001, 0, wide, -1, data, capacity, 0, 0)) result = strlen(data);
bindir_done:
    tlibc_free(wide); return result;
}
int toy_path_get(char *data, int capacity)
{
    WinChar *name = tool_wide("PATH"), *wide = tlibc_malloc(65536);
    int result = -1;
    WinDword n;
    if (!name || !wide) goto path_get_done;
    n = GetEnvironmentVariableW(name, wide, 32768);
    if (!n) {
        if (GetLastError() == 203) result = toy_bindir(data, capacity);
        else if (capacity > 0) { data[0] = 0; result = 0; }
    } else if (n < 32768 && WideCharToMultiByte(65001, 0, wide, -1, data, capacity, 0, 0)) result = strlen(data);
path_get_done:
    tlibc_free(name); tlibc_free(wide); return result;
}
int toy_path_set(const char *path)
{
    WinChar *name = tool_wide("PATH"), *wide = tool_search_wide(path);
    int result = name && wide && SetEnvironmentVariableW(name, wide) ? 0 : -1;
    tlibc_free(name); tlibc_free(wide); return result;
}
static int toy_spawn_path(const char *path, int argc, char **argv, int *started)
{
    WinChar *exe = 0, *command = 0;
    char *quoted = 0;
    unsigned char *startup = 0, *process = 0;
    WinDword status = 126;
    int at = 0, ok = 0;
    if (argc < 1 || !argv || !argv[0] || !argv[0][0]) return 127;
    {
        int n = strlen(path), has_suffix = n >= 4 && path[n - 4] == '.' &&
            (path[n - 3] == 'e' || path[n - 3] == 'E') &&
            (path[n - 2] == 'x' || path[n - 2] == 'X') && (path[n - 1] == 'e' || path[n - 1] == 'E');
        char *filename = tlibc_malloc(n + 5);
        if (!filename) goto done;
        for (int i = 0; i <= n; ++i) filename[i] = path[i];
        if (!has_suffix) { filename[n++] = '.'; filename[n++] = 'e'; filename[n++] = 'x'; filename[n++] = 'e'; filename[n] = 0; }
        exe = tool_file_wide(filename); tlibc_free(filename);
    }
    quoted = tlibc_malloc(65536);
    startup = tlibc_malloc(104); process = tlibc_malloc(24);
    if (!exe || !quoted || !startup || !process) goto done;
    for (int i = 0; i < argc; ++i) {
        const char *s = argv[i];
        if (at > 65000) goto done;
        if (i) quoted[at++] = ' ';
        quoted[at++] = '"';
        while (*s) {
            int slashes = 0;
            while (*s == '\\') { ++slashes; ++s; }
            if (*s == '"' || !*s) slashes *= 2;
            while (slashes--) { if (at >= 65530) goto done; quoted[at++] = '\\'; }
            if (!*s) break;
            if (at >= 65530) goto done;
            if (*s == '"') quoted[at++] = '\\';
            quoted[at++] = *s++;
        }
        quoted[at++] = '"';
    }
    quoted[at] = 0;
    command = tool_wide(quoted);
    if (!command) goto done;
    *(WinDword *)startup = 104;
    *(WinDword *)(startup + 60) = 0x100;
    *(WinHandle *)(startup + 80) = GetStdHandle((WinDword)-10);
    *(WinHandle *)(startup + 88) = GetStdHandle((WinDword)-11);
    *(WinHandle *)(startup + 96) = GetStdHandle((WinDword)-12);
    if (!CreateProcessW(exe, command, 0, 0, 1, 0, 0, 0, startup, process)) {
        WinDword error = GetLastError();
        status = error == 2 || error == 3 ? 127 : 126; goto done;
    }
    ok = 1;
    if (WaitForSingleObject(*(WinHandle *)process, 0xffffffff) != 0 ||
        !GetExitCodeProcess(*(WinHandle *)process, &status)) status = 126;
done:
    if (ok) { CloseHandle(*(WinHandle *)process); CloseHandle(*(WinHandle *)(process + 8)); }
    tlibc_free(command); tlibc_free(quoted); tlibc_free(exe); tlibc_free(startup); tlibc_free(process);
    *started = ok;
    return ok ? (int)status : -(int)status;
}

#include "../user_path.c"

extern int main(int argc, char **argv);
/* GCC's main hook; these C tools have no constructor/destructor sections. */
void __main(void) {}
void toyc_windows_start(void)
{
    int argc = 0, i;
    WinChar **wide = CommandLineToArgvW(GetCommandLineW(), &argc);
    char **argv;
    if (!wide) __exit(125);
    argv = tlibc_malloc((size_t)(argc + 1) * sizeof(char *));
    if (!argv) __exit(125);
    for (i = 0; i < argc; ++i) {
        int n = WideCharToMultiByte(65001, 0, wide[i], -1, 0, 0, 0, 0);
        if (!n || !(argv[i] = tlibc_malloc(n))) __exit(125);
        if (!WideCharToMultiByte(65001, 0, wide[i], -1, argv[i], n, 0, 0)) __exit(125);
    }
    argv[argc] = 0;
    LocalFree(wide);
    __exit(main(argc, argv));
}
