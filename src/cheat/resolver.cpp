#include "resolver.hpp"
#include "mem.hpp"
#include <cstdio>
#include <cstdarg>
#include <vector>
#include <algorithm>
#include <cstring>
#include <tlhelp32.h>

std::string Resolver::read_cstr(uintptr_t addr) {
    if (!addr) return {};
    char buf[256]{};
    for (size_t off = 0; off < 256; off += 32) {
        if (!mem::read_bytes(m_pid, addr + off, buf + off, 32)) return {};
        for (size_t i = 0; i < 32; ++i)
            if (buf[off + i] == 0) return std::string(buf, off + i);
    }
    return {};
}

void Resolver::log(const char* fmt, ...) {
    char buf[512];
    va_list ap; va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    OutputDebugStringA(buf);
    OutputDebugStringA("\n");
}

uintptr_t Resolver::find_module(const std::wstring& name, size_t* out_size) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, m_pid);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    MODULEENTRY32W me{ sizeof(me) };
    uintptr_t base = 0;
    if (Module32FirstW(snap, &me)) {
        do {
            if (name == me.szModule) {
                base = reinterpret_cast<uintptr_t>(me.modBaseAddr);
                if (out_size) *out_size = me.modBaseSize;
                break;
            }
        } while (Module32NextW(snap, &me));
    }
    CloseHandle(snap);
    return base;
}

uintptr_t Resolver::scan_mem(uintptr_t start, size_t len, const void* pat, size_t plen) {
    const size_t CHUNK = 4 * 1024 * 1024;
    std::vector<uint8_t> buf(CHUNK + plen);
    for (size_t off = 0; off < len; off += CHUNK) {
        size_t to_read = (std::min)(CHUNK + plen, len - off);
        if (!mem::read_bytes(m_pid, start + off, buf.data(), to_read)) continue;
        for (size_t i = 0; i + plen <= to_read; ++i)
            if (memcmp(buf.data() + i, pat, plen) == 0) return start + off + i;
        if (off + CHUNK >= len) break;
    }
    return 0;
}

uintptr_t Resolver::scan_ptr(uintptr_t target) {
    HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, m_pid);
    if (!h) return 0;
    uintptr_t found = 0;
    MEMORY_BASIC_INFORMATION mbi{};
    uintptr_t addr = 0;
    const size_t CHUNK = 4 * 1024 * 1024;
    std::vector<uint8_t> buf(CHUNK);
    while (VirtualQueryEx(h, (LPCVOID)addr, &mbi, sizeof(mbi)) && !found) {
        if (mbi.State == MEM_COMMIT
            && (mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE))) {
            size_t len = mbi.RegionSize;
            uintptr_t base = (uintptr_t)mbi.BaseAddress;
            for (size_t off = 0; off < len; off += CHUNK) {
                size_t to_read = (std::min)(CHUNK, len - off);
                if (!mem::read_bytes(m_pid, base + off, buf.data(), to_read)) continue;
                for (size_t i = 0; i + 8 <= to_read; i += 8) {
                    uint64_t v;
                    memcpy(&v, buf.data() + i, 8);
                    if ((uintptr_t)v == target) { found = base + off + i; break; }
                }
                if (found) break;
            }
        }
        addr = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
    }
    CloseHandle(h);
    return found;
}

uintptr_t Resolver::find_class(const std::string& name) {
    size_t gasm_size = 0;
    if (!game_assembly) game_assembly = find_module(L"GameAssembly.dll", &gasm_size);
    if (!game_assembly) return 0;
    std::string needle = name + '\0';
    uintptr_t str_addr = scan_mem(game_assembly, gasm_size, needle.data(), needle.size());
    if (!str_addr) { log("[resolver] class string not found: %s", name.c_str()); return 0; }
    uintptr_t p = scan_ptr(str_addr);
    if (!p) { log("[resolver] no pointer to class string: %s", name.c_str()); return 0; }
    for (int nameOff : { 0x10, 0x08 }) {
        uintptr_t cls = p - nameOff;
        uint64_t img = 0, fields = 0;
        if (!mem::read_bytes(m_pid, cls, &img, 8) || !img) continue;
        if (!mem::read_bytes(m_pid, cls + IC_FIELDS, &fields, 8) || !fields) continue;
        uint64_t fname = 0;
        if (mem::read_bytes(m_pid, fields, &fname, 8) && fname) {
            std::string s = read_cstr(fname);
            if (!s.empty()) {
                log("[resolver] class %s @ 0x%llX (nameOff=0x%X, fields=0x%llX)",
                    name.c_str(), (unsigned long long)cls, nameOff, (unsigned long long)fields);
                return cls;
            }
        }
    }
    return 0;
}

