/* Windows: layered windows, menus, registry settings, and WebView2 (part of Windows 10/11) for music. */
#define COBJMACROS
#define CINTERFACE
#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <windowsx.h>
#include <ole2.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#undef RGB
#include "WebView2.h"
#include "pk.h"

struct PkWin {
    HWND h;
    int w, h_, pw, ph;
    PkPaint paint;
    PkEventFn ev;
    HDC dc;
    HBITMAP bmp;
    Img *surf;
    bool dirty, hand, tracking;
    struct PkWin *next;
};
static PkWin *wins;
static HINSTANCE inst;
static UINT dpi = 96;
static wchar_t reg_root[200], app_title[100], data_dir[MAX_PATH + 60];
static void (*step_fn)(double);
static double last_step;
static bool stepping;
static HWND timer_wnd;

static wchar_t *wide(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = malloc((size_t)n * sizeof *w);
    MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}
static void narrow(const wchar_t *w, char *out, int size) {
    if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, out, size, NULL, NULL) && size) {
        /* too long: cut at a whole character */
        int n = (int)wcslen(w);
        while (n > 0 && WideCharToMultiByte(CP_UTF8, 0, w, n, NULL, 0, NULL, NULL) >= size) n--;
        out[WideCharToMultiByte(CP_UTF8, 0, w, n, out, size - 1, NULL, NULL)] = 0;
    }
}

double pk_scale(void) { return dpi / 96.0; }
double pk_now(void) {
    static LARGE_INTEGER f;
    LARGE_INTEGER t;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart / (double)f.QuadPart;
}
Rect pk_workarea(void) {
    RECT r;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0);
    double s = pk_scale();
    return (Rect){r.left / s, r.top / s, (r.right - r.left) / s, (r.bottom - r.top) / s};
}
Pt pk_cursor(void) {
    POINT p = {0, 0};
    GetCursorPos(&p);
    return (Pt){p.x / pk_scale(), p.y / pk_scale()};
}
void pk_beep(void) { MessageBeep(MB_OK); }
int pk_double_click_ms(void) { return (int)GetDoubleClickTime(); }

/* ------------------------------------------------------------------ pet windows */
static void make_bitmap(PkWin *w) {
    if (w->surf) { plutovg_surface_destroy(w->surf); DeleteDC(w->dc); DeleteObject(w->bmp); }
    w->pw = (int)ceil(w->w * pk_scale());
    w->ph = (int)ceil(w->h_ * pk_scale());
    BITMAPINFO bi = {{sizeof(BITMAPINFOHEADER), w->pw, -w->ph, 1, 32, BI_RGB, 0, 0, 0, 0, 0}, {{0}}};
    void *bits = NULL;
    w->dc = CreateCompatibleDC(NULL);
    w->bmp = CreateDIBSection(w->dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    SelectObject(w->dc, w->bmp);
    w->surf = plutovg_surface_create_for_data(bits, w->pw, w->ph, w->pw * 4);
    w->dirty = true;
}
static void present(PkWin *w) {
    w->dirty = false;
    memset(plutovg_surface_get_data(w->surf), 0, (size_t)w->pw * 4 * (size_t)w->ph);
    Cv *c = plutovg_canvas_create(w->surf);
    plutovg_canvas_scale(c, (float)pk_scale(), (float)pk_scale());
    w->paint(c);
    plutovg_canvas_destroy(c);
    GdiFlush();
    SIZE sz = {w->pw, w->ph};
    POINT src = {0, 0};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(w->h, NULL, NULL, &sz, w->dc, &src, 0, &bf, ULW_ALPHA);
}
static void send_event(PkWin *w, PkEvType t, LPARAM lp) {
    if (!w->ev) return;
    POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}, g = p;
    ClientToScreen(w->h, &g);
    double s = pk_scale();
    PkEvent e = {t, p.x / s, p.y / s, g.x / s, g.y / s};
    w->ev(&e);
}
static void on_dpi(UINT now) {
    if (now == dpi || !now) return;
    dpi = now;
    for (PkWin *w = wins; w; w = w->next) make_bitmap(w);
}
static LRESULT CALLBACK pet_proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    PkWin *w = (PkWin *)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (w) switch (m) {
    case WM_LBUTTONDOWN: SetCapture(h); send_event(w, PK_DOWN, lp); return 0;
    case WM_LBUTTONDBLCLK: SetCapture(h); send_event(w, PK_DOUBLE, lp); return 0;
    case WM_LBUTTONUP: send_event(w, PK_UP, lp); ReleaseCapture(); return 0;
    case WM_RBUTTONUP: send_event(w, PK_MENU, lp); return 0;
    case WM_MOUSEMOVE:
        if (!w->tracking) {
            TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0};
            w->tracking = TrackMouseEvent(&t) != 0;
        }
        send_event(w, PK_MOVE, lp);
        return 0;
    case WM_MOUSELEAVE: w->tracking = false; send_event(w, PK_LEAVE, 0); return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_SETCURSOR: SetCursor(LoadCursorW(NULL, (LPCWSTR)(w->hand ? IDC_HAND : IDC_ARROW))); return TRUE;
    case WM_DISPLAYCHANGE: on_dpi(GetDpiForSystem()); return 0;
    case WM_CLOSE: pk_quit(); return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}
