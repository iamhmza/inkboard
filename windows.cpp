#define NOMINMAX
#define UNICODE
#define _UNICODE
// clang-format off
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <gdiplus.h>
// clang-format on
#include <cmath>
#include <algorithm>
#include <array>
using namespace Gdiplus;

extern "C" int ink_confirm();

namespace {
struct Event {
    int kind, x, y, value;
};
static_assert(sizeof(Point) == 8 && sizeof(Event) == 16, "Blood ABI");
struct Surface {
    HDC dc{};
    HBITMAP bitmap{};
    HGDIOBJ old{};
    bool init(HDC src, int w, int h) {
        dc = CreateCompatibleDC(src);
        bitmap = CreateCompatibleBitmap(src, w, h);
        if (!dc || !bitmap)
            return false;
        old = SelectObject(dc, bitmap);
        return old != nullptr;
    }
    void close() {
        if (old)
            SelectObject(dc, old);
        if (bitmap)
            DeleteObject(bitmap);
        if (dc)
            DeleteDC(dc);
        *this = {};
    }
};
Surface original, canvas, frame;
Bitmap *snapshot;
ULONG_PTR token;
int w, h, scale, barX, barY, barWidth;
HWND window;
HCURSOR cursor;
Event pending;
bool active, minimized, hasInk, requested, quitting, modal, hotkey;
NOTIFYICONDATAW icon{};
const UINT trayMessage = WM_APP + 1;
const UINT openMessage = WM_APP + 2;
const UINT shortcutsMessage = WM_APP + 3;
#include "shortcuts.h"

UINT taskbarCreated;
const wchar_t *toast;
const CLSID pngEncoder = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0, 0, 0xf8, 0x1e, 0xf3, 0x2e}};
void warn(const wchar_t *text) {
    MessageBoxW(window, text, L"Inkboard", MB_OK | MB_ICONERROR | MB_TOPMOST);
}
void notice(const wchar_t *text) {
    toast = text;
    SetTimer(window, 1, 1600, nullptr);
}
// Create a standard per-user Startup shortcut. Never replace a different shortcut.
enum class Startup {
    Missing,
    Installed,
    Conflict
};
struct StartupLink {
    wchar_t path[MAX_PATH]{};
    wchar_t target[MAX_PATH]{};
    IShellLinkW *link = nullptr;
    IPersistFile *file = nullptr;
    Startup state = Startup::Conflict;

    explicit StartupLink(const wchar_t *folder) {
        DWORD n = GetModuleFileNameW(nullptr, target, MAX_PATH);
        if (!folder || !n || n >= MAX_PATH ||
            _snwprintf_s(path, MAX_PATH, _TRUNCATE, L"%s\\Inkboard.lnk", folder) < 0 ||
            FAILED(
                CoCreateInstance(__uuidof(ShellLink), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))) ||
            FAILED(link->QueryInterface(IID_PPV_ARGS(&file))))
            return;
        if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) {
            if (GetLastError() == ERROR_FILE_NOT_FOUND)
                state = Startup::Missing;
            return;
        }
        wchar_t current[MAX_PATH]{}, args[MAX_PATH]{};
        if (SUCCEEDED(file->Load(path, STGM_READ)) &&
            SUCCEEDED(link->GetPath(current, MAX_PATH, nullptr, SLGP_RAWPATH)) &&
            SUCCEEDED(link->GetArguments(args, MAX_PATH)) && !_wcsicmp(current, target) &&
            !wcscmp(args, L"--tray"))
            state = Startup::Installed;
    }
    ~StartupLink() {
        if (file)
            file->Release();
        if (link)
            link->Release();
    }
    bool toggle() {
        if (state == Startup::Installed)
            return DeleteFileW(path) != 0;
        if (state != Startup::Missing || GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES)
            return false;
        return SUCCEEDED(link->SetPath(target)) && SUCCEEDED(link->SetArguments(L"--tray")) &&
               SUCCEEDED(link->SetDescription(L"Start Inkboard in the notification area")) &&
               SUCCEEDED(file->Save(path, TRUE));
    }
};

