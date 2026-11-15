/* SPDX-License-Identifier: MIT
 * Toyc's PE target keeps the existing LP64/SysV internal ABI.
 * toyld emits integer/pointer-only Microsoft x64 import thunks.
 */
#define GetStdHandle __win_GetStdHandle
#define ReadFile __win_ReadFile
#define WriteFile __win_WriteFile
#define CreateFileW __win_CreateFileW
#define CloseHandle __win_CloseHandle
#define SetFilePointerEx __win_SetFilePointerEx
#define VirtualAlloc __win_VirtualAlloc
#define VirtualFree __win_VirtualFree
#define ExitProcess __win_ExitProcess
#define MultiByteToWideChar __win_MultiByteToWideChar
#define WideCharToMultiByte __win_WideCharToMultiByte
#define GetCommandLineW __win_GetCommandLineW
#define CommandLineToArgvW __win_CommandLineToArgvW
#define LocalFree __win_LocalFree
#define GetLastError __win_GetLastError
#define CreateProcessW __win_CreateProcessW
#define WaitForSingleObject __win_WaitForSingleObject
#define GetExitCodeProcess __win_GetExitCodeProcess
#define GetModuleFileNameW __win_GetModuleFileNameW
#define SetCurrentDirectoryW __win_SetCurrentDirectoryW
#define GetCurrentDirectoryW __win_GetCurrentDirectoryW
#define CreateDirectoryW __win_CreateDirectoryW
#define DeleteFileW __win_DeleteFileW
#define RemoveDirectoryW __win_RemoveDirectoryW
#define MoveFileW __win_MoveFileW
#define FindFirstFileW __win_FindFirstFileW
#define FindNextFileW __win_FindNextFileW
#define FindClose __win_FindClose
