// Off-screen integration test. No real tray icon, hotkey or desktop capture.
#define ink_start native_start
#define ink_stop native_stop
#define ink_capture native_capture
#define ink_next native_next
#define ink_save native_save
#define ink_present native_present
#include "windows.cpp"
#undef ink_start
#undef ink_stop
#undef ink_capture
#undef ink_next
#undef ink_save
#undef ink_present

extern "C" int ink_start(const int *initial, size_t count) {
    GdiplusStartupInput input;
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)) ||
        GdiplusStartup(&token, &input, nullptr) != Ok)
        return 0;
    wchar_t folder[MAX_PATH];
    if (!GetCurrentDirectoryW(MAX_PATH, folder))
        return 0;
    if (count != keys.size())
        return 0;
    std::copy_n(initial, count, defaults.begin());
    if (!validMap(defaults) || defaults[0] != 887 || duplicate(defaults, 2, 'P') != 1 ||
        !invalidKey(0, 'A') || !invalidKey(0, Alt | VK_F4))
        ExitProcess(8);
    if (_snwprintf_s(settingsPath, MAX_PATH, _TRUNCATE, L"%s\\bindings-test-%lu.dat", folder,
                     GetCurrentProcessId()) < 0)
        return 0;
    Bindings custom = defaults;
    custom[1] = Alt | 'P';
    custom[0] = Ctrl | VK_F9;
    if (!saveKeys(custom))
        ExitProcess(9);
    loadKeys();
    if (keys != custom)
        ExitProcess(10);
    custom[1] = custom[2];
    if (!saveKeys(custom))
        ExitProcess(11);
    loadKeys();
    if (keys != defaults || !saveKeys(defaults))
        ExitProcess(12);
    // Exercise both directions of the toggle in the isolated QA folder.
    {
        StartupLink link(folder);
        if (link.state != Startup::Missing || !link.toggle())
            ExitProcess(5);
    }
    {
        StartupLink saved(folder);
        if (saved.state != Startup::Installed || !saved.toggle())
            ExitProcess(6);
    }
    if (StartupLink(folder).state != Startup::Missing)
        ExitProcess(7);
    return 1;
}
extern "C" void ink_stop() {
    GdiplusShutdown(token);
    CoUninitialize();
}
extern "C" int ink_capture(Event *e) {
    static bool first = true;
    if (!first)
        return 0;
    first = false;
    w = 1040;
    h = 420;
    scale = 1000;
    HDC dc = GetDC(nullptr);
    if (!original.init(dc, w, h) || !canvas.init(dc, w, h) || !frame.init(dc, w, h))
        return -1;
    ReleaseDC(nullptr, dc);
    {
        Graphics g(original.dc);
        g.Clear(Color(0xfff3f5fa));
        for (int x = 0; x < w; x += 20)
            for (int y = 0; y < h; y += 20) {
                SolidBrush b(Color(0xffbcc3d5));
                g.FillEllipse(&b, x - 1, y - 1, 2, 2);
            }
        label(g, L"Weekly review", 253, 179, 28, dark);
        label(g, L"Mark the key changes", 750, 186, 22, dark);
    }
    SelectObject(original.dc, original.old);
    snapshot = Bitmap::FromHBITMAP(original.bitmap, nullptr);
    SelectObject(original.dc, original.bitmap);
    ink_reset();
    *e = {0, w, h, scale};
    return 1;
}
extern "C" void ink_present(int) {}
extern "C" void ink_next(Event *out) {
    static int index;
    static const Event script[] = {
        {1, 145, 213},        {2, 210, 207},        {2, 275, 207},        {3, 362, 212},
        {4, 0, 0, 'H'},       {1, 624, 188},        {3, 875, 188},        {4, 0, 0, 'R'},
        {4, 0, 0, '4'},       {1, 112, 130},        {3, 393, 243},        {4, 0, 0, 'A'},
        {1, 585, 300},        {3, 423, 223},        {4, 0, 0, 'O'},       {4, 0, 0, '5'},
        {1, 912, 368},        {3, 685, 278},        {4, 0, 0, 'P'},       {4, 0, 0, '3'},
        {1, 110, 320},        {3, 404, 320},        {4, 0, 0, 'E'},       {1, 250, 271},
        {3, 250, 354},        {4, 0, 0, VK_DELETE}, {4, 0, 0, 256 + 'Z'}, {4, 0, 0, 256 + 'Y'},
        {4, 0, 0, 256 + 'Z'}, {1, 104, 48},         {3, 104, 48},         {4, 0, 0, '1'},
        {4, 0, 0, 256 + 'S'}};
    if (index >= int(std::size(script)))
        ExitProcess(3);
    *out = script[index++];
}
extern "C" int ink_save() {
    if (!writePng(frame, L"preview.png") || !writePng(canvas, L"export.png"))
        ExitProcess(4);
    return 1;
}