void showBoard() {
    ShowWindow(window, SW_SHOW);
    SetForegroundWindow(window);
    SetFocus(window);
}
void activate() {
    if (modal || quitting)
        return;
    if (!active)
        requested = true;
    else if (minimized) {
        minimized = false;
        showBoard();
    } else
        showBoard();
}
void requestQuit() {
    if (modal || (minimized && hasInk && !ink_confirm()))
        return;
    quitting = true;
}
void popup() {
    wchar_t folder[MAX_PATH]{};
    StartupLink startup(
        SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_STARTUP, nullptr, SHGFP_TYPE_CURRENT, folder)) ? folder
                                                                                                 : nullptr);
    HMENU menu = CreatePopupMenu();
    wchar_t caption[128]{};
    swprintf_s(caption, L"%s\t%s", minimized ? L"Resume drawing" : L"Capture screen",
               hotkey ? KeyText(keys[0]).text : L"");
    AppendMenuW(menu, MF_STRING, 1, caption);
    SetMenuDefaultItem(menu, 1, FALSE);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 4, L"Keyboard shortcuts...");
    AppendMenuW(menu, MF_STRING | (startup.state == Startup::Installed ? MF_CHECKED : 0), 3,
                L"Start with Windows");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 2, L"Quit Inkboard");
    POINT p;
    GetCursorPos(&p);
    SetForegroundWindow(window);
    int cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, window, nullptr);
    DestroyMenu(menu);
    PostMessageW(window, WM_NULL, 0, 0);
    if (cmd == 1)
        activate();
    if (cmd == 2)
        requestQuit();
    if (cmd == 4)
        editShortcuts();
    if (cmd == 3 && !startup.toggle())
        warn(L"Couldn't change startup. Check the Inkboard shortcut in your Windows Startup folder.");
}
LRESULT CALLBACK procedure(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ERASEBKGND)
        return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dst = BeginPaint(hwnd, &ps);
        if (active && frame.dc)
            BitBlt(dst, 0, 0, w, h, frame.dc, 0, 0, SRCCOPY);
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_SETCURSOR) {
        SetCursor(cursor);
        return TRUE;
    }
    if (msg == WM_CLOSE) {
        if (!active || minimized)
            requestQuit();
        else if (!modal)
            pending = {9};
        return 0;
    }
    if (msg == taskbarCreated && taskbarCreated) {
        Shell_NotifyIconW(NIM_ADD, &icon);
        return 0;
    }
    if (msg == openMessage || (msg == trayMessage && lp == WM_LBUTTONUP)) {
        activate();
        return 0;
    }
    if (msg == WM_HOTKEY && hotkey && wp == WPARAM(hotkeyId) && !modal) {
        if (active && !minimized)
            pending = {10};
        else
            activate();
        return 0;
    }
    if (!active || minimized) {
        if (!modal && msg == shortcutsMessage)
            editShortcuts();
        if (!modal && msg == trayMessage && lp == WM_RBUTTONUP)
            popup();
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    if (modal)
        return DefWindowProcW(hwnd, msg, wp, lp);
    int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
    switch (msg) {
    case WM_LBUTTONDOWN:
        SetCapture(hwnd);
        pending = {1, x, y};
        return 0;
    case WM_MOUSEMOVE:
        pending = {2, x, y};
        return 0;
    case WM_LBUTTONUP:
        if (GetCapture() == hwnd)
            ReleaseCapture();
        pending = {3, x, y};
        return 0;
    case WM_CAPTURECHANGED:
        pending = {6};
        return 0;
    case WM_MOUSEWHEEL:
        pending = {5, 0, 0, GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1 : -1};
        return 0;
    case WM_SYSKEYDOWN:
        if (wp == VK_F4 && (lp & (1LL << 29)))
            return DefWindowProcW(hwnd, msg, wp, lp);
        [[fallthrough]];
    case WM_KEYDOWN:
        if (lp & (1LL << 30))
            return 0;
        pending = {4, 0, 0, chord(wp)};
        return 0;
    case WM_TIMER:
        KillTimer(hwnd, 1);
        toast = nullptr;
        pending = {8};
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
void pump() {
    MSG msg;
    if (GetMessageW(&msg, nullptr, 0, 0) <= 0) {
        quitting = true;
        pending = {7};
        return;
    }
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
}
bool writePng(Surface &source, const wchar_t *name) {
    SelectObject(source.dc, source.old);
    bool ok;
    {
        Bitmap image(source.bitmap, nullptr);
        ok = image.GetLastStatus() == Ok && image.Save(name, &pngEncoder) == Ok;
    }
    SelectObject(source.dc, source.bitmap);
    return ok;
}
} // namespace

extern "C" void ink_bindings(int *out, size_t count) {
    if (count == keys.size())
        std::copy(keys.begin(), keys.end(), out);
}
extern "C" int ink_start(const int *initial, size_t count) {
    if (count != defaults.size())
        return 0;
    std::copy_n(initial, count, defaults.begin());
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    int argc = 0;
    auto args = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool settings = args && argc > 1 && wcscmp(args[1], L"--shortcuts") == 0;
    requested = !settings && !(args && argc > 1 && wcscmp(args[1], L"--tray") == 0);
    LocalFree(args);
    if (HWND other = FindWindowW(L"InkboardCanvas", L"Inkboard")) {
        if (requested || settings) {
            DWORD pid;
            GetWindowThreadProcessId(other, &pid);
            AllowSetForegroundWindow(pid);
            PostMessageW(other, settings ? shortcutsMessage : openMessage, 0, 0);
        }
        return 2;
    }
    GdiplusStartupInput input;
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)) ||
        GdiplusStartup(&token, &input, nullptr) != Ok)
        return 0;
    cursor = LoadCursorW(nullptr, IDC_CROSS);
    WNDCLASSW cls{};
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpfnWndProc = procedure;
    cls.lpszClassName = L"InkboardCanvas";
    cls.hIcon = LoadIconW(cls.hInstance, MAKEINTRESOURCEW(1));
    if (!cls.hIcon)
        cls.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    if (!RegisterClassW(&cls))
        return 0;
    window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, cls.lpszClassName, L"Inkboard", WS_POPUP, 0, 0,
                             1, 1, nullptr, nullptr, cls.hInstance, nullptr);
    if (!window) {
        warn(L"Couldn't open the drawing window.");
        return 0;
    }
    wchar_t folder[MAX_PATH]{}, local[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, local)) &&
        _snwprintf_s(folder, MAX_PATH, _TRUNCATE, L"%s\\Inkboard", local) > 0 &&
        (CreateDirectoryW(folder, nullptr) || GetLastError() == ERROR_ALREADY_EXISTS)) {
        if (_snwprintf_s(settingsPath, MAX_PATH, _TRUNCATE, L"%s\\shortcuts-v1.dat", folder) < 0)
            settingsPath[0] = 0;
    }
    loadKeys();
    hotkey = registerCapture(hotkeyId, keys[0]);
    taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    icon.cbSize = sizeof(icon);
    icon.hWnd = window;
    icon.uID = 1;
    icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    icon.uCallbackMessage = trayMessage;
    icon.hIcon = cls.hIcon;
    syncTip();
    if (!Shell_NotifyIconW(NIM_ADD, &icon)) {
        warn(L"Can't create the Inkboard tray icon.");
        return 0;
    }
    if (!hotkey && keys[0] && !settings)
        warn(
            L"Your global shortcut is unavailable. Right-click the tray icon and select Keyboard shortcuts.");
    if (settings)
        PostMessageW(window, shortcutsMessage, 0, 0);
    return 1;
}
extern "C" void ink_reset() {
    BitBlt(canvas.dc, 0, 0, w, h, original.dc, 0, 0, SRCCOPY);
}
extern "C" void ink_frame() {
    BitBlt(frame.dc, 0, 0, w, h, canvas.dc, 0, 0, SRCCOPY);
}
extern "C" void ink_finish() {
    active = false;
    ShowWindow(window, SW_HIDE);
    KillTimer(window, 1);
    toast = nullptr;
    delete snapshot;
    snapshot = nullptr;
    original.close();
    canvas.close();
    frame.close();
}
extern "C" void ink_stop() {
    Shell_NotifyIconW(NIM_DELETE, &icon);
    if (hotkey)
        UnregisterHotKey(window, hotkeyId);
    DestroyWindow(window);
    GdiplusShutdown(token);
    CoUninitialize();
}
extern "C" int ink_capture(Event *info) {
    while (!requested && !quitting)
        pump();
    if (quitting)
        return 0;
    requested = false;
    POINT p{};
    GetCursorPos(&p);
    MONITORINFO monitor{sizeof(monitor)};
    if (!GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTOPRIMARY), &monitor)) {
        warn(L"Could not locate the display.");
        return -1;
    }
    RECT r = monitor.rcMonitor;
    w = r.right - r.left;
    h = r.bottom - r.top;
    SetWindowPos(window, HWND_TOPMOST, r.left, r.top, w, h, SWP_NOACTIVATE);
    scale = std::min(int(GetDpiForWindow(window) * 1000 / 96), w * 1000 / 960);
    if (scale < 1)
        return -1;
    DwmFlush();
    HDC screen = GetDC(nullptr);
    bool ok = screen && original.init(screen, w, h) && canvas.init(screen, w, h) &&
              frame.init(screen, w, h) &&
              BitBlt(original.dc, 0, 0, w, h, screen, r.left, r.top, SRCCOPY | CAPTUREBLT);
    if (screen)
        ReleaseDC(nullptr, screen);
    if (!ok) {
        ink_finish();
        warn(L"Could not capture this screen.");
        return -1;
    }
    SelectObject(original.dc, original.old);
    snapshot = Bitmap::FromHBITMAP(original.bitmap, nullptr);
    SelectObject(original.dc, original.bitmap);
    if (!snapshot || snapshot->GetLastStatus() != Ok) {
        ink_finish();
        warn(L"Not enough memory for this screen.");
        return -1;
    }
    ink_reset();
    ink_frame();
    *info = {0, w, h, scale};
    active = true;
    showBoard();
    return 1;
}
extern "C" int ink_minimize(int dirty) {
    hasInk = dirty != 0;
    minimized = true;
    if (GetCapture() == window)
        ReleaseCapture();
    KillTimer(window, 1);
    toast = nullptr;
    ShowWindow(window, SW_HIDE);
    while (minimized && !quitting)
        pump();
    return quitting ? 0 : 1;
}
extern "C" void ink_next(Event *out) {
    pending = {};
    while (!pending.kind)
        pump();
    *out = pending;
}
extern "C" int ink_confirm() {
    if (GetCapture() == window)
        ReleaseCapture();
    modal = true;
    int answer =
        MessageBoxW(window, minimized ? L"Quit Inkboard and discard your drawing?" : L"Discard your drawing?",
                    L"Inkboard", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION | MB_TOPMOST);
    modal = false;
    return answer == IDYES;
}
extern "C" void ink_copy() {
    SelectObject(canvas.dc, canvas.old);
    HANDLE duplicate = CopyImage(canvas.bitmap, IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION);
    SelectObject(canvas.dc, canvas.bitmap);
    bool ok = false;
    if (duplicate && OpenClipboard(window)) {
        ok = EmptyClipboard() && SetClipboardData(CF_BITMAP, duplicate);
        CloseClipboard();
    }
    if (!ok && duplicate)
        DeleteObject(duplicate);
    notice(ok ? L"Copied to clipboard" : L"Couldn't copy. Try again.");
}
extern "C" int ink_save() {
    SYSTEMTIME now;
    GetLocalTime(&now);
    wchar_t path[32768];
    swprintf_s(path, L"Inkboard %04d-%02d-%02d %02d-%02d-%02d.png", now.wYear, now.wMonth, now.wDay,
               now.wHour, now.wMinute, now.wSecond);
    wchar_t pics[MAX_PATH]{};
    SHGetFolderPathW(nullptr, CSIDL_MYPICTURES, nullptr, SHGFP_TYPE_CURRENT, pics);
    OPENFILENAMEW dialog{sizeof(dialog)};
    dialog.hwndOwner = window;
    dialog.lpstrFile = path;
    dialog.nMaxFile = sizeof(path) / sizeof(path[0]);
    dialog.lpstrFilter = L"PNG image (*.png)\0*.png\0\0";
    dialog.lpstrTitle = L"Save annotated screenshot";
    dialog.lpstrDefExt = L"png";
    dialog.lpstrInitialDir = pics;
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (GetCapture() == window)
        ReleaseCapture();
    modal = true;
    bool chosen = GetSaveFileNameW(&dialog);
    modal = false;
    if (!chosen) {
        if (CommDlgExtendedError())
            warn(L"Couldn't open the Save dialog.");
        return 0;
    }
    if (writePng(canvas, path))
        return 1;
    warn(L"Couldn't save the image. Try another name or folder.");
    return 0;
}