PkWin *pk_win_new(const char *title, int w, int h, bool through, PkPaint paint, PkEventFn ev) {
    static bool reg;
    if (!reg) {
        WNDCLASSW wc = {CS_DBLCLKS, pet_proc, 0, 0, inst, LoadIconW(inst, MAKEINTRESOURCEW(1)), NULL, NULL, NULL, L"PetkitPet"};
        RegisterClassW(&wc);
        reg = true;
    }
    PkWin *p = calloc(1, sizeof *p);
    p->w = w; p->h_ = h; p->paint = paint; p->ev = ev;
    wchar_t *t = wide(title);
    p->h = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | (through ? WS_EX_TRANSPARENT : 0),
                           L"PetkitPet", t, WS_POPUP, 0, 0, 10, 10, NULL, NULL, inst, NULL);
    free(t);
    SetWindowLongPtrW(p->h, GWLP_USERDATA, (LONG_PTR)p);
    make_bitmap(p);
    p->next = wins;
    wins = p;
    return p;
}
void pk_win_move(PkWin *w, double x, double y) {
    double s = pk_scale();
    SetWindowPos(w->h, NULL, (int)lround(x * s), (int)lround(y * s), 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}
void pk_win_show(PkWin *w, bool show) {
    if (show) present(w);
    ShowWindow(w->h, show ? SW_SHOWNOACTIVATE : SW_HIDE);
}
bool pk_win_visible(PkWin *w) { return IsWindowVisible(w->h) != 0; }
void pk_win_raise(PkWin *w) { SetWindowPos(w->h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); }
void pk_win_redraw(PkWin *w) { w->dirty = true; }
void pk_win_hand(PkWin *w, bool hand) { w->hand = hand; }

/* ------------------------------------------------------------------ main loop */
static void do_step(void) {
    if (!step_fn || stepping) return;
    stepping = true;
    double t = pk_now(), dt = t - last_step;
    last_step = t;
    step_fn(dt);
    for (PkWin *w = wins; w; w = w->next) if (w->dirty && pk_win_visible(w)) present(w);
    stepping = false;
}
static LRESULT CALLBACK timer_proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_TIMER) { do_step(); return 0; }
    return DefWindowProcW(h, m, wp, lp);
}
void pk_run(void (*step)(double)) {
    step_fn = step;
    last_step = pk_now();
    WNDCLASSW wc = {0, timer_proc, 0, 0, inst, NULL, NULL, NULL, NULL, L"PetkitTimer"};
    RegisterClassW(&wc);
    timer_wnd = CreateWindowW(L"PetkitTimer", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, inst, NULL);
    SetTimer(timer_wnd, 1, 15, NULL);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    pk_web_close();
}
void pk_quit(void) { PostQuitMessage(0); }

