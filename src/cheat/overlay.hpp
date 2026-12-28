#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <d3d11.h>
#include <dxgi.h>
#include <string>
#include <vector>

struct DrawCmd {
    D2D1_RECT_F rect;
    D2D1_COLOR_F color;
    bool filled;
};

class Overlay {
public:
    HWND hwnd = nullptr;
    bool running = false;
    std::vector<DrawCmd> cmds;
    std::wstring title;

    ID2D1Factory* d2d = nullptr;
    ID2D1HwndRenderTarget* rt = nullptr;
    IDWriteFactory* dwrite = nullptr;
    IDWriteTextFormat* textFmt = nullptr;

    bool create(const wchar_t* wndTitle, int w, int h) {
        title = wndTitle;
        WNDCLASSEXW wc{ sizeof(wc) };
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"RobRunOverlay";
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        RegisterClassExW(&wc);

        hwnd = CreateWindowExW(
            WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
            L"RobRunOverlay", title.c_str(),
            WS_POPUP, 0, 0, w, h, nullptr, nullptr, wc.hInstance, nullptr);
        if (!hwnd) return false;

        D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &d2d);
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,
            __uuidof(IDWriteFactory), (IUnknown**)&dwrite);

        RECT rc; GetClientRect(hwnd, &rc);
        D2D1_SIZE_U size = D2D1::SizeU(rc.right - rc.left, rc.bottom - rc.top);
        d2d->CreateHwndRenderTarget(
            D2D1::RenderTargetProperties(),
            D2D1::HwndRenderTargetProperties(hwnd, size), &rt);

        dwrite->CreateTextFormat(L"Consolas", nullptr,
            DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 14.0f, L"en-us", &textFmt);

        SetLayeredWindowAttributes(hwnd, RGB(0,0,0), 0, LWA_COLORKEY);
        ShowWindow(hwnd, SW_SHOW);
        running = true;
        return true;
    }

    void destroy() {
        running = false;
        if (textFmt) { textFmt->Release(); textFmt = nullptr; }
        if (dwrite) { dwrite->Release(); dwrite = nullptr; }
        if (rt)     { rt->Release(); rt = nullptr; }
        if (d2d)    { d2d->Release(); d2d = nullptr; }
        if (hwnd)   { DestroyWindow(hwnd); hwnd = nullptr; }
    }

    void add_box(float x, float y, float w, float h, D2D1_COLOR_F c, bool filled = false) {
        cmds.push_back({ D2D1::RectF(x, y, x + w, y + h), c, filled });
    }

    void render() {
        if (!rt) return;
        rt->BeginDraw();
        rt->Clear(D2D1::ColorF(0, 0.0f));
        for (auto& c : cmds) {
            ID2D1SolidColorBrush* br = nullptr;
            d2d->CreateSolidColorBrush(c.color, &br);
            if (!br) continue;
            if (c.filled) rt->FillRectangle(c.rect, br);
            else rt->DrawRectangle(c.rect, br, 1.0f);
            br->Release();
        }
        rt->EndDraw();
        cmds.clear();
    }

    void pump() {
        MSG msg{};
        while (PeekMessageW(&msg, hwnd, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
};