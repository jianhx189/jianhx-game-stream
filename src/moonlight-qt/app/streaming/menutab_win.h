#pragma once
#include <SDL_events.h>
#include <SDL_syswm.h>

// Owned by the SDL window. Windows removes it from view with its owner and
// routes clicks inside the small tab to this window instead of the game.
class StreamMenuTab {
public:
    explicit StreamMenuTab(SDL_Window *window, bool enabled) {
        SDL_SysWMinfo info{};
        SDL_VERSION(&info.version);
        if (!enabled || !SDL_GetWindowWMInfo(window, &info) || info.subsystem != SDL_SYSWM_WINDOWS) return;
        WNDCLASSW wc{};
        wc.lpfnWndProc = procedure;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        wc.lpszClassName = L"MiniStreamSessionMenuTab";
        if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return;
        handle = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName,
                                 L"MiniStream 串流菜单", WS_POPUP, 0, 0, 0, 0,
                                 info.info.win.window, nullptr, wc.hInstance, nullptr);
        update(false);
    }
    ~StreamMenuTab() { if (handle) DestroyWindow(handle); }
    void update(bool menuOpen) {
        if (!handle) return;
        HWND owner = GetWindow(handle, GW_OWNER);
        if (!owner || menuOpen || IsIconic(owner) || GetForegroundWindow() != owner) {
            ShowWindow(handle, SW_HIDE);
            return;
        }
        RECT bounds{};
        POINT origin{};
        if (!GetClientRect(owner, &bounds) || !ClientToScreen(owner, &origin)) return;
        HDC dc = GetDC(owner);
        int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
        if (dc) ReleaseDC(owner, dc);
        using WindowDpi = UINT (WINAPI *)(HWND);
        static auto queryDpi = reinterpret_cast<WindowDpi>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
        if (queryDpi && queryDpi(owner)) dpi = queryDpi(owner);
        int width = MulDiv(32, dpi, 96), height = MulDiv(56, dpi, 96);
        if (shapeWidth != width) {
            const auto shape = CreateRoundRectRgn(-width/2, 0, width+1, height+1, width, width);
            if (shape && !SetWindowRgn(handle, shape, FALSE)) DeleteObject(shape);
            else if (shape) shapeWidth = width;
        }
        SetWindowPos(handle, HWND_TOP, origin.x, origin.y + (bounds.bottom-height)/2,
                     width, height, SWP_SHOWWINDOW | SWP_NOACTIVATE);
    }
    static constexpr int openEvent = 106;
private:
    HWND handle = nullptr;
    int shapeWidth = 0;
    static LRESULT CALLBACK procedure(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
        if (msg == WM_LBUTTONUP) {
            SDL_Event event{};
            event.type = SDL_USEREVENT;
            event.user.code = openEvent;
            SDL_PushEvent(&event);
            return 0;
        }
        if (msg == WM_PAINT) {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd, &ps);
            RECT rect{};
            GetClientRect(hwnd, &rect);
            const int w = rect.right, mid = rect.bottom/2, step = w/5;
            auto brush = (HBRUSH)GetStockObject(DC_BRUSH);
            SetDCBrushColor(dc, RGB(26, 39, 61));
            FillRect(dc, &rect, brush);
            const int lineWidth = (w+15)/16, r = w/10;
            for (int n = -1; n <= 1; ++n) {
                const int y = mid + n*step, x = n == 0 ? w*3/5 : w*2/5;
                SetDCBrushColor(dc, RGB(207, 225, 252));
                RECT line{w/4, y, w*3/4, y + lineWidth};
                FillRect(dc, &line, brush);
                RECT knob{x-r/2, y-r+1, x+r/2+1, y+r+1};
                SetDCBrushColor(dc, RGB(131, 192, 255));
                FillRect(dc, &knob, brush);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
};