/* ------------------------------------------------------------------ menu, questions */
static HMENU build_menu(PkMenu *m) {
    HMENU h = CreatePopupMenu();
    for (int i = 0; i < m->n; i++) {
        wchar_t *l = wide(m->it[i].label);
        if (m->it[i].kind == PK_SEP) AppendMenuW(h, MF_SEPARATOR, 0, NULL);
        else if (m->it[i].kind == PK_SUB) AppendMenuW(h, MF_POPUP, (UINT_PTR)build_menu(m->it[i].sub), l);
        else AppendMenuW(h, MF_STRING | (m->it[i].on ? MF_CHECKED : 0) | (m->it[i].id ? 0 : MF_GRAYED), (UINT_PTR)m->it[i].id, l);
        free(l);
    }
    return h;
}
int pk_menu_run(PkMenu *m, PkWin *w) {
    HMENU h = build_menu(m);
    pk_menu_free(m);
    POINT p;
    GetCursorPos(&p);
    SetForegroundWindow(w->h);          /* so that a click elsewhere closes the menu */
    int id = (int)TrackPopupMenu(h, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, p.x, p.y, 0, w->h, NULL);
    PostMessageW(w->h, WM_NULL, 0, 0);
    DestroyMenu(h);
    return id;
}
void pk_message(const char *title, const char *text) {
    wchar_t *t = wide(title), *x = wide(text);
    MessageBoxW(NULL, x, t, MB_OK | MB_ICONINFORMATION | MB_TOPMOST | MB_SETFOREGROUND);
    free(t); free(x);
}
static int ask_result;
static LRESULT CALLBACK ask_proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_COMMAND && (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL)) { ask_result = LOWORD(wp); return 0; }
    if (m == WM_CLOSE) { ask_result = IDCANCEL; return 0; }
    if (m == WM_CTLCOLORSTATIC) { SetBkMode((HDC)wp, TRANSPARENT); return (LRESULT)GetSysColorBrush(COLOR_WINDOW); }
    return DefWindowProcW(h, m, wp, lp);
}
bool pk_ask(const char *title, const char *prompt, char *text, int size) {
    WNDCLASSW wc = {0, ask_proc, 0, 0, inst, LoadIconW(inst, MAKEINTRESOURCEW(1)), LoadCursorW(NULL, (LPCWSTR)IDC_ARROW),
                    GetSysColorBrush(COLOR_WINDOW), NULL, L"PetkitAsk"};
    RegisterClassW(&wc);
    double s = pk_scale();
#define D(v) ((int)((v) * s))
    RECT r = {0, 0, D(470), D(190)}, a;
    AdjustWindowRectExForDpi(&r, WS_CAPTION | WS_SYSMENU, FALSE, 0, dpi);
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &a, 0);
    int W = r.right - r.left, H = r.bottom - r.top;
    wchar_t *t = wide(title), *p = wide(prompt), *v = wide(text);
    HWND h = CreateWindowExW(WS_EX_TOPMOST | WS_EX_CONTROLPARENT, L"PetkitAsk", t, WS_CAPTION | WS_SYSMENU,
                             (a.left + a.right - W) / 2, (a.top + a.bottom - H) / 2, W, H, NULL, NULL, inst, NULL);
    NONCLIENTMETRICSW nm = {sizeof nm};
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof nm, &nm, 0, dpi);
    HFONT f = CreateFontIndirectW(&nm.lfMessageFont);
    HWND c[4];
    c[0] = CreateWindowExW(0, L"STATIC", p, WS_CHILD | WS_VISIBLE | SS_NOPREFIX, D(16), D(12), D(438), D(88), h, NULL, inst, NULL);
    c[1] = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", v, WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                           D(16), D(104), D(438), D(26), h, (HMENU)100, inst, NULL);
    c[2] = CreateWindowExW(0, L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                           D(270), D(146), D(88), D(28), h, (HMENU)IDOK, inst, NULL);
    c[3] = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                           D(366), D(146), D(88), D(28), h, (HMENU)IDCANCEL, inst, NULL);
