#include "resolver.hpp"
#include "mem.hpp"
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

namespace resolver {

static bool parse_pattern(const char* pat, std::vector<int>& out) {
    out.clear();
    const char* p = pat;
    while (*p) {
        while (*p == ' ') ++p;
        if (!*p) break;
        if (*p == '?') {
            out.push_back(-1);
            ++p;
            if (*p == '?') ++p;
        } else {
            char* end = nullptr;
            long v = strtol(p, &end, 16);
            if (end == p) return false;
            out.push_back((int)v);
            p = end;
        }
    }
    return !out.empty();
}

uintptr_t find_pattern(uintptr_t start, size_t len, const char* pattern) {
    std::vector<int> bytes;
    if (!parse_pattern(pattern, bytes)) return 0;
    std::vector<uint8_t> data(len);
    SIZE_T read = 0;
    if (!ReadProcessMemory(GetCurrentProcess(), (LPCVOID)start, data.data(), len, &read))
        return 0;
    size_t m = bytes.size();
    if (len < m) return 0;
    size_t limit = len - m;
    for (size_t i = 0; i <= limit; ++i) {
        bool ok = true;
        for (size_t j = 0; j < m; ++j) {
            if (bytes[j] < 0) continue;
            if (data[i + j] != (uint8_t)bytes[j]) { ok = false; break; }
        }
        if (ok) return start + i;
    }
    return 0;
}

uintptr_t resolve_rip_relative(uintptr_t addr, int instruction_len, int disp_offset) {
    int32_t disp = 0;
    memcpy(&disp, (void*)(addr + disp_offset), sizeof(disp));
    return addr + instruction_len + disp;
}

uintptr_t find_module_export(uintptr_t base, const char* name) {
    auto* dos = (IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    auto* nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;
    auto& exp_dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!exp_dir.VirtualAddress) return 0;
    auto* exp = (IMAGE_EXPORT_DIRECTORY*)(base + exp_dir.VirtualAddress);
    auto* names = (DWORD*)(base + exp->AddressOfNames);
    auto* funcs = (DWORD*)(base + exp->AddressOfFunctions);
    auto* ords  = (WORD*)(base + exp->AddressOfNameOrdinals);
    for (DWORD i = 0; i < exp->NumberOfNames; ++i) {
        const char* n = (const char*)(base + names[i]);
        if (strcmp(n, name) == 0) {
            return base + funcs[ords[i]];
        }
    }
    return 0;
}

} // namespace resolver