#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <d3d11.h>
#include <dxgi.h>
#include <string>
#include <vector>
#include <cstdio>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

struct OverlayConfig {
    bool  esp = true;
    bool  aimbot = true;
    float fov = 180.0f;
    float smooth = 5.0f;
    bool  draw_box = true;
    bool  draw_health = true;
    bool  draw_dist = true;
};

class Overlay {
public:
    bool init(HWND target);
    void shutdown();
    OverlayConfig& cfg() { return m_cfg; }

    // draw calls
    void begin_frame();
    void end_frame();
    void box(float x, float y, float w, float h, D2D1_COLOR_F color);
    void filled_rect(float x, float y, float w, float h, D2D1_COLOR_F color);
    void text(const wchar_t* s, float x, float y, D2D1_COLOR_F color);
    void menu();

    int width() const { return (int)m_width; }
    int height() const { return (int)m_height; }

private:
    HWND m_hwnd = nullptr;
    ID2D1Factory*         m_d2d = nullptr;
    ID2D1HwndRenderTarget* m_rt = nullptr;
    IDWriteFactory*       m_dwrite = nullptr;
    IDWriteTextFormat*    m_fmt = nullptr;
    float m_width = 0, m_height = 0;
    OverlayConfig m_cfg;
    bool m_menu_open = true;
    POINT m_last_cursor{};

    void resize();
    void draw_button(const wchar_t* label, bool& flag, float x, float y);
    void draw_slider(const wchar_t* label, float& val, float min, float max, float x, float y);
};

inline bool Overlay::init(HWND target) {
    RECT gr; GetWindowRect(target, &gr);
    int w = gr.right - gr.left, h = gr.bottom - gr.top;

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"RobRunOverlayWnd";
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        L"RobRunOverlayWnd", L"RobRun", WS_POPUP,
        gr.left, gr.top, w, h,
        nullptr, nullptr, wc.hInstance, nullptr);
    if (!m_hwnd) return false;

    SetLayeredWindowAttributes(m_hwnd, RGB(0, 0, 0), 255, LWA_COLORKEY);
    ShowWindow(m_hwnd, SW_SHOW);

    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &m_d2d))) return false;

    D2D1_SIZE_U sz = D2D1::SizeU(w, h);
    D2D1_RENDER_TARGET_PROPERTIES rtp = D2D1::RenderTargetProperties();
    rtp.pixelFormat = D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
    D2D1_HWND_RENDER_TARGET_PROPERTIES hrtp = D2D1::HwndRenderTargetProperties(m_hwnd, sz);

    if (FAILED(m_d2d->CreateHwndRenderTarget(rtp, hrtp, &m_rt))) return false;

    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   (IUnknown**)&m_dwrite))) return false;

    m_dwrite->CreateTextFormat(L"Consolas", nullptr,
        DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, 14.0f, L"en-us", &m_fmt);
    if (m_fmt) {
        m_fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        m_fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    }

    m_width = (float)w;
    m_height = (float)h;
    return true;
}

inline void Overlay::shutdown() {
    if (m_fmt) m_fmt->Release();
    if (m_dwrite) m_dwrite->Release();
    if (m_rt) m_rt->Release();
    if (m_d2d) m_d2d->Release();
    if (m_hwnd) DestroyWindow(m_hwnd);
}

inline void Overlay::resize() {
    RECT rc; GetClientRect(m_hwnd, &rc);
    float w = (float)(rc.right - rc.left), h = (float)(rc.bottom - rc.top);
    if (w != m_width || h != m_height) {
        if (m_rt) m_rt->Resize(D2D1::SizeU((UINT32)w, (UINT32)h));
        m_width = w; m_height = h;
    }
}

inline void Overlay::begin_frame() {
    resize();
    m_rt->BeginDraw();
    m_rt->Clear(D2D1::ColorF(0, 0, 0, 0));
}

inline void Overlay::end_frame() {
    m_rt->EndDraw();
}

inline void Overlay::box(float x, float y, float w, float h, D2D1_COLOR_F c) {
    D2D1_RECT_F r = D2D1::RectF(x, y, x + w, y + h);
    m_rt->DrawRectangle(r, nullptr, 1.5f, c ? nullptr : nullptr);
    // DrawRectangle needs brush — use FillRectangle for simplicity
    ID2D1SolidColorBrush* brush = nullptr;
    m_rt->CreateSolidColorBrush(c, &brush);
    if (brush) {
        m_rt->DrawRectangle(r, brush, 1.5f);
        brush->Release();
    }
}