#undef D
    for (int i = 0; i < 4; i++) SendMessageW(c[i], WM_SETFONT, (WPARAM)f, TRUE);
    SendMessageW(c[1], EM_SETLIMITTEXT, (WPARAM)(size / 3), 0);
    SendMessageW(c[1], EM_SETSEL, 0, -1);
    ShowWindow(h, SW_SHOW);
    SetForegroundWindow(h);
    SetFocus(c[1]);
    ask_result = 0;
    MSG msg;
    while (!ask_result) {
        if (GetMessageW(&msg, NULL, 0, 0) <= 0) { PostQuitMessage(0); break; }
        if (!IsDialogMessageW(h, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    bool ok = ask_result == IDOK;
    if (ok) {
        int n = GetWindowTextLengthW(c[1]) + 1;
        wchar_t *x = malloc((size_t)n * sizeof *x);
        GetWindowTextW(c[1], x, n);
        narrow(x, text, size);
        free(x);
    }
    DestroyWindow(h);
    DeleteObject(f);
    free(t); free(p); free(v);
    return ok;
}

/* ------------------------------------------------------------------ settings
 * The same registry values the Python versions used, so people keep their playlist and progress. */
static void split_key(const char *key, wchar_t *path, wchar_t *name) {
    wchar_t *k = wide(key), *cut = wcsrchr(k, L'/');
    if (cut) { *cut = 0; swprintf(path, 300, L"%ls\\%ls", reg_root, k); wcscpy(name, cut + 1); }
    else { wcscpy(path, reg_root); wcscpy(name, k); }
    free(k);
}
void pk_get_str(const char *key, const char *def, char *out, int size) {
    wchar_t path[300], name[100], v[2100];
    DWORD n = sizeof v, type = 0;
    split_key(key, path, name);
    if (!RegGetValueW(HKEY_CURRENT_USER, path, name, RRF_RT_REG_SZ | RRF_RT_REG_DWORD, &type, v, &n)) {
        if (type == REG_DWORD) snprintf(out, (size_t)size, "%ld", (long)*(DWORD *)v);
        else narrow(v, out, size);
    } else snprintf(out, (size_t)size, "%s", def);
}
int pk_get_int(const char *key, int def) {
    char d[20], v[40];
    snprintf(d, sizeof d, "%d", def);
    pk_get_str(key, d, v, sizeof v);
    return atoi(v);
}
void pk_set_str(const char *key, const char *s) {
    wchar_t path[300], name[100], *v = wide(s);
    split_key(key, path, name);
    RegSetKeyValueW(HKEY_CURRENT_USER, path, name, REG_SZ, v, (DWORD)((wcslen(v) + 1) * 2));
    free(v);
}
void pk_set_int(const char *key, int i) {
    wchar_t path[300], name[100];
    DWORD d = (DWORD)i;
    split_key(key, path, name);
    RegSetKeyValueW(HKEY_CURRENT_USER, path, name, REG_DWORD, &d, sizeof d);
}

bool pk_init(const char *org, const char *app, const char *title) {
    inst = GetModuleHandleW(NULL);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (AttachConsole(ATTACH_PARENT_PROCESS) && GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) == FILE_TYPE_CHAR) freopen("CONOUT$", "w", stdout);
    OleInitialize(NULL);
    dpi = GetDpiForSystem();
    wchar_t *o = wide(org), *a = wide(app), *t = wide(title), base[MAX_PATH];
    swprintf(reg_root, 200, L"Software\\%ls\\%ls", o, a);
    swprintf(app_title, 100, L"%ls", t);
    SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, base);
    swprintf(data_dir, MAX_PATH + 60, L"%ls\\%ls\\%ls\\web", base, o, a);
    free(o); free(a); free(t);
    return true;
}

