// Native buttons preserve keyboard navigation and accessible names. A key is
// recorded only while an action in this foreground window is explicitly armed.
namespace {
struct ShortcutEditor {
    enum {
        Page = 20,
        Row = 30,
        Reset = 40,
        Clear = 41,
        Width = 510,
        Height = 574
    };
    static constexpr int pages[3][10] = {{0, 21, 20, 17, 18, 26, 19, 24, 22, 25},
                                         {1, 2, 3, 4, 5, 6, 14, 15, 16, -1},
                                         {7, 8, 9, 10, 11, 12, 13, -1, -1, -1}};
    Bindings draft = keys;
    int page = 0, recording = -1;
    HWND win{};
    float zoom = 1;
    wchar_t status[200]{};
    bool error = false;
    int px(int value) const { return int(value * zoom + .5f); }
    int slot(int id) const { return pages[page][id - Row]; }
    HWND button(int id, const wchar_t *title, int x, int y, int w, int h) {
        return CreateWindowExW(0, L"BUTTON", title, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, px(x),
                               px(y), px(w), px(h), win, (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr),
                               nullptr);
    }
    void refresh(const wchar_t *message = nullptr, bool bad = false) {
        error = bad;
        wcscpy_s(status, message          ? message
                         : recording >= 0 ? L"Press a combination, or click the same row to stop."
                                          : L"Select an action and press the new shortcut.");
        for (int id = Row; id < Row + 10; ++id) {
            HWND child = GetDlgItem(win, id);
            int s = slot(id);
            if (s >= 0) {
                wchar_t name[140]{};
                swprintf_s(name, L"%s   %s", actionNames[s],
                           s == recording ? L"Press keys..." : KeyText(draft[s]).text);
                SetWindowTextW(child, name);
            }
            ShowWindow(child, s < 0 ? SW_HIDE : SW_SHOWNA);
        }
        ShowWindow(GetDlgItem(win, Clear), recording >= 0 ? SW_SHOWNA : SW_HIDE);
        RedrawWindow(win, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
    }
    void bind(int key) {
        if (recording < 0)
            return;
        if (const wchar_t *message = invalidKey(recording, key)) {
            refresh(message, true);
            return;
        }
        int conflict = duplicate(draft, recording, key);
        if (conflict >= 0) {
            wchar_t msg[180];
            swprintf_s(msg, L"Already assigned to %s. Try another key.", actionNames[conflict]);
            refresh(msg, true);
            return;
        }
        draft[recording] = key;
        recording = -1;
        refresh(L"Select another action or save your changes.");
    }
    void click(int id) {
        if (id == IDCANCEL) {
            DestroyWindow(win);
            return;
        }
        if (id == IDOK) {
            recording = -1;
            if (const wchar_t *message = applyKeys(draft)) {
                page = 0;
                refresh(message, true);
            } else
                DestroyWindow(win);
            return;
        }
        if (id == Clear) {
            bind(0);
            return;
        }
        if (id == Reset) {
            draft = defaults;
            recording = -1;
            refresh(L"Default shortcuts restored. Save to apply them.");
            return;
        }
        if (id >= Page && id < Page + 3) {
            page = id - Page;
            recording = -1;
        }
        if (id >= Row && id < Row + 10)
            recording = recording == slot(id) ? -1 : slot(id);
        refresh();
    }
    void draw(const DRAWITEMSTRUCT &item) {
        int id = item.CtlID;
        bool row = id >= Row && id < Row + 10;
        int s = row ? slot(id) : -1;
        if (row && s < 0)
            return;
        Graphics g(item.hDC);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.ScaleTransform(zoom, zoom);
        g.Clear(dark);
        float w = item.rcItem.right / zoom, h = item.rcItem.bottom / zoom;
        bool selected = (row && recording == s) || id == Page + page;
        bool focus = (item.itemState & (ODS_SELECTED | ODS_FOCUS)) != 0;
        Color background = selected || id == IDOK ? accent : Color(focus ? 0xff404659 : 0xff272b36);
        Color ink = selected || id == IDOK ? dark : light;
        rounded(g, background, 0, 0, w - 1, h - 1, 7);
        if (row) {
            Font font(L"Segoe UI", 14, FontStyleRegular, UnitPixel);
            SolidBrush brush(ink);
            StringFormat fmt;
            fmt.SetLineAlignment(StringAlignmentCenter);
            g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
            g.DrawString(actionNames[s], -1, &font, PointF(13, h / 2 - 1), &fmt, &brush);
            const wchar_t *keyName = selected ? L"Press keys..." : nullptr;
            KeyText key(draft[s]);
            rounded(g, selected ? dark : Color(0xff373c4a), w - 208, 4, 200, h - 9, 5);
            label(g, keyName ? keyName : key.text, w - 108, h / 2 - 1, 13,
                  selected   ? accent
                  : draft[s] ? light
                             : Color(0xffb0b6c6));
        } else {
            wchar_t text[64]{};
            GetWindowTextW(item.hwndItem, text, 64);
            label(g, text, w / 2, h / 2 - 1, 14, ink);
        }
        if (focus) {
            Pen outline(ink, 1.f);
            g.DrawRectangle(&outline, 3.f, 3.f, w - 7, h - 7);
        }
    }
    static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        auto self = reinterpret_cast<ShortcutEditor *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            self = static_cast<ShortcutEditor *>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)self);
        }
        if (!self)
            return DefWindowProcW(hwnd, msg, wp, lp);
        switch (msg) {
        case WM_COMMAND:
            if (HIWORD(wp) == BN_CLICKED)
                self->click(LOWORD(wp));
            return 0;
        case WM_DRAWITEM:
            self->draw(*reinterpret_cast<DRAWITEMSTRUCT *>(lp));
            return TRUE;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);
            {
                Graphics g(dc);
                g.Clear(dark);
                g.ScaleTransform(self->zoom, self->zoom);
                label(g, self->status, Width / 2, 80, 13,
                      self->error ? Color(0xffff9096) : Color(0xffcbd1e1));
                Pen line(Color(0xff3e4351));
                g.DrawLine(&line, 18, 499, Width - 18, 499);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    void run() {
        WNDCLASSW cls{};
        cls.hInstance = GetModuleHandleW(nullptr);
        cls.lpszClassName = L"InkboardShortcuts";
        cls.lpfnWndProc = proc;
        cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        cls.hIcon = icon.hIcon;
        if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            warn(L"Cannot open shortcuts.");
            return;
        }
        POINT point{};
        GetCursorPos(&point);
        MONITORINFO screen{sizeof(screen)};
        GetMonitorInfoW(MonitorFromPoint(point, MONITOR_DEFAULTTOPRIMARY), &screen);
        RECT area = screen.rcWork;
        DWORD style = WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
        win = CreateWindowExW(WS_EX_APPWINDOW, cls.lpszClassName, L"Inkboard  -  Keyboard shortcuts", style,
                              area.left, area.top, 1, 1, nullptr, nullptr, cls.hInstance, this);
        if (!win) {
            warn(L"Cannot open shortcuts.");
            return;
        }
        UINT dpi = GetDpiForWindow(win);
        RECT margins{};
        AdjustWindowRectExForDpi(&margins, style, FALSE, WS_EX_APPWINDOW, dpi);
        int dx = margins.right - margins.left, dy = margins.bottom - margins.top;
        zoom = std::min({dpi / 96.f, (area.bottom - area.top - dy - 12) / float(Height),
                         (area.right - area.left - dx - 12) / float(Width)});
        int width = px(Width) + dx, height = px(Height) + dy;
        SetWindowPos(win, nullptr, (area.left + area.right - width) / 2,
                     (area.top + area.bottom - height) / 2, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
        BOOL darkCaption = TRUE;
        DwmSetWindowAttribute(win, 20, &darkCaption, sizeof(darkCaption));
        button(Page, L"General", 18, 17, 154, 37);
        button(Page + 1, L"Drawing", 178, 17, 154, 37);
        button(Page + 2, L"Colors", 338, 17, 154, 37);
        for (int i = 0; i < 10; ++i)
            button(Row + i, L"", 18, 103 + i * 39, 474, 35);
        button(Reset, L"Reset all", 18, 518, 102, 37);
        button(Clear, L"Clear key", 128, 518, 102, 37);
        button(IDCANCEL, L"Cancel", 278, 518, 96, 37);
        button(IDOK, L"Save", 382, 518, 110, 37);
        refresh();
        SetWindowPos(win, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        SetForegroundWindow(win);
        SetFocus(GetDlgItem(win, Row));
        MSG msg{};
        while (IsWindow(win)) {
            if (GetMessageW(&msg, nullptr, 0, 0) <= 0) {
                quitting = true;
                DestroyWindow(win);
                break;
            }
            if (msg.message == WM_HOTKEY && msg.hwnd == window) {
                if (GetForegroundWindow() == win && recording >= 0)
                    bind(keys[0]);
                continue;
            }
            if ((msg.hwnd == win || IsChild(win, msg.hwnd)) &&
                (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN)) {
                WPARAM k = msg.wParam;
                if (k == VK_F4 && (msg.lParam & (1LL << 29))) {
                    click(IDCANCEL);
                    continue;
                }
                if (recording >= 0) {
                    if ((msg.lParam & (1LL << 30)) || k == VK_CONTROL || k == VK_SHIFT || k == VK_MENU ||
                        k == VK_LWIN || k == VK_RWIN)
                        continue;
                    if (GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0)
                        refresh(L"Use Ctrl, Alt or Shift instead of the Windows key.", true);
                    else
                        bind(chord(k));
                    continue;
                }
                if (k == VK_ESCAPE) {
                    click(IDCANCEL);
                    continue;
                }
                if (k == VK_RETURN) {
                    click(GetDlgCtrlID(msg.hwnd));
                    continue;
                }
            }
            if (!IsDialogMessageW(win, &msg)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
    }
};
void editShortcuts() {
    modal = true;
    ShortcutEditor editor;
    editor.run();
    modal = false;
}
} // namespace
