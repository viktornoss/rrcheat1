#include <vector>
#include <string>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <windows.h>
#include "mem.hpp"
#include "resolver.hpp"
#include "signer.hpp"
#include "overlay.hpp"
#include "driver_client.hpp"

struct Vec3 { float x, y, z; };

namespace {

Mem g_mem;
Overlay g_overlay;
DriverClient g_drv;
uintptr_t g_entity_list = 0;
uintptr_t g_view_matrix = 0;
uintptr_t g_local_player = 0;

bool world_to_screen(const float mat[16], const Vec3& w, Vec3& out, int sw, int sh) {
    float cw = mat[12]*w.x + mat[13]*w.y + mat[14]*w.z + mat[15];
    if (cw < 0.01f) return false;
    float cx = mat[0]*w.x + mat[1]*w.y + mat[2]*w.z + mat[3];
    float cy = mat[4]*w.x + mat[5]*w.y + mat[6]*w.z + mat[7];
    out.x = (sw * 0.5f) * (1.0f + cx / cw);
    out.y = (sh * 0.5f) * (1.0f - cy / cw);
    out.z = cw;
    return true;
}

void tick() {
    if (!g_mem.hProcess && !g_drv.hDevice) return;
    float mat[16]{};
    for (int i = 0; i < 16; ++i)
        mat[i] = g_mem.read<float>(g_view_matrix + i * 4);

    RECT rc; GetClientRect(g_overlay.hwnd, &rc);
    int sw = rc.right - rc.left, sh = rc.bottom - rc.top;

    for (int i = 0; i < 256; ++i) {
        uintptr_t e = g_mem.read<uintptr_t>(g_entity_list + i * 8);
        if (!e) continue;
        Vec3 pos = g_mem.read<Vec3>(e + 0x90);
        Vec3 scr{};
        if (!world_to_screen(mat, pos, scr, sw, sh)) continue;
        g_overlay.add_box(scr.x - 20, scr.y - 60, 40, 80,
            D2D1::ColorF(D2D1::ColorF::Lime), false);
    }
}

void render_loop() {
    while (g_overlay.running) {
        g_overlay.pump();
        tick();
        g_overlay.render();
        Sleep(1);
    }
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    if (g_drv.open()) {
        g_mem.set_driver(&g_drv);
        OutputDebugStringW(L"[RobRunCheat] driver connected\n");
    } else {
        OutputDebugStringW(L"[RobRunCheat] driver unavailable, ReadProcessMemory fallback\n");
    }

    if (!g_mem.attach(L"RobloxPlayerBeta.exe")) {
        MessageBoxW(nullptr, L"process not found", L"RobRunCheat", MB_OK | MB_ICONERROR);
        return 1;
    }
    g_overlay.create(L"RobRunCheat", GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));

    // FILL: real offsets from your current dump — Cheat Engine, scan
    //       for view matrix float pattern, then entity list pointer.
    g_entity_list   = g_mem.base + 0x0;
    g_view_matrix   = g_mem.base + 0x0;
    g_local_player  = g_mem.base + 0x0;

    render_loop();
    g_overlay.destroy();
    g_mem.detach();
    g_drv.close();
    return 0;
}