/* ------------------------------------------------------------------ WebView2 */
#define PAGE L"https://petplayer.example/player"
static HWND web_wnd;
static ICoreWebView2Environment *web_env;
static ICoreWebView2Controller *web_ctl;
static ICoreWebView2 *web;
static wchar_t *web_script, *web_next;
static char *web_html;
static bool web_silent, web_failed, web_shown;
static void (*web_msg)(const char *);
static const IID IID_WV8 = {0xE9632730, 0x6E1E, 0x43AB, {0xB7, 0xB8, 0x7B, 0x2C, 0x9E, 0x62, 0xE0, 0x94}};

/* All the callbacks live as long as the program, so they need no reference counts. */
static HRESULT STDMETHODCALLTYPE cb_query(void *self, REFIID id, void **out) { (void)id; *out = self; return S_OK; }
static ULONG STDMETHODCALLTYPE cb_ref(void *self) { (void)self; return 1; }
#define CALLBACK_OBJECT(type, name, fn) \
    static type##Vtbl name##_vt = {(void *)cb_query, (void *)cb_ref, (void *)cb_ref, fn}; static type name = {&name##_vt}

/* Closed, the player is moved far off the screen and taken off the taskbar rather than hidden:
 * browsers stop the video of hidden pages, and on some sites the sound with it. */