extern "C" void ink_draw(int preview, int tool, unsigned rgb, int width, const Point *path, size_t count) {
    if (!count)
        return;
    Graphics g(preview ? frame.dc : canvas.dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    const REAL size = REAL(width) * scale / 1000;
    const Color color((tool == 2 ? 0x68000000u : 0xff000000u) | rgb);
    SolidBrush solid(color);
    // A texture in screen coordinates restores the original under an eraser stroke.
    TextureBrush *restore = tool == 6 ? new TextureBrush(snapshot) : nullptr;
    {
        Brush *ink = restore ? static_cast<Brush *>(restore) : &solid;
        Pen pen(ink, size);
        pen.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
        pen.SetLineJoin(LineJoinRound);
        Point a = path[0], b = path[count - 1];
        if (count == 1 || (tool >= 3 && tool <= 5 && a.Equals(b))) {
            g.FillEllipse(ink, a.X - size / 2, a.Y - size / 2, size, size);
        } else if (tool == 3) {
            float dx = float(b.X - a.X), dy = float(b.Y - a.Y);
            float len = std::sqrt(dx * dx + dy * dy);
            float head = std::min(len * .65f, std::max(14.f, size * 4.4f));
            float ux = dx / len, uy = dy / len;
            PointF base(b.X - head * ux, b.Y - head * uy);
            float half = head * .48f;
            PointF triangle[] = {{float(b.X), float(b.Y)},
                                 {base.X - half * uy, base.Y + half * ux},
                                 {base.X + half * uy, base.Y - half * ux}};
            g.DrawLine(&pen, float(a.X), float(a.Y), base.X + ux * head * .18f, base.Y + uy * head * .18f);
            g.FillPolygon(ink, triangle, 3);
        } else if (tool == 4 || tool == 5) {
            Rect box(std::min(a.X, b.X), std::min(a.Y, b.Y), abs(b.X - a.X), abs(b.Y - a.Y));
            if (!box.Width || !box.Height)
                g.DrawLine(&pen, a, b);
            else if (tool == 4)
                g.DrawRectangle(&pen, box);
            else
                g.DrawEllipse(&pen, box);
        } else {
            g.DrawLines(&pen, path, int(count));
        }
    }
    delete restore;
}

namespace {
const Color accent(0xffffcb54), light(0xfff3f4fa), dark(0xff191c24);
void rounded(Graphics &g, Color color, float x, float y, float width, float height, float radius) {
    GraphicsPath path;
    float d = radius * 2;
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + width - d, y, d, d, 270, 90);
    path.AddArc(x + width - d, y + height - d, d, d, 0, 90);
    path.AddArc(x, y + height - d, d, d, 90, 90);
    path.CloseFigure();
    SolidBrush fill(color);
    g.FillPath(&fill, &path);
}
void label(Graphics &g, const wchar_t *s, float x, float y, float fontSize, Color color) {
    Font font(L"Segoe UI", fontSize, FontStyleBold, UnitPixel);
    StringFormat fmt;
    fmt.SetAlignment(StringAlignmentCenter);
    fmt.SetLineAlignment(StringAlignmentCenter);
    SolidBrush brush(color);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.DrawString(s, -1, &font, PointF(x, y), &fmt, &brush);
}
void transform(Graphics &g) {
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.ScaleTransform(scale / 1000.f, scale / 1000.f);
    g.TranslateTransform(float(barX), float(barY));
}
void bubble(Graphics &g, const wchar_t *s, float x, float y, float width) {
    rounded(g, Color(0x30000000), x - width / 2 - 1, y - 14, width + 2, 33, 10);
    rounded(g, dark, x - width / 2, y - 15, width, 30, 9);
    label(g, s, x, y - 1, 13, light);
}
void glyph(Graphics &g, int id, Color c) {
    Pen p(c, 1.85f);
    p.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
    p.SetLineJoin(LineJoinRound);
    SolidBrush brush(c);
    auto line = [&](int x, int y, int a, int b) { g.DrawLine(&p, x, y, a, b); };
    switch (id) {
    case 1: {
        Point shape[] = {{-9, 9}, {-8, 4}, {5, -9}, {9, -5}, {-4, 8}, {-9, 9}};
        g.DrawLines(&p, shape, 6);
        line(2, -6, 6, -2);
        break;
    }
    case 2: {
        Point shape[] = {{-6, 1}, {4, -9}, {9, -4}, {-1, 6}, {-6, 1}};
        g.DrawLines(&p, shape, 5);
        line(-5, 3, -8, 6);
        line(-8, 6, -5, 6);
        line(-5, 6, -3, 4);
        line(-9, 9, 7, 9);
        break;
    }
    case 3:
        line(-8, 8, 8, -8);
        line(-2, -8, 8, -8);
        line(8, -8, 8, 2);
        break;
    case 4:
        g.DrawRectangle(&p, -9, -7, 18, 14);
        break;
    case 5:
        g.DrawEllipse(&p, -9, -8, 18, 16);
        break;
    case 6: {
        Point shape[] = {{-9, 3}, {2, -8}, {9, -1}, {0, 8}, {-4, 8}, {-9, 3}};
        g.DrawLines(&p, shape, 6);
        line(-4, -2, 3, 5);
        line(0, 8, 9, 8);
        break;
    }
    case 17:
    case 18:
        if (id == 18)
            g.ScaleTransform(-1, 1);
        line(-9, -3, -4, -8);
        line(-9, -3, -4, 2);
        line(-9, -3, 3, -3);
        g.DrawArc(&p, -2, -3, 10, 10, -90, 180);
        line(3, 7, -3, 7);
        break;
    case 19:
        line(-8, -6, 8, -6);
        line(-3, -9, 3, -9);
        line(-6, -5, -5, 8);
        line(-5, 8, 5, 8);
        line(5, 8, 6, -5);
        line(-2, -2, -2, 4);
        line(2, -2, 2, 4);
        break;
    case 20:
        g.DrawRectangle(&p, -4, -4, 12, 13);
        line(-9, 3, -9, -9);
        line(-9, -9, 3, -9);
        break;
    case 21:
        line(0, -8, 0, 3);
        line(-4, -1, 0, 3);
        line(4, -1, 0, 3);
        line(-7, 4, -7, 7);
        line(-7, 7, 7, 7);
        line(7, 7, 7, 4);
        break;
    case 22:
        line(-6, -6, 6, 6);
        line(-6, 6, 6, -6);
        break;
    case 23:
        for (int i = -1; i <= 1; i++)
            for (int j = -1; j <= 1; j += 2)
                g.FillEllipse(&brush, j * 3 - 1.45f, i * 6 - 1.45f, 2.9f, 2.9f);
        break;
    case 24:
        line(-7, 2, 7, 2);
        break;
    }
}
} // namespace

