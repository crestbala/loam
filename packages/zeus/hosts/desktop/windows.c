/* windows.c — the Win64 (x86_64 Windows) present for Zeus, built on the Win32 API:
   GDI fills and text, and the user32 message loop. Fill + text only, like linux.c; no
   native widgets. Linked on Windows GUI builds (`loam --target=native` on Windows).
   The same engine entry points as the other desktop hosts. */
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "zeus_host.h"

static HWND g_wnd;
/* The device context the draw callbacks paint into: set while a frame is painted. */
static HDC g_dc;
/* The DC brush, whose colour each fill sets. */
static HBRUSH g_brush;

/* A 0xRRGGBB colour as a COLORREF (0x00BBGGRR). */
static COLORREF windows_colour(int64_t rgb) {
    return RGB((int)((rgb >> 16) & 255), (int)((rgb >> 8) & 255), (int)(rgb & 255));
}

static void windows_fill(void *ctx, int64_t x, int64_t y, int64_t w, int64_t h,
                         int64_t rgb, int64_t radius) {
    RECT r;
    (void)ctx;
    (void)radius;
    if (!g_dc) return;
    SetDCBrushColor(g_dc, windows_colour(rgb));
    r.left = (LONG)x;
    r.top = (LONG)y;
    r.right = (LONG)(x + w);
    r.bottom = (LONG)(y + h);
    FillRect(g_dc, &r, g_brush);
}

static void windows_text(void *ctx, int64_t x, int64_t y, const char *s,
                         int64_t rgb, int64_t font) {
    (void)ctx;
    (void)font;
    if (!g_dc || !s) return;
    SetTextColor(g_dc, windows_colour(rgb));
    TextOutA(g_dc, (int)x, (int)y, s, (int)strlen(s));
}

/* Paint one frame into `dc`: the engine calls the draw callbacks above. */
static void windows_paint_into(HDC dc) {
    HDC saved = g_dc;
    g_dc = dc;
    SelectObject(dc, g_brush);
    SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(dc, TRANSPARENT);
    loam_zeus_engine_host_paint();
    g_dc = saved;
}

/* Paint outside WM_PAINT, as the other hosts do on a timer step. */
static void windows_present(void) {
    HDC dc;
    if (!g_wnd) return;
    dc = GetDC(g_wnd);
    windows_paint_into(dc);
    ReleaseDC(g_wnd, dc);
}

static void windows_redraw(void) {
    if (g_wnd) InvalidateRect(g_wnd, NULL, FALSE);
}

static void windows_apply_title(const char *t) {
    if (g_wnd && t && t[0]) SetWindowTextA(g_wnd, t);
}

/* A typed character as the X11 keysym the engine maps: Return, Tab, Backspace and
   Escape are the four control keys it handles; a printable ASCII character is its
   own code. Anything else is not a key the engine takes. */
static int32_t windows_keysym(unsigned int ch) {
    if (ch == 13) return 65293;
    if (ch == 9) return 65289;
    if (ch == 8) return 65288;
    if (ch == 27) return 65307;
    if (ch >= 32 && ch < 127) return (int32_t)ch;
    return 0;
}

static LRESULT CALLBACK windows_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        windows_paint_into(dc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_SIZE:
        zeus_set_window_size((int64_t)LOWORD(lp), (int64_t)HIWORD(lp));
        windows_present();
        return 0;
    case WM_LBUTTONDOWN:
        loam_zeus_engine_x11_button(1, (short)LOWORD(lp), (short)HIWORD(lp));
        return 0;
    case WM_MBUTTONDOWN:
        loam_zeus_engine_x11_button(2, (short)LOWORD(lp), (short)HIWORD(lp));
        return 0;
    case WM_RBUTTONDOWN:
        loam_zeus_engine_x11_button(3, (short)LOWORD(lp), (short)HIWORD(lp));
        return 0;
    case WM_MOUSEWHEEL: {
        /* Wheel up is button 4 and wheel down is button 5, as on X11. The position
           arrives in screen coordinates. */
        POINT p;
        int delta = (short)HIWORD(wp);
        p.x = (short)LOWORD(lp);
        p.y = (short)HIWORD(lp);
        ScreenToClient(hwnd, &p);
        loam_zeus_engine_x11_button(delta > 0 ? 4 : 5, p.x, p.y);
        return 0;
    }
    case WM_MOUSEMOVE:
        loam_zeus_engine_hover((short)LOWORD(lp), (short)HIWORD(lp));
        return 0;
    case WM_CHAR: {
        int32_t ks = windows_keysym((unsigned int)wp);
        if (ks) loam_zeus_engine_x11_key(ks);
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static void windows_run(void) {
    WNDCLASSEXA wc;
    RECT rc;
    MSG msg;
    if (g_wnd) return;
    memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = windows_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = "ZeusWindow";
    if (!RegisterClassExA(&wc)) {
        fprintf(stderr, "loam: cannot register the Zeus window class\n");
        return;
    }
    /* The window is sized for its client area, not its frame. */
    rc.left = 0;
    rc.top = 0;
    rc.right = (LONG)zeus_window_width();
    rc.bottom = (LONG)zeus_window_height();
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    g_brush = (HBRUSH)GetStockObject(DC_BRUSH);
    g_wnd = CreateWindowExA(0, "ZeusWindow", "Zeus", WS_OVERLAPPEDWINDOW,
                            CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top,
                            NULL, NULL, wc.hInstance, NULL);
    if (!g_wnd) {
        fprintf(stderr, "loam: cannot create the Zeus window\n");
        return;
    }
    zeus_set_title_hook(windows_apply_title);
    ShowWindow(g_wnd, SW_SHOW);
    zeus_window_opened();
    for (;;) {
        int timeout_ms = loam_zeus_engine_poll_timeout_ms();
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) goto done;
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (timeout_ms != 0) {
            /* Wait for input or for the next frame, as the Linux host polls its socket. */
            DWORD r = MsgWaitForMultipleObjects(0, NULL, FALSE, (DWORD)timeout_ms, QS_ALLINPUT);
            if (r == WAIT_TIMEOUT) {
                loam_zeus_engine_step_dt(17);
                windows_present();
            } else if (r == WAIT_FAILED) {
                break;
            }
            continue;
        }
        if (loam_zeus_engine_step_dt(17)) windows_present();
    }
done:
    g_wnd = NULL;
}

__attribute__((constructor))
static void zeus_windows_register(void) {
    ZeusDraw d = {0};
    d.fill = windows_fill;
    d.text = windows_text;
    zeus_bind_draw(d);
    zeus_set_platform(windows_run, NULL, windows_redraw);
}

#endif /* _WIN32 */
