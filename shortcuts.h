// Included in windows.cpp's anonymous namespace. Blood owns the default mapping.
// The Win32 adapter persists it and registers just the first (global) shortcut.
using Bindings = std::array<int, 27>;
Bindings defaults{}, keys{};
int hotkeyId = 1;
wchar_t settingsPath[MAX_PATH]{};
constexpr const wchar_t *actionNames[] = {L"Capture / resume (global)",
                                          L"Pen",
                                          L"Highlighter",
                                          L"Arrow",
                                          L"Rectangle",
                                          L"Ellipse",
                                          L"Eraser",
                                          L"Red",
                                          L"Yellow",
                                          L"Green",
                                          L"Blue",
                                          L"Violet",
                                          L"White",
                                          L"Black",
                                          L"Fine",
                                          L"Medium",
                                          L"Bold",
                                          L"Undo",
                                          L"Redo",
                                          L"Clear all",
                                          L"Copy image",
                                          L"Save PNG",
                                          L"Close board",
                                          L"Move toolbar",
                                          L"Minimize to tray",
                                          L"Show / hide toolbar",
                                          L"Redo (alternate)"};
static_assert(std::size(actionNames) == keys.size(), "Expected one label per binding");
constexpr int Ctrl = 256, Shift = 512, Alt = 1024;

int chord(WPARAM vk) {
    return int(vk) | (GetKeyState(VK_CONTROL) < 0 ? Ctrl : 0) | (GetKeyState(VK_SHIFT) < 0 ? Shift : 0) |
           (GetKeyState(VK_MENU) < 0 ? Alt : 0);
}

struct KeyText {
    wchar_t text[80]{};
    explicit KeyText(int key) {
        if (!key) {
            wcscpy_s(text, L"Unassigned");
            return;
        }
        if (key & Ctrl)
            wcscat_s(text, L"Ctrl+");
        if (key & Alt)
            wcscat_s(text, L"Alt+");
        if (key & Shift)
            wcscat_s(text, L"Shift+");
        int vk = key & 255;
        wchar_t name[48]{};
        if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9'))
            name[0] = wchar_t(vk);
        else if (vk >= VK_F1 && vk <= VK_F24)
            swprintf_s(name, L"F%d", vk - VK_F1 + 1);
        else if (vk == VK_SNAPSHOT)
            wcscpy_s(name, L"Print Screen");
        else if (vk == VK_ESCAPE)
            wcscpy_s(name, L"Esc");
        else if (vk == VK_DELETE)
            wcscpy_s(name, L"Del");
        else {
            UINT sc = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC_EX);
            LONG bits = ((sc & 255) << 16) | ((sc & 0xff00) == 0xe000 ? 1 << 24 : 0);
            if (!GetKeyNameTextW(bits, name, 48))
                swprintf_s(name, L"Key %d", vk);
        }
        wcscat_s(text, name);
    }
};

const wchar_t *invalidKey(int slot, int key) {
    if (key == 0)
        return nullptr;
    int vk = key & 255;
    bool accepted = (vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z') ||
                    (vk >= VK_NUMPAD0 && vk <= VK_F24) || (vk >= VK_SPACE && vk <= VK_DOWN) ||
                    (vk >= VK_SNAPSHOT && vk <= VK_DELETE) || (vk >= VK_OEM_1 && vk <= VK_OEM_3) ||
                    (vk >= VK_OEM_4 && vk <= VK_OEM_8) || vk == VK_OEM_102 || vk == VK_RETURN ||
                    vk == VK_BACK || vk == VK_TAB || vk == VK_ESCAPE || vk == VK_PAUSE;
    if (!accepted || (key & ~2047) || slot == 23)
        return L"Choose a letter, number, function key or navigation key.";
    if (key == (Alt | VK_F4) || key == (Alt | VK_TAB) || key == (Ctrl | VK_ESCAPE) ||
        key == (Alt | VK_ESCAPE) || key == (Ctrl | Alt | VK_DELETE) || key == (Ctrl | Shift | VK_ESCAPE))
        return L"Windows reserves that combination. Try another.";
    if (slot == 0 && !(key & (Ctrl | Alt)) && !(vk >= VK_F1 && vk <= VK_F24) && vk != VK_SNAPSHOT)
        return L"For global capture, include Ctrl or Alt, or use an F-key or Print Screen.";
    return nullptr;
}
int duplicate(const Bindings &map, int slot, int key) {
    if (key)
        for (int i = 0; i < int(map.size()); ++i)
            if (i != slot && map[i] == key)
                return i;
    return -1;
}
bool validMap(const Bindings &map) {
    for (int i = 0; i < int(map.size()); ++i)
        if (invalidKey(i, map[i]) || duplicate(map, i, map[i]) >= 0)
            return false;
    return true;
}
void loadKeys() {
    keys = defaults;
    HANDLE f = CreateFileW(settingsPath, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return;
    Bindings data{};
    DWORD bytes = 0;
    if (GetFileSize(f, nullptr) == sizeof(data) && ReadFile(f, data.data(), sizeof(data), &bytes, nullptr) &&
        bytes == sizeof(data) && validMap(data))
        keys = data;
    CloseHandle(f);
}
bool saveKeys(const Bindings &data) {
    if (data == defaults && settingsPath[0])
        return DeleteFileW(settingsPath) || GetLastError() == ERROR_FILE_NOT_FOUND;
    wchar_t tmp[MAX_PATH]{};
    if (!settingsPath[0] || _snwprintf_s(tmp, MAX_PATH, _TRUNCATE, L"%s.tmp", settingsPath) < 0)
        return false;
    HANDLE f = CreateFileW(tmp, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return false;
    DWORD bytes = 0;
    bool ok = WriteFile(f, data.data(), sizeof(data), &bytes, nullptr) && bytes == sizeof(data);
    CloseHandle(f);
    if (ok && MoveFileExW(tmp, settingsPath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    DeleteFileW(tmp);
    return false;
}
bool registerCapture(int id, int key) {
    UINT mods = MOD_NOREPEAT | (key & Ctrl ? MOD_CONTROL : 0) | (key & Alt ? MOD_ALT : 0) |
                (key & Shift ? MOD_SHIFT : 0);
    return key && RegisterHotKey(window, id, mods, key & 255);
}
void syncTip() {
    swprintf_s(icon.szTip, L"Inkboard   |   %s", hotkey ? KeyText(keys[0]).text : L"Click to open");
}
// Acquire the replacement before releasing the working shortcut. Cancel and
// registration/storage failures leave both the old mapping and hotkey intact.
const wchar_t *applyKeys(const Bindings &draft) {
    if (!validMap(draft))
        return L"Please check your shortcuts for conflicts.";
    bool change = draft[0] != keys[0] || !hotkey;
    int next = 3 - hotkeyId;
    if (change && draft[0] && !registerCapture(next, draft[0]))
        return L"Global shortcut unavailable. Choose a different combination.";
    if (!saveKeys(draft)) {
        if (change && draft[0])
            UnregisterHotKey(window, next);
        return L"Couldn't save shortcuts. Check access to your local app data.";
    }
    if (change) {
        if (hotkey)
            UnregisterHotKey(window, hotkeyId);
        hotkeyId = next;
        hotkey = draft[0] != 0;
    }
    keys = draft;
    syncTip();
    Shell_NotifyIconW(NIM_MODIFY, &icon);
    return nullptr;
}
void editShortcuts();
