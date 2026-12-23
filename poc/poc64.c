/*
 * TorMapped PoC: run tor.exe from bytes embedded in this executable.
 *
 * tor.exe is embedded verbatim with C23 #embed. At runtime the image is mapped
 * with VirtualAlloc, relocated, imported, protected, and its unwind table, TLS
 * data and TLS callbacks are set up before the PE entry point is called.
 *
 * Three fixes beyond a plain manual map:
 *   1. Relocations (mapped base differs from the preferred 0x140000000).
 *   2. UCRT command line: _acmdln/_wcmdln via __p__acmdln/__p__wcmdln must
 *      point at tor.exe's arguments. Patching the PEB is not enough because
 *      GetCommandLineA/W cache the host line for _configure_narrow_argv.
 *   3. GetModuleHandleExW: OpenSSL asks FROM_ADDRESS to pin its own module;
 *      the loader does not know this VirtualAlloc'ed image, so that IAT slot
 *      goes to a range-checking shim.
 *
 * Build: ./build.sh [path/to/tor.exe] (C23 #embed: MSYS2 mingw-w64 gcc >= 15).
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

static const unsigned char tor_image[] = {
#embed "tor64.exe"
};

static char tor_cmdline_a[] = "tor.exe --SocksPort 19055 --Log \"notice stdout\"";
static wchar_t tor_cmdline_w[] = L"tor.exe --SocksPort 19055 --Log \"notice stdout\"";

typedef BOOL (WINAPI *GetModuleHandleExWFn)(DWORD, LPCWSTR, HMODULE *);
static BYTE *g_tor_base;
static ULONG g_tor_size;
static GetModuleHandleExWFn g_real_get_module_handle_ex_w;

static BOOL WINAPI shim_get_module_handle_ex_w(DWORD flags, LPCWSTR name, HMODULE *out)
{
    uintptr_t p = (uintptr_t)name;
    uintptr_t base = (uintptr_t)g_tor_base;
    if ((flags & GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS) &&
        p >= base && p - base < g_tor_size) {
        if (out)
            *out = (HMODULE)g_tor_base;
        return TRUE;
    }
    return g_real_get_module_handle_ex_w(flags, name, out);
}

static int apply_relocations(BYTE *base, const IMAGE_DATA_DIRECTORY *dir, uintptr_t delta)
{
    if (!dir->VirtualAddress)
        return 1;
    BYTE *p = base + dir->VirtualAddress;
    BYTE *end = p + dir->Size;
    while (p + sizeof(IMAGE_BASE_RELOCATION) <= end) {
        IMAGE_BASE_RELOCATION *block = (IMAGE_BASE_RELOCATION *)p;
        if (block->SizeOfBlock < sizeof(*block) || p + block->SizeOfBlock > end) {
            printf("[poc] bad relocation block\n");
            return 0;
        }
        WORD *entry = (WORD *)(block + 1);
        DWORD count = (block->SizeOfBlock - sizeof(*block)) / sizeof(WORD);
        for (DWORD i = 0; i < count; i++) {
            WORD type = entry[i] >> 12;
            if (type == IMAGE_REL_BASED_ABSOLUTE)
                continue;
            if (type != IMAGE_REL_BASED_DIR64) {
                printf("[poc] unsupported relocation type %u\n", type);
                return 0;
            }
            ULONG64 *slot = (ULONG64 *)(base + block->VirtualAddress + (entry[i] & 0x0FFF));
            *slot += (ULONG64)delta;
        }
        p += block->SizeOfBlock;
    }
    return 1;
}

static int resolve_imports(BYTE *base, const IMAGE_DATA_DIRECTORY *dir)
{
    if (!dir->VirtualAddress)
        return 1;
    IMAGE_IMPORT_DESCRIPTOR *desc = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir->VirtualAddress);
    for (; desc->Name; desc++) {
        const char *dll = (const char *)(base + desc->Name);
        HMODULE mod = LoadLibraryA(dll);
        if (!mod) {
            printf("[poc] LoadLibraryA(%s) failed: %lu\n", dll, GetLastError());
            return 0;
        }
        IMAGE_THUNK_DATA64 *lookup = (IMAGE_THUNK_DATA64 *)(base + (desc->OriginalFirstThunk ? desc->OriginalFirstThunk : desc->FirstThunk));
        IMAGE_THUNK_DATA64 *iat = (IMAGE_THUNK_DATA64 *)(base + desc->FirstThunk);
        for (; lookup->u1.AddressOfData; lookup++, iat++) {
            FARPROC fn;
            const char *name = NULL;
            if (IMAGE_SNAP_BY_ORDINAL64(lookup->u1.Ordinal)) {
                fn = GetProcAddress(mod, (LPCSTR)IMAGE_ORDINAL64(lookup->u1.Ordinal));
            } else {
                name = (const char *)((IMAGE_IMPORT_BY_NAME *)(base + lookup->u1.AddressOfData))->Name;
                fn = GetProcAddress(mod, name);
            }
            if (!fn) {
                printf("[poc] unresolved import %s!%s\n", dll, name ? name : "?");
                return 0;
            }
            if (name && strcmp(name, "GetModuleHandleExW") == 0) {
                printf("[poc] IAT shim: %s!GetModuleHandleExW\n", dll);
                fn = (FARPROC)(void *)shim_get_module_handle_ex_w;
            }
            iat->u1.Function = (ULONG_PTR)fn;
        }
    }
    return 1;
}

static void patch_ucrt_cmdline(void)
{
    HMODULE ucrt = GetModuleHandleA("ucrtbase.dll");
    if (!ucrt)
        ucrt = LoadLibraryA("ucrtbase.dll");
    if (!ucrt) {
        printf("[poc] ucrtbase.dll unavailable; command line not patched\n");
        return;
    }
    typedef char **(__cdecl *AcmdlnFn)(void);
    typedef wchar_t **(__cdecl *WcmdlnFn)(void);
    AcmdlnFn acmdln = (AcmdlnFn)(void *)GetProcAddress(ucrt, "__p__acmdln");
    WcmdlnFn wcmdln = (WcmdlnFn)(void *)GetProcAddress(ucrt, "__p__wcmdln");
    if (!acmdln && !wcmdln) {
        printf("[poc] UCRT command-line pointers unavailable\n");
        return;
    }
    if (acmdln) *acmdln() = tor_cmdline_a;
    if (wcmdln) *wcmdln() = tor_cmdline_w;
    printf("[poc] UCRT _acmdln/_wcmdln -> \"%s\"\n", tor_cmdline_a);
}

static void setup_tls(BYTE *base, const IMAGE_DATA_DIRECTORY *dir)
{
    if (!dir->VirtualAddress)
        return;
    IMAGE_TLS_DIRECTORY64 *tls = (IMAGE_TLS_DIRECTORY64 *)(base + dir->VirtualAddress);
    if (tls->AddressOfIndex) {
        SIZE_T raw = (SIZE_T)(tls->EndAddressOfRawData - tls->StartAddressOfRawData);
        SIZE_T total = raw + tls->SizeOfZeroFill;
        DWORD index = TlsAlloc();
        BYTE *block = (BYTE *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, total ? total : 1);
        if (index == TLS_OUT_OF_INDEXES || !block) {
            printf("[poc] TLS setup failed: %lu\n", GetLastError());
            return;
        }
        if (raw) memcpy(block, (const void *)(ULONG_PTR)tls->StartAddressOfRawData, raw);
        *(DWORD *)(ULONG_PTR)tls->AddressOfIndex = index;
        PVOID *slots = *(PVOID **)((BYTE *)__readgsqword(0x30) + 0x58);
        if (slots && index < 64) slots[index] = block;
    }
    for (PIMAGE_TLS_CALLBACK *cb = (PIMAGE_TLS_CALLBACK *)(ULONG_PTR)tls->AddressOfCallBacks;
         cb && *cb; cb++) {
        printf("[poc] TLS callback 0x%p\n", (void *)*cb);
        (*cb)(base, DLL_PROCESS_ATTACH, NULL);
    }
}

static void register_unwind_table(BYTE *base, const IMAGE_DATA_DIRECTORY *dir)
{
    if (!dir->VirtualAddress)
        return;
    typedef BOOLEAN (NTAPI *RtlAddFunctionTableFn)(PRUNTIME_FUNCTION, DWORD, DWORD64);
    RtlAddFunctionTableFn add = (RtlAddFunctionTableFn)(void *)GetProcAddress(GetModuleHandleA("ntdll.dll"), "RtlAddFunctionTable");
    if (!add) {
        printf("[poc] RtlAddFunctionTable unavailable\n");
        return;
    }
    if (!add((PRUNTIME_FUNCTION)(base + dir->VirtualAddress),
             dir->Size / sizeof(RUNTIME_FUNCTION), (DWORD64)(ULONG_PTR)base))
        printf("[poc] RtlAddFunctionTable failed\n");
}

static void protect_sections(BYTE *base, const IMAGE_SECTION_HEADER *section, WORD count)
{
    for (WORD i = 0; i < count; i++) {
        DWORD ch = section[i].Characteristics;
        DWORD prot = (ch & IMAGE_SCN_MEM_EXECUTE)
            ? ((ch & IMAGE_SCN_MEM_WRITE) ? PAGE_EXECUTE_READWRITE : PAGE_EXECUTE_READ)
            : ((ch & IMAGE_SCN_MEM_WRITE) ? PAGE_READWRITE : PAGE_READONLY);
        SIZE_T size = section[i].Misc.VirtualSize ? section[i].Misc.VirtualSize : section[i].SizeOfRawData;
        DWORD old;
        if (!VirtualProtect(base + section[i].VirtualAddress, size, prot, &old))
            printf("[poc] VirtualProtect(%.8s) failed: %lu\n",
                   (const char *)section[i].Name, GetLastError());
    }
}

int main(void)
{
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)tor_image;
    if (sizeof(tor_image) < sizeof(*dos) || dos->e_magic != IMAGE_DOS_SIGNATURE ||
        (SIZE_T)dos->e_lfanew + sizeof(IMAGE_NT_HEADERS64) > sizeof(tor_image)) {
        printf("[poc] embedded blob is not a PE image\n");
        return 1;
    }
    const IMAGE_NT_HEADERS64 *nt = (const IMAGE_NT_HEADERS64 *)(tor_image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64) {
        printf("[poc] embedded image is not x64 PE\n");
        return 1;
    }
    const IMAGE_OPTIONAL_HEADER64 *opt = &nt->OptionalHeader;

    BYTE *base = (BYTE *)VirtualAlloc(NULL, opt->SizeOfImage, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!base) {
        printf("[poc] VirtualAlloc failed: %lu\n", GetLastError());
        return 1;
    }
    memcpy(base, tor_image, opt->SizeOfHeaders);
    ((IMAGE_NT_HEADERS64 *)(base + dos->e_lfanew))->OptionalHeader.ImageBase = (ULONG_PTR)base;
    uintptr_t delta = (uintptr_t)base - (uintptr_t)opt->ImageBase;

    const IMAGE_SECTION_HEADER *section = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        if (!section[i].SizeOfRawData) continue;
        if ((SIZE_T)section[i].PointerToRawData + section[i].SizeOfRawData > sizeof(tor_image)) {
            printf("[poc] section %.8s out of bounds\n", (const char *)section[i].Name);
            return 1;
        }
        memcpy(base + section[i].VirtualAddress, tor_image + section[i].PointerToRawData, section[i].SizeOfRawData);
    }
    printf("[poc] mapped at 0x%p, relocation delta %+lld (0x%llX)\n",
           (void *)base, (long long)(intptr_t)delta, (unsigned long long)delta);

    g_tor_base = base;
    g_tor_size = opt->SizeOfImage;
    g_real_get_module_handle_ex_w = (GetModuleHandleExWFn)(void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetModuleHandleExW");
    if (!g_real_get_module_handle_ex_w) {
        printf("[poc] GetModuleHandleExW unavailable\n");
        return 1;
    }

    const IMAGE_DATA_DIRECTORY *dirs = opt->DataDirectory;
    if (!apply_relocations(base, &dirs[IMAGE_DIRECTORY_ENTRY_BASERELOC], delta) ||
        !resolve_imports(base, &dirs[IMAGE_DIRECTORY_ENTRY_IMPORT]))
        return 1;
    patch_ucrt_cmdline();
    protect_sections(base, section, nt->FileHeader.NumberOfSections);
    register_unwind_table(base, &dirs[IMAGE_DIRECTORY_ENTRY_EXCEPTION]);
    setup_tls(base, &dirs[IMAGE_DIRECTORY_ENTRY_TLS]);

    void (*entry)(void) = (void (*)(void))(base + opt->AddressOfEntryPoint);
    printf("[poc] entry point 0x%p\n", (void *)entry);
    fflush(stdout);
    entry();
    return 0;
}