std::unordered_map<std::string, int> Resolver::field_offsets(uintptr_t ic) {
    std::unordered_map<std::string, int> out;
    uint64_t fields_ptr = 0;
    if (!mem::read_bytes(m_pid, ic + IC_FIELDS, &fields_ptr, 8) || !fields_ptr) return out;
    for (int i = 0; i < 256; ++i) {
        uintptr_t fi = fields_ptr + (uintptr_t)i * FI_SIZE;
        uint64_t name_ptr = 0;
        if (!mem::read_bytes(m_pid, fi + FI_NAME, &name_ptr, 8) || !name_ptr) break;
        uint32_t off = 0;
        if (!mem::read_bytes(m_pid, fi + FI_OFFSET, &off, 4)) break;
        std::string fname = read_cstr(name_ptr);
        if (fname.empty()) break;
        out[fname] = (int)off;
    }
    return out;
}

uintptr_t Resolver::static_field_addr(uintptr_t ic) {
    uint64_t sf = 0;
    if (!mem::read_bytes(m_pid, ic + IC_STATIC, &sf, 8) || !sf) return 0;
    return (uintptr_t)sf;
}

bool Resolver::resolve() {
    if (!game_assembly) game_assembly = find_module(L"GameAssembly.dll");
    if (!game_assembly) { log("[resolver] GameAssembly.dll missing"); return false; }

    uintptr_t player_list_cls = find_class("PlayerList");
    if (!player_list_cls) { log("[resolver] PlayerList class not found"); return false; }
    auto pl_fields = field_offsets(player_list_cls);
    auto it = pl_fields.find("items");
    if (it == pl_fields.end()) { log("[resolver] PlayerList.items missing"); return false; }
    player_list_items_off = it->second;
    it = pl_fields.find("count");
    if (it != pl_fields.end()) player_list_count_off = it->second;
    player_list = static_field_addr(player_list_cls);
    if (!player_list) { log("[resolver] PlayerList static_fields missing"); return false; }

    uintptr_t pc_cls = find_class("PlayerController");
    if (!pc_cls) { log("[resolver] PlayerController class not found"); return false; }
    auto pc_fields = field_offsets(pc_cls);
    auto get = [&](const char* n) -> int {
        auto i = pc_fields.find(n);
        return i == pc_fields.end() ? -1 : i->second;
    };
    player_health_off = get("health");
    player_pos_off    = get("position");
    player_head_off   = get("headHeight");
    player_team_off   = get("team");
    if (player_health_off < 0 || player_pos_off < 0) {
        log("[resolver] PlayerController fields missing (health=%d pos=%d)",
            player_health_off, player_pos_off);
        return false;
    }

    uintptr_t cam_cls = find_class("Camera");
    if (cam_cls) {
        uintptr_t cam_inst = static_field_addr(cam_cls);
        if (cam_inst) {
            auto cam_fields = field_offsets(cam_cls);
            auto it2 = cam_fields.find("worldToCameraMatrix");
            if (it2 != cam_fields.end()) {
                view_matrix = cam_inst + it2->second;
                log("[resolver] view_matrix @ 0x%llX", (unsigned long long)view_matrix);
            }
        }
    }

    log("[resolver] DONE player_list=0x%llX health=0x%X pos=0x%X items=0x%X vm=0x%llX",
        (unsigned long long)player_list, player_health_off,
        player_pos_off, player_list_items_off,
        (unsigned long long)view_matrix);
    return view_matrix != 0;
}

Resolver::Resolver(ULONG pid) : m_pid(pid) {}