inline void Overlay::filled_rect(float x, float y, float w, float h, D2D1_COLOR_F c) {
    ID2D1SolidColorBrush* brush = nullptr;
    m_rt->CreateSolidColorBrush(c, &brush);
    if (brush) {
        m_rt->FillRectangle(D2D1::RectF(x, y, x + w, y + h), brush);
        brush->Release();
    }
}

inline void Overlay::text(const wchar_t* s, float x, float y, D2D1_COLOR_F c) {
    if (!m_fmt) return;
    ID2D1SolidColorBrush* brush = nullptr;
    m_rt->CreateSolidColorBrush(c, &brush);
    if (brush) {
        m_rt->DrawTextW(s, (UINT32)wcslen(s), m_fmt,
                        D2D1::RectF(x, y, x + 400, y + 20), brush);
        brush->Release();
    }
}

inline void Overlay::draw_button(const wchar_t* label, bool& flag, float x, float y) {
    D2D1_COLOR_F bg = flag ? D2D1::ColorF(0.2f, 0.7f, 0.2f, 0.9f)
                           : D2D1::ColorF(0.3f, 0.3f, 0.3f, 0.9f);
    filled_rect(x, y, 180, 22, bg);
    text(label, x + 6, y + 3, D2D1::ColorF(1, 1, 1, 1));

    POINT cp; GetCursorPos(&cp);
    ScreenToClient(m_hwnd, &cp);
    bool hover = cp.x >= x && cp.x <= x + 180 && cp.y >= y && cp.y <= y + 22;
    if (hover && (GetAsyncKeyState(VK_LBUTTON) & 0x8000)) {
        flag = !flag;
        while (GetAsyncKeyState(VK_LBUTTON) & 0x8000) Sleep(10);
    }
}

inline void Overlay::draw_slider(const wchar_t* label, float& val, float min, float max, float x, float y) {
    wchar_t buf[64];
    swprintf_s(buf, L"%s: %.1f", label, val);
    text(buf, x, y, D2D1::ColorF(1, 1, 1, 1));

    float track_x = x + 180;
    filled_rect(track_x, y + 6, 180, 6, D2D1::ColorF(0.25f, 0.25f, 0.25f, 1));

    float pct = (val - min) / (max - min);
    filled_rect(track_x, y + 6, 180 * pct, 6, D2D1::ColorF(0.2f, 0.6f, 1.0f, 1));

    POINT cp; GetCursorPos(&cp);
    ScreenToClient(m_hwnd, &cp);
    if (cp.y >= y && cp.y <= y + 18 && cp.x >= track_x && cp.x <= track_x + 180) {
        if (GetAsyncKeyState(VK_LBUTTON) & 0x8000) {
            float t = (float)(cp.x - track_x) / 180.0f;
            val = min + t * (max - min);
        }
    }
}

inline void Overlay::menu() {
    if (!m_menu_open) return;
    float x = 20, y = 20;

    filled_rect(x, y, 420, 280, D2D1::ColorF(0.05f, 0.05f, 0.05f, 0.85f));
    box(x, y, 420, 280, D2D1::ColorF(0.3f, 0.3f, 0.3f, 1));

    text(L"RobRunCheat", x + 10, y + 8, D2D1::ColorF(0.7f, 0.9f, 1.0f, 1));

    draw_button(L"ESP", m_cfg.esp, x + 10, y + 40);
    draw_button(L"Aimbot (RMB)", m_cfg.aimbot, x + 10, y + 68);
    draw_slider(L"FOV", m_cfg.fov, 20.0f, 600.0f, x + 10, y + 100);
    draw_slider(L"Smooth", m_cfg.smooth, 1.0f, 20.0f, x + 10, y + 126);

    draw_button(L"Box", m_cfg.draw_box, x + 10, y + 158);
    draw_button(L"Health", m_cfg.draw_health, x + 10, y + 186);
    draw_button(L"Distance", m_cfg.draw_dist, x + 10, y + 214);

    text(L"END = exit", x + 10, y + 250, D2D1::ColorF(0.7f, 0.7f, 0.7f, 1));
}