static RECT web_home;
static void web_away(void) {
    if (web_shown) GetWindowRect(web_wnd, &web_home);
    web_shown = false;
    ShowWindow(web_wnd, SW_HIDE);
    SetWindowLongPtrW(web_wnd, GWL_EXSTYLE, WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE);
    SetWindowPos(web_wnd, HWND_BOTTOM, -32000, -32000, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    ShowWindow(web_wnd, SW_SHOWNOACTIVATE);
}
static void web_fit(void) {
    RECT r;
    GetClientRect(web_wnd, &r);
    if (web_ctl) ICoreWebView2Controller_put_Bounds(web_ctl, r);
}
static LRESULT CALLBACK web_proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_CLOSE) { if (IsZoomed(h) || IsIconic(h)) ShowWindow(h, SW_RESTORE); web_away(); return 0; }      /* the music goes on */
    if (m == WM_SIZE) web_fit();
    if (m == WM_MOVE && web_ctl) ICoreWebView2Controller_NotifyParentWindowPositionChanged(web_ctl);
    if (m == WM_SETFOCUS && web_ctl) ICoreWebView2Controller_MoveFocus(web_ctl, COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
    return DefWindowProcW(h, m, wp, lp);
}
static HRESULT STDMETHODCALLTYPE got_message(ICoreWebView2WebMessageReceivedEventHandler *s, ICoreWebView2 *v,
                                             ICoreWebView2WebMessageReceivedEventArgs *a) {
    (void)s; (void)v;
    LPWSTR t = NULL;
    if (SUCCEEDED(ICoreWebView2WebMessageReceivedEventArgs_TryGetWebMessageAsString(a, &t)) && t) {
        char buf[1400];
        narrow(t, buf, sizeof buf);
        CoTaskMemFree(t);
        if (web_msg) web_msg(buf);
    }
    return S_OK;
}
CALLBACK_OBJECT(ICoreWebView2WebMessageReceivedEventHandler, message_cb, got_message);
/* links that would open another window stay in this one */
static HRESULT STDMETHODCALLTYPE got_window(ICoreWebView2NewWindowRequestedEventHandler *s, ICoreWebView2 *v,
                                            ICoreWebView2NewWindowRequestedEventArgs *a) {
    (void)s;
    LPWSTR u = NULL;
    BOOL user = FALSE;
    ICoreWebView2NewWindowRequestedEventArgs_get_IsUserInitiated(a, &user);
    ICoreWebView2NewWindowRequestedEventArgs_get_Uri(a, &u);
    ICoreWebView2NewWindowRequestedEventArgs_put_Handled(a, TRUE);
    if (user && u && !wcsncmp(u, L"http", 4)) ICoreWebView2_Navigate(v, u);
    CoTaskMemFree(u);
    return S_OK;
}
CALLBACK_OBJECT(ICoreWebView2NewWindowRequestedEventHandler, window_cb, got_window);
static HRESULT STDMETHODCALLTYPE got_request(ICoreWebView2WebResourceRequestedEventHandler *s, ICoreWebView2 *v,
                                             ICoreWebView2WebResourceRequestedEventArgs *a) {
    (void)s; (void)v;
    if (!web_html) return S_OK;
    IStream *st = SHCreateMemStream((const BYTE *)web_html, (UINT)strlen(web_html));
    ICoreWebView2WebResourceResponse *r = NULL;
    if (SUCCEEDED(ICoreWebView2Environment_CreateWebResourceResponse(web_env, st, 200, L"OK", L"Content-Type: text/html; charset=utf-8", &r))) {
        ICoreWebView2WebResourceRequestedEventArgs_put_Response(a, r);
        ICoreWebView2WebResourceResponse_Release(r);
    }
    if (st) IStream_Release(st);
    return S_OK;
}
CALLBACK_OBJECT(ICoreWebView2WebResourceRequestedEventHandler, request_cb, got_request);
static HRESULT STDMETHODCALLTYPE script_added(ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler *s, HRESULT hr, LPCWSTR id) {
    (void)s; (void)hr; (void)id;
    if (web && web_next) ICoreWebView2_Navigate(web, web_next);
    return S_OK;
}
CALLBACK_OBJECT(ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler, script_cb, script_added);
static HRESULT STDMETHODCALLTYPE got_controller(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *s, HRESULT hr, ICoreWebView2Controller *c) {
    (void)s;
    if (FAILED(hr) || !c) { web_failed = true; return S_OK; }
    if (!web_wnd) { ICoreWebView2Controller_Close(c); return S_OK; }        /* turned off meanwhile */
    web_ctl = c;
    ICoreWebView2Controller_AddRef(c);
    ICoreWebView2Controller_get_CoreWebView2(c, &web);
    ICoreWebView2Settings *set = NULL;
    ICoreWebView2_get_Settings(web, &set);
    if (set) { ICoreWebView2Settings_put_IsStatusBarEnabled(set, FALSE); ICoreWebView2Settings_Release(set); }
    ICoreWebView2_8 *w8 = NULL;
    if (web_silent && SUCCEEDED(ICoreWebView2_QueryInterface(web, &IID_WV8, (void **)&w8)) && w8) {
        ICoreWebView2_8_put_IsMuted(w8, TRUE);
        ICoreWebView2_8_Release(w8);
    }
    EventRegistrationToken t;
    ICoreWebView2_add_WebMessageReceived(web, &message_cb, &t);
    ICoreWebView2_add_NewWindowRequested(web, &window_cb, &t);
    ICoreWebView2_AddWebResourceRequestedFilter(web, L"https://petplayer.example/*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
    ICoreWebView2_add_WebResourceRequested(web, &request_cb, &t);
    ICoreWebView2Controller_put_IsVisible(c, TRUE);     /* stays "visible" so pages keep playing while the window is hidden */
    web_fit();
    ICoreWebView2_AddScriptToExecuteOnDocumentCreated(web, web_script, &script_cb);
    return S_OK;
}
CALLBACK_OBJECT(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler, controller_cb, got_controller);
static HRESULT STDMETHODCALLTYPE got_env(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *s, HRESULT hr, ICoreWebView2Environment *e) {
    (void)s;
    if (FAILED(hr) || !e) { web_failed = true; return S_OK; }
    if (web_env) ICoreWebView2Environment_Release(web_env);
    web_env = e;
    ICoreWebView2Environment_AddRef(e);
    if (web_wnd) ICoreWebView2Environment_CreateCoreWebView2Controller(e, web_wnd, &controller_cb);
    return S_OK;
}
CALLBACK_OBJECT(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, env_cb, got_env);

typedef HRESULT(STDAPICALLTYPE *CreateEnv)(PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions *, ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *);
bool pk_web_open(const char *title, const char *script, void (*msg)(const char *), const char **err) {
    static CreateEnv create;
    if (!create) {
        wchar_t path[MAX_PATH + 30];
        GetModuleFileNameW(NULL, path, MAX_PATH);
        PathRemoveFileSpecW(path);
        wcscat(path, L"\\WebView2Loader.dll");
        HMODULE m = LoadLibraryW(path);
        if (m) create = (CreateEnv)(void *)GetProcAddress(m, "CreateCoreWebView2EnvironmentWithOptions");
        SetEnvironmentVariableW(L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS",
                                L"--autoplay-policy=no-user-gesture-required --disable-background-timer-throttling "
                                L"--disable-renderer-backgrounding --disable-backgrounding-occluded-windows "
                                L"--disable-features=CalculateNativeWinOcclusion");
    }
    if (!create) { *err = "WebView2Loader.dll is missing"; return false; }
    WNDCLASSW wc = {0, web_proc, 0, 0, inst, LoadIconW(inst, MAKEINTRESOURCEW(1)), LoadCursorW(NULL, (LPCWSTR)IDC_ARROW),
                    GetSysColorBrush(COLOR_WINDOW), NULL, L"PetkitWeb"};
    RegisterClassW(&wc);
    wchar_t *t = wide(title), full[220];
    swprintf(full, 220, L"%ls - %ls", app_title, t);
    free(t);
    double s = pk_scale();
    web_wnd = CreateWindowExW(0, L"PetkitWeb", full, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, (int)(960 * s), (int)(620 * s),
                              NULL, NULL, inst, NULL);
    GetWindowRect(web_wnd, &web_home);
    web_shown = false;
    web_away();
    web_msg = msg;
    free(web_script);
    web_script = wide(script);
    web_failed = false;
    HRESULT hr = create(NULL, data_dir, NULL, &env_cb);
    if (FAILED(hr)) {
        DestroyWindow(web_wnd);
        web_wnd = NULL;
        *err = "Microsoft Edge WebView2 is not installed";
        return false;
    }
    return true;
}
static void web_navigate(const wchar_t *u) {
    free(web_next);
    web_next = _wcsdup(u);
    if (web) ICoreWebView2_Navigate(web, web_next);
}
void pk_web_go(const char *url) { wchar_t *u = wide(url); web_navigate(u); free(u); }
void pk_web_page(const char *html) {
    free(web_html);
    web_html = _strdup(html);
    static int n;
    wchar_t u[80];
    swprintf(u, 80, PAGE L"?%d", ++n);
    web_navigate(u);
}
void pk_web_js(const char *code) {
    if (!web) return;
    wchar_t *c = wide(code);
    ICoreWebView2_ExecuteScript(web, c, NULL);
    free(c);
}
void pk_web_show(bool show) {
    if (!web_wnd) return;
    if (!show) { if (web_shown) web_away(); return; }
    if (!web_shown) {
        ShowWindow(web_wnd, SW_HIDE);
        SetWindowLongPtrW(web_wnd, GWL_EXSTYLE, 0);
        SetWindowPos(web_wnd, HWND_TOP, web_home.left, web_home.top, 0, 0, SWP_NOSIZE);
        web_shown = true;
    }
    ShowWindow(web_wnd, IsIconic(web_wnd) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(web_wnd);
    web_fit();
}
bool pk_web_visible(void) { return web_wnd && web_shown; }
void pk_web_silence(bool on) { web_silent = on; }
void pk_web_close(void) {
    if (web) { ICoreWebView2_Release(web); web = NULL; }
    if (web_ctl) { ICoreWebView2Controller_Close(web_ctl); ICoreWebView2Controller_Release(web_ctl); web_ctl = NULL; }
    if (web_wnd) { DestroyWindow(web_wnd); web_wnd = NULL; }
}
