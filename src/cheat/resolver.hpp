#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include <unordered_map>

class Resolver {
public:
    explicit Resolver(ULONG pid);
    bool resolve();

    uintptr_t player_list          = 0;
    int       player_list_count_off = -1;
    int       player_list_items_off = -1;
    int       player_health_off     = -1;
    int       player_pos_off        = -1;
    int       player_head_off       = -1;
    int       player_team_off       = -1;
    uintptr_t view_matrix           = 0;
    uintptr_t game_assembly         = 0;

private:
    ULONG m_pid;

    static constexpr int IC_NAME       = 0x10;
    static constexpr int IC_FIELDS     = 0x80;
    static constexpr int IC_STATIC     = 0xB8;
    static constexpr int FI_NAME       = 0x00;
    static constexpr int FI_OFFSET     = 0x18;
    static constexpr int FI_SIZE       = 0x20;

    uintptr_t find_module(const std::wstring& name, size_t* out_size = nullptr);
    uintptr_t scan_mem(uintptr_t start, size_t len, const void* pat, size_t plen);
    uintptr_t scan_ptr(uintptr_t target);
    uintptr_t find_class(const std::string& name);
    std::unordered_map<std::string, int> field_offsets(uintptr_t ic);
    uintptr_t static_field_addr(uintptr_t ic);
    std::string read_cstr(uintptr_t addr);
    void log(const char* fmt, ...);
};
