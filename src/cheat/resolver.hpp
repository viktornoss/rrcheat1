#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace resolver {
    uintptr_t find_pattern(uintptr_t start, size_t len, const char* pattern);
    uintptr_t resolve_rip_relative(uintptr_t addr, int instruction_len, int disp_offset = 3);
    uintptr_t find_module_export(uintptr_t base, const char* name);
}