extern "C" void ink_panel(int x, int y, int width, int height) {
    barX = x;
    barY = y;
    barWidth = width;
    Graphics g(frame.dc);
    transform(g);
    for (int i = 9; i >= 1; --i)
        rounded(g, Color(9, 0, 0, 0), -i, 4 - i, width + i * 2, height + i * 2, 16 + i);
    rounded(g, Color(0xff424652), -1, -1, width + 2, height + 2, 17);
    rounded(g, dark, 0, 0, width, height, 16);
    Pen divider(Color(0xff3f444e), 1);
    for (int at : {279, 489, 599, 726})
        g.DrawLine(&divider, at, 14, at, 42);
}
extern "C" void ink_button(int id, int x, int width, int state, unsigned color) {
    Graphics g(frame.dc);
    transform(g);
    g.TranslateTransform(float(x + width / 2), 28);
    if (id >= 7 && id <= 13) {
        float r = state == 1 ? 10.5f : 9.f;
        SolidBrush swatch(Color(color | 0xff000000u));
        g.FillEllipse(&swatch, -r, -r, 2 * r, 2 * r);
        if (id == 13) {
            Pen edge(Color(0xff707581));
            g.DrawEllipse(&edge, -r, -r, 2 * r, 2 * r);
        }
        if (state == 2) {
            Pen ring(light, 1.7f);
            g.DrawEllipse(&ring, -12, -12, 24, 24);
        }
        return;
    }
    if (id == 21) {
        rounded(g, state == 1 ? Color(0xffffdc88) : accent, -38, -18, 76, 36, 10);
        label(g, L"Save", 10, -1, 14, dark);
        g.TranslateTransform(-21, 0);
        glyph(g, id, dark);
        return;
    }
    bool size = id >= 14 && id <= 16;
    if (state >= 1 && id != 23) {
        float r = size ? 15 : 18;
        rounded(g, state == 2 ? (size ? Color(0xff423927) : accent) : Color(0xff343845), -r, -r, r * 2, r * 2,
                9);
    }
    if (size) {
        float r = id == 14 ? 2.2f : id == 15 ? 4.f : 6.5f;
        SolidBrush ink(state == 2 ? accent : light);
        g.FillEllipse(&ink, -r, -r, r * 2, r * 2);
        return;
    }
    glyph(g, id, state == 2 ? dark : state < 0 ? Color(0xff626876) : id == 23 ? Color(0xff9197a5) : light);
}
extern "C" void ink_tip(int x, int action) {
    if (action < 1 || action > 24)
        return;
    wchar_t title[128]{};
    int key = keys[action == 23 ? 25 : action];
    const wchar_t *name = action == 23 ? L"Drag to move" : actionNames[action];
    if (key)
        swprintf_s(title, L"%s   %s%s", name, KeyText(key).text, action == 23 ? L" to hide" : L"");
    else
        wcscpy_s(title, name);
    Graphics g(frame.dc);
    transform(g);
    float width = 24.f + float(wcslen(title)) * 7.6f;
    float center = std::max(width / 2, std::min(float(x), barWidth - width / 2));
    bubble(g, title, center, barY + 105 > h * 1000 / scale ? -25.f : 82.f, width);
}
extern "C" void ink_present(int mode) {
    if (toast) {
        Graphics g(frame.dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.ScaleTransform(scale / 1000.f, scale / 1000.f);
        bubble(g, toast, w * 500.f / scale, h * 1000.f / scale - 50, 212);
    }
    cursor = LoadCursorW(nullptr, mode == 2 ? IDC_SIZEALL : mode == 1 ? IDC_HAND : IDC_CROSS);
    SetCursor(cursor);
    InvalidateRect(window, nullptr, FALSE);
    UpdateWindow(window);
}
#include "shortcut_editor.h"
