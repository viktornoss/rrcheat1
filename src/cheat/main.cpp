#include <windows.h>
#include <cstdio>
#include <cmath>
#include <vector>
#include "mem.hpp"
#include "resolver.hpp"
#include "signer.hpp"
#include "overlay.hpp"

struct Vec2 { float x, y; };

static Resolver* g_resolver = nullptr;
static ULONG g_pid = 0;
static Overlay g_ov;

static bool world_to_screen(const Vec3& w, Vec2& out, const float v[16], int sw, int sh) {
    float cx = w.x * v[0] + w.y * v[4] + w.z * v[8]  + v[12];
    float cy = w.x * v[1] + w.y * v[5] + w.z * v[9]  + v[13];
    float cw = w.x * v[3] + w.y * v[7] + w.z * v[11] + v[15];
    if (cw < 0.1f) return false;
    float inv = 1.0f / cw;
    out.x = (cx * inv * 0.5f + 0.5f) * sw;
    out.y = (1.0f - (cy * inv * 0.5f + 0.5f)) * sh;
    return true;
}

static std::vector<uintptr_t> gather_players() {
    std::vector<uintptr_t> out;
    if (!g_resolver->player_list || g_resolver->player_list_items_off < 0) return out;
    uintptr_t list = mem::read<uintptr_t>(g_pid, g_resolver->player_list);
    if (!list) return out;
    int count = mem::read<int>(g_pid, list + g_resolver->player_list_count_off);
    uintptr_t items = mem::read<uintptr_t>(g_pid, list + g_resolver->player_list_items_off);
    if (!items || count <= 0 || count > 512) return out;
    out.reserve(count);
    for (int i = 0; i < count; ++i) {
        uintptr_t p = mem::read<uintptr_t>(g_pid, items + i * 8);
        if (p) out.push_back(p);
    }
    return out;
}

static void draw_esp(int sw, int sh) {
    auto& cfg = g_ov.cfg();
    if (!g_resolver->view_matrix) return;
    float view[16];
    if (!mem::read_bytes(g_pid, g_resolver->view_matrix, view, sizeof(view))) return;

    for (uintptr_t player : gather_players()) {
        float health = mem::read<float>(g_pid, player + g_resolver->player_health_off);
        if (health <= 0.0f) continue;

        Vec3 world = mem::read<Vec3>(g_pid, player + g_resolver->player_pos_off);
        Vec2 scr;
        if (!world_to_screen(world, scr, view, sw, sh)) continue;

        Vec3 head_w = world;
        if (g_resolver->player_head_off >= 0)
            head_w.z += mem::read<float>(g_pid, player + g_resolver->player_head_off);
        Vec2 head_scr;
        if (!world_to_screen(head_w, head_scr, view, sw, sh)) continue;

        float bh = scr.y - head_scr.y;
        float bw = bh * 0.45f;
        if (cfg.draw_box)
            g_ov.box(scr.x - bw / 2, head_scr.y, bw, bh,
                     D2D1::ColorF(1.0f, 0.2f, 0.2f, 0.9f));
        if (cfg.draw_health) {
            float pct = health / 100.0f;
            if (pct > 1) pct = 1; if (pct < 0) pct = 0;
            g_ov.filled_rect(scr.x - bw / 2 - 6, scr.y - bh * pct,
                             3, bh * pct, D2D1::ColorF(0.2f, 0.9f, 0.2f, 0.9f));
        }
        if (cfg.draw_dist) {
            float d = std::sqrt(world.x * world.x + world.y * world.y + world.z * world.z) / 100.0f;
            wchar_t buf[16];
            swprintf_s(buf, L"%.0fm", d);
            g_ov.text(buf, scr.x - bw / 2, scr.y + 2, D2D1::ColorF(1, 1, 1, 1));
        }
    }
}

static void run_aimbot(int sw, int sh) {
    auto& cfg = g_ov.cfg();
    if (!(GetAsyncKeyState(VK_RBUTTON) & 0x8000)) return;
    if (!g_resolver->view_matrix) return;
    float view[16];
    if (!mem::read_bytes(g_pid, g_resolver->view_matrix, view, sizeof(view))) return;

    Vec2 center{ sw * 0.5f, sh * 0.5f }, best{};
    float best_dist = cfg.fov;

    for (uintptr_t player : gather_players()) {
        if (mem::read<float>(g_pid, player + g_resolver->player_health_off) <= 0.0f) continue;
        Vec3 w = mem::read<Vec3>(g_pid, player + g_resolver->player_pos_off);
        Vec2 s;
        if (!world_to_screen(w, s, view, sw, sh)) continue;
        float dx = s.x - center.x, dy = s.y - center.y;
        float d = std::sqrt(dx * dx + dy * dy);
        if (d < best_dist) { best_dist = d; best = s; }
    }
    if (best_dist >= cfg.fov) return;
    mem::mouse_move((LONG)((best.x - center.x) / cfg.smooth),
                    (LONG)((best.y - center.y) / cfg.smooth));
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    HWND game = nullptr;
    struct { const wchar_t* a; const wchar_t* b; } names[] = {
        { nullptr, L"Rob Run" }, { nullptr, L"ROB RUN" }, { L"UnityWndClass", nullptr },
    };
    for (auto& n : names) { game = FindWindowW(n.a, n.b); if (game) break; }
    if (!game) {
        MessageBoxW(nullptr, L"Rob Run nem fut. Inditsd el a jatekot.", L"RobRunCheat", MB_ICONERROR);
        return 1;
    }
    GetWindowThreadProcessId(game, &g_pid);
    if (!g_pid) return 1;

    // signer + driver load
    std::wstring sys_path;
    if (!signer::bootstrap_driver(sys_path)) {
        MessageBoxW(nullptr,
            L"Driver bootstrap nem sikerult.\n\n"
            L"Ellenorizd:\n"
            L"- Admin jogok\n"
            L"- testsigning engedelyezve + reboot megtortent-e\n"
            L"- DebugView (OutputDebugString) reszletekert",
            L"RobRunCheat", MB_ICONERROR);
        return 2;
    }

    if (!mem::attach()) {
        MessageBoxW(nullptr, L"Device nem nyithato.", L"RobRunCheat", MB_ICONERROR);
        return 3;
    }

    mem::hide_driver();
    mem::set_protection(g_pid, 0x61);

    static Resolver resolver(g_pid);
    g_resolver = &resolver;
    if (!resolver.resolve()) {
        MessageBoxW(nullptr,
            L"Runtime resolution failed.\n"
            L"Részletek: DebugView.\n"
            L"Ez a game build mas IL2CPP layouttal johet.",
            L"RobRunCheat", MB_ICONERROR);
        return 4;
    }

    if (!g_ov.init(game)) {
        MessageBoxW(nullptr, L"Overlay init failed.", L"RobRunCheat", MB_ICONERROR);
        return 5;
    }

    bool running = true;
    while (running) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) running = false;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        g_ov.begin_frame();
        int sw = g_ov.width(), sh = g_ov.height();
        if (g_ov.cfg().esp) draw_esp(sw, sh);
        if (g_ov.cfg().aimbot) run_aimbot(sw, sh);
        g_ov.menu();
        g_ov.end_frame();

        if (GetAsyncKeyState(VK_END) & 0x8000) running = false;
        Sleep(1);
    }

    g_ov.shutdown();
    return 0;
}