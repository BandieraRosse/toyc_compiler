/* SPDX-License-Identifier: MIT
 * toyld PE32+ backend. Included by toyld.c. Input remains Toyc ELF64/SysV;
 * imported integer/pointer APIs cross generated Microsoft x64 ABI thunks.
 * No COFF, external CRT, DLL output, SEH or PDB support in this prototype.
 */
#define PE_IMPORT_COUNT 52
#define PE_IMPORT_BYTES 16384
#define PE_MAX_RELOCS 65536
static const char *pe_import_names[PE_IMPORT_COUNT] = {
    "GetStdHandle", "ReadFile", "WriteFile", "CreateFileW", "CloseHandle",
    "SetFilePointerEx", "VirtualAlloc", "VirtualFree", "ExitProcess",
    "MultiByteToWideChar", "WideCharToMultiByte", "GetCommandLineW",
    "CommandLineToArgvW", "LocalFree", "GetLastError", "CreateProcessW",
    "WaitForSingleObject", "GetExitCodeProcess", "GetModuleFileNameW", "SetCurrentDirectoryW",
    "GetCurrentDirectoryW", "CreateDirectoryW", "DeleteFileW", "RemoveDirectoryW",
    "MoveFileW", "FindFirstFileW", "FindNextFileW", "FindClose",
    "GetEnvironmentVariableW", "SetEnvironmentVariableW",
    "CreatePipe", "SetHandleInformation", "CreateJobObjectW", "SetInformationJobObject",
    "AssignProcessToJobObject", "ResumeThread", "TerminateProcess", "PeekNamedPipe",
    "Sleep", "GetTickCount64", "MoveFileExW", "GetCurrentProcessId",
    "InitializeProcThreadAttributeList", "UpdateProcThreadAttribute", "DeleteProcThreadAttributeList",
    "GetFileAttributesW", "CreateNamedPipeW", "CreateEventW", "GetOverlappedResult", "CancelIoEx",
    "SetStdHandle", "DuplicateHandle"
};
static InputFile *pe_import_object;
static uint32_t *pe_relocs;
static int pe_reloc_count;
static const unsigned char pe_thunk[] = {
    /* Expressions may leave temporaries on the Toyc stack. Align the Windows
     * call independently, retaining the exact incoming stack for arguments
     * seven through ten and for return. r11 is caller-saved in both ABIs. */
    0x49,0x89,0xe3, 0x48,0x83,0xe4,0xf0, 0x48,0x83,0xec,0x70,
    0x4c,0x89,0x5c,0x24,0x60,
    0x4c,0x89,0x44,0x24,0x20, 0x4c,0x89,0x4c,0x24,0x28,
    0x49,0x8b,0x43,0x08, 0x48,0x89,0x44,0x24,0x30,
    0x49,0x8b,0x43,0x10, 0x48,0x89,0x44,0x24,0x38,
    0x49,0x8b,0x43,0x18, 0x48,0x89,0x44,0x24,0x40,
    0x49,0x8b,0x43,0x20, 0x48,0x89,0x44,0x24,0x48,
    0x49,0x89,0xc9, 0x49,0x89,0xd0, 0x48,0x89,0xf2, 0x48,0x89,0xf9,
    0xff,0x15,0,0,0,0, 0x48,0x8b,0x64,0x24,0x60,0xc3
};
static void pe_record_relocation(uint64_t address)
{
    if (!pe_relocs) pe_relocs = tlibc_malloc(PE_MAX_RELOCS * 4);
    if (!pe_relocs || pe_reloc_count == PE_MAX_RELOCS) error("PE relocation capacity", NULL);
    pe_relocs[pe_reloc_count++] = (uint32_t)(address - BASE_ADDR);
}
static void pe_add_imports(void)
{
    InputFile *f;
    int offset = 1;
    if (input_count == MAX_INPUTS) error("too many PE inputs", NULL);
    f = &inputs[input_count++];
    __memset(f, 0, sizeof(*f));
    pe_import_object = f;
    f->name = "<Windows imports>";
    f->sh_text = 1;
    f->sh_data = f->sh_bss = f->sh_rodata = f->sh_data_rel_local = -1;
    f->text_size = PE_IMPORT_COUNT * sizeof(pe_thunk);
    f->text_data = tlibc_malloc(f->text_size);
    f->sym_count = PE_IMPORT_COUNT + 1;
    f->syms_raw = tlibc_malloc(f->sym_count * 24);
    f->strtab_data = tlibc_malloc(4096);
    if (!f->text_data || !f->syms_raw || !f->strtab_data) error("out of memory", NULL);
    for (int i = 0; i < PE_IMPORT_COUNT; ++i) {
        unsigned char *sym = f->syms_raw + (i + 1) * 24;
        const char *name = pe_import_names[i];
        w32(sym, offset); sym[4] = 0x12; w16(sym + 6, 1);
        w64(sym + 8, i * sizeof(pe_thunk));
        for (int j = 0; j < 6; ++j) f->strtab_data[offset++] = "__win_"[j];
        for (int j = 0; name[j]; ++j) f->strtab_data[offset++] = name[j];
        f->strtab_data[offset++] = 0;
        for (int j = 0; j < (int)sizeof(pe_thunk); ++j)
            f->text_data[i * sizeof(pe_thunk) + j] = pe_thunk[j];
    }
    f->strtab_size = offset;
}
static void pe_section(unsigned char *s, const char *name, int size, int rva,
                       int raw_size, int raw_offset, uint32_t flags)
{
    for (int i = 0; name[i] && i < 8; ++i) s[i] = name[i];
    w32(s + 8, size); w32(s + 12, rva); w32(s + 16, raw_size);
    w32(s + 20, raw_offset); w32(s + 36, flags);
}
static void pe_write_output(const char *path)
{
    int text_raw = align_up(merged_text_size, 512);
    int data_raw = align_up(merged_data_size, 512);
    int data_rva = (int)(data_addr - BASE_ADDR);
    int import_rva = align_up(data_rva + merged_data_size + merged_bss_size, 4096);
    int reloc_rva = import_rva + PE_IMPORT_BYTES;
    int reloc_size = (pe_reloc_count ? pe_reloc_count : 1) * 12;
    int reloc_raw = align_up(reloc_size, 512);
    int total = 1024 + text_raw + data_raw + PE_IMPORT_BYTES + reloc_raw;
    unsigned char *b = tlibc_malloc(total);
    unsigned char *o, *section, *imports, *relocs;
    int cursor = 1024;
    if (!b) error("out of memory writing PE", NULL);
    b[0] = 'M'; b[1] = 'Z'; w32(b + 60, 128);
    b[128] = 'P'; b[129] = 'E';
    w16(b + 132, 0x8664); w16(b + 134, 4);
    w16(b + 148, 240); w16(b + 150, 0x22);
    o = b + 152;
    w16(o, 0x20b); w32(o + 4, text_raw); w32(o + 8, data_raw + PE_IMPORT_BYTES + reloc_raw);
    w32(o + 12, merged_bss_size); w32(o + 16, (uint32_t)(entry_addr - BASE_ADDR));
    w32(o + 20, 4096); w64(o + 24, BASE_ADDR);
    w32(o + 32, 4096); w32(o + 36, 512);
    w16(o + 40, 6); w16(o + 48, 6);
    w32(o + 56, align_up(reloc_rva + reloc_size, 4096)); w32(o + 60, 1024);
    w16(o + 68, 3); w16(o + 70, 0x140); /* console, ASLR, NX */
    /* Fully commit prototype stack: generated functions have no stack probes yet. */
    w64(o + 72, 16 * 1024 * 1024); w64(o + 80, 16 * 1024 * 1024);
    w64(o + 88, 1024 * 1024); w64(o + 96, 4096); w32(o + 108, 16);
    w32(o + 120, import_rva); w32(o + 124, (PE_IMPORT_COUNT + 1) * 20);
    w32(o + 152, reloc_rva); w32(o + 156, reloc_size);
    w32(o + 208, import_rva + 4096); w32(o + 212, PE_IMPORT_COUNT * 16);
    section = o + 240;
    pe_section(section, ".text", merged_text_size, 4096, text_raw, cursor, 0x60000020);
    for (int i = 0; i < merged_text_size; ++i) b[cursor + i] = merged_text[i];
    cursor += text_raw;
    pe_section(section + 40, ".data", merged_data_size + merged_bss_size, data_rva, data_raw, cursor, 0xc0000040);
    for (int i = 0; i < merged_data_size; ++i) b[cursor + i] = merged_data[i];
    cursor += data_raw;
    pe_section(section + 80, ".idata", PE_IMPORT_BYTES, import_rva, PE_IMPORT_BYTES, cursor, 0xc0000040);
    imports = b + cursor;
    for (int i = 0; i < PE_IMPORT_COUNT; ++i) {
        const char *dll = i == 12 ? "SHELL32.dll" : "KERNEL32.dll";
        int name_offset = 6144 + i * 96;
        int dll_offset = name_offset + 64;
        unsigned char *d = imports + i * 20;
        int thunk_offset = pe_import_object->text_merge_off + i * sizeof(pe_thunk);
        int patch = thunk_offset + sizeof(pe_thunk) - 10;
        uint64_t next_ip = text_addr + patch + 4;
        w32(d, import_rva + 2048 + i * 16); w32(d + 12, import_rva + dll_offset);
        w32(d + 16, import_rva + 4096 + i * 16);
        w64(imports + 2048 + i * 16, import_rva + name_offset);
        w64(imports + 4096 + i * 16, import_rva + name_offset);
        for (int j = 0; pe_import_names[i][j]; ++j) imports[name_offset + 2 + j] = pe_import_names[i][j];
        for (int j = 0; dll[j]; ++j) imports[dll_offset + j] = dll[j];
        w32(b + 1024 + patch, (uint32_t)(BASE_ADDR + import_rva + 4096 + i * 16 - next_ip));
    }
    cursor += PE_IMPORT_BYTES;
    pe_section(section + 120, ".reloc", reloc_size, reloc_rva, reloc_raw, cursor, 0x42000040);
    relocs = b + cursor;
    for (int i = 0; i < (pe_reloc_count ? pe_reloc_count : 1); ++i) {
        uint32_t rva = pe_reloc_count ? pe_relocs[i] : 0;
        w32(relocs + i * 12, rva & 0xfffff000); w32(relocs + i * 12 + 4, 12);
        w16(relocs + i * 12 + 8, pe_reloc_count ? (0xa000 | (rva & 4095)) : 0);
    }
    {
        int fd = __openat(AT_FDCWD, path, O_WRONLY | O_CREAT | O_TRUNC, 0755);
        int written;
        if (fd < 0) error("cannot create PE output", path);
        written = __write(fd, b, total);
        __close(fd); tlibc_free(b);
        if (written != total) error("short write on PE output", path);
    }
}
