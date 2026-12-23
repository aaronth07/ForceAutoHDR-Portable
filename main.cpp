#include "canvas.h"
#include "profiles.h"
#include <commctrl.h>
#include <dwmapi.h>
#include <shobjidl.h>
#include <uxtheme.h>
#include <algorithm>
#include <system_error>

namespace {
using std::wstring;
constexpr auto center = DWRITE_TEXT_ALIGNMENT_CENTER;
constexpr auto right = DWRITE_TEXT_ALIGNMENT_TRAILING;
constexpr int width = 512, height = 388;
enum Id {
    Add = 100,
    List,
    Remove,
    Edit,
    Custom,
    Slider,
    Cancel,
    Save,
    End
};
struct Palette {
    Color base, card, text, secondary, accent, onAccent, button, hover, selected, border, disabled;
};
constexpr Palette lightTheme{0xf3f3f3, 0xffffff, 0x191919, 0x555555, 0x0067c0, 0xffffff,
                             0xfdfdfd, 0xe9e9e9, 0xe9f3ff, 0xd6d6d6, 0x777777};
constexpr Palette darkTheme{0x202020, 0x2c2c2c, 0xffffff, 0xc4c4c4, 0x60cdff, 0x002237,
                            0x383838, 0x464646, 0x354652, 0x505050, 0xa4a4a4};
Graphics gfx;
Profiles profiles(HKEY_CURRENT_USER);
std::vector<Game> games;
HWND window, controls[End]{};
UINT dpi = 96;
Palette p;
bool mica = false, editing = false;
HBRUSH listBrush;
wstring path;
int px(int n) {
    return MulDiv(n, int(dpi), 96);
}
RECT client(HWND h) {
    RECT r{};
    GetClientRect(h, &r);
    return r;
}
LRESULT send(Id id, UINT msg, WPARAM w = 0, LPARAM l = 0) {
    return SendMessageW(controls[id], msg, w, l);
}
int selected() {
    return int(send(List, LB_GETCURSEL));
}
bool custom() {
    return send(Custom, BM_GETCHECK) == BST_CHECKED;
}
int level() {
    return int(send(Slider, TBM_GETPOS));
}
wstring percent(int n) {
    return std::to_wstring(n) + L"%";
}
wstring basename(const wstring &file) {
    return file.substr(file.find_last_of(L"\\/") + 1);
}
void repaint() {
    RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}
void error(const wstring &message) {
    MessageBoxW(window, message.c_str(), L"ForceAutoHDR", MB_ICONERROR);
}
void report(const std::system_error &e) {
    wchar_t message[512]{};
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, e.code().value(), 0,
                   message, 512, nullptr);
    error(L"Could not access the game settings.\n\n" + wstring(message) + L" (" +
          std::to_wstring(e.code().value()) + L")");
}
void theme() {
    DWORD light = 1, bytes = sizeof(light);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &bytes);
    HIGHCONTRASTW hc{sizeof(hc)};
    SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0);
    bool contrast = hc.dwFlags & HCF_HIGHCONTRASTON;
    p = light ? lightTheme : darkTheme;
    if (contrast) {
        auto sys = [](int id) {
            auto c = GetSysColor(id);
            return Color(RGB(GetBValue(c), GetGValue(c), GetRValue(c)));
        };
        p.base = p.card = p.button = p.hover = p.selected = sys(COLOR_WINDOW);
        p.text = p.secondary = p.border = sys(COLOR_WINDOWTEXT);
        p.accent = sys(COLOR_HIGHLIGHT);
        p.onAccent = sys(COLOR_HIGHLIGHTTEXT);
        p.disabled = sys(COLOR_GRAYTEXT);
    }
    DeleteObject(listBrush);
    listBrush = CreateSolidBrush(RGB(p.card >> 16, p.card >> 8, p.card));
    BOOL dark = !light;
    DwmSetWindowAttribute(window, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    DWM_SYSTEMBACKDROP_TYPE style = contrast ? DWMSBT_NONE : DWMSBT_MAINWINDOW;
    mica = SUCCEEDED(DwmSetWindowAttribute(window, DWMWA_SYSTEMBACKDROP_TYPE, &style, sizeof(style))) &&
           !contrast;
    MARGINS frame{mica ? -1 : 0};
    if (FAILED(DwmExtendFrameIntoClientArea(window, &frame)))
        mica = false;
    if (controls[List])
        SetWindowTheme(controls[List], light ? L"Explorer" : L"DarkMode_Explorer", nullptr);
    repaint();
}
void background(Canvas &c) {
    c.clear(p.base, mica ? 0.f : 1.f);
    c.label(editing ? L"Game settings" : L"Games", {24, 16, 320, 59}, p.text, 26, true);
    c.rect({23, 72, 489, 306}, p.border, 8);
    c.rect({24, 73, 488, 305}, p.card, 7);
    if (editing) {
        c.label(basename(path), {44, 86, 468, 118}, p.text, 17, true);
        c.label(path, {44, 116, 468, 142}, p.secondary, 13);
        c.rect({44, 155, 468, 156}, p.border);
        if (custom())
            c.label(percent(level()), {390, 217, 467, 253}, p.text, 15, true, right);
        c.label(custom() ? L"Intensity applies to this file path."
                         : L"Windows will keep the current intensity setting.",
                custom() ? Box{44, 257, 470, 290} : Box{48, 210, 470, 245}, p.secondary, 13);
    } else if (games.empty()) {
        c.label(L"\uE7FC", {44, 116, 468, 171}, p.accent, 38, false, center, true);
        c.label(L"No games added", {44, 178, 468, 210}, p.text, 18, true, center);
        c.label(L"Select Add game to choose an executable.", {32, 209, 480, 239}, p.secondary, 14, false,
                center);
    }
}
void row(DRAWITEMSTRUCT &item) {
    if (item.itemID >= games.size())
        return;
    Canvas c(gfx, item.hDC, item.rcItem, dpi);
    const auto &game = games[item.itemID];
    bool chosen = item.itemState & ODS_SELECTED;
    c.clear(p.card);
    if (chosen) {
        c.rect({3, 3, c.width - 3, c.height - 3}, p.selected, 5);
        c.rect({3, 14, 6, c.height - 14}, p.accent, 1.5f);
    }
    c.label(L"\uE7FC", {12, 0, 50, c.height}, chosen ? p.accent : p.secondary, 20, false, center, true);
    c.label(game.name, {56, 0, c.width - (game.intensity ? 86 : 14), c.height}, p.text, 14, true);
    if (game.intensity)
        c.label(percent(*game.intensity), {c.width - 80, 0, c.width - 18, c.height}, p.secondary, 14, false,
                right);
    if (chosen && GetFocus() == controls[List])
        c.rect({4, 4, c.width - 4, c.height - 4}, p.text, 5, 1);
}
void control(Canvas &c, HWND h, int id, bool hover) {
    bool enabled = IsWindowEnabled(h);
    float w = c.width, b = c.height;
    Color text = enabled ? p.text : p.disabled, focus = p.text;
    if (id == Slider) {
        c.clear(p.card);
        RECT channel{};
        send(Slider, TBM_GETCHANNELRECT, 0, LPARAM(&channel));
        float lo = channel.left * 96.f / dpi, hi = channel.right * 96.f / dpi;
        lo = std::max(lo, 11.f);
        hi = std::min(hi, w - 11.f);
        float x = lo + (hi - lo) * level() / 100.f;
        float y = b / 2;
        c.rect({lo, y - 2, hi, y + 2}, p.disabled, 2);
        if (x > lo)
            c.rect({lo, y - 2, x, y + 2}, p.accent, 2);
        {
            c.rect({x - 10, y - 10, x + 10, y + 10}, p.border, 10);
            c.rect({x - 9, y - 9, x + 9, y + 9}, p.button, 9);
            float r = hover && enabled ? 7.f : 5.5f;
            c.rect({x - r, y - r, x + r, y + r}, p.accent, r);
        }
    } else if (id == Custom) {
        c.clear(p.card);
        c.rect({6, 8, 26, 28}, custom() ? p.accent : p.secondary, 4, custom() ? 0.f : 1.f);
        if (custom())
            c.label(L"\uE73E", {6, 8, 26, 28}, p.onAccent, 13, false, center, true);
        c.label(L"Set HDR intensity", {33, 0, w, b}, text);
    } else {
        c.clear(p.base, mica ? 0.f : 1.f);
        bool primary = (id == Add || id == Save);
        bool pressed = SendMessageW(h, BM_GETSTATE, 0, 0) & BST_PUSHED;
        Color fill = primary ? p.accent : enabled && hover ? p.hover : p.button;
        if (primary && hover && (p.base == lightTheme.base || p.base == darkTheme.base))
            fill = p.onAccent == lightTheme.onAccent ? 0x005ba8 : 0x80d6ff;
        if (pressed && enabled)
            fill = primary ? p.accent : p.selected;
        if (primary)
            text = focus = p.onAccent;
        c.rect({0, 0, w, b}, primary ? fill : p.border, 5);
        c.rect({1, 1, w - 1, b - 1}, fill, 4);
        wchar_t caption[64]{};
        GetWindowTextW(h, caption, 64);
        if (id == Add)
            c.label(L"\uE710", {10, 0, 36, b}, text, 15, false, center, true);
        float offset = pressed ? 1.f : 0.f;
        c.label(caption, {id == Add ? 20.f : 0.f, offset, w, b + offset}, text, 14, primary, center);
    }
    if (GetFocus() == h)
        c.rect({2, 2, w - 2, b - 2}, focus, 3, 1.5f);
}
LRESULT CALLBACK widget(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR) {
    static HWND hot{};
    if (msg == WM_ERASEBKGND)
        return 1;
    if (msg == WM_PAINT || msg == WM_PRINTCLIENT) {
        PAINTSTRUCT ps{};
        HDC dc = msg == WM_PAINT ? BeginPaint(h, &ps) : HDC(w);
        try {
            Canvas c(gfx, dc, client(h), dpi);
            control(c, h, int(id), hot == h);
        } catch (...) {
            PostMessageW(window, WM_CLOSE, 0, 0);
        }
        if (msg == WM_PAINT)
            EndPaint(h, &ps);
        return 0;
    }
    if (msg == WM_MOUSEMOVE && hot != h) {
        hot = h;
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, h, 0};
        TrackMouseEvent(&track);
        InvalidateRect(h, nullptr, FALSE);
    }
    if (msg == WM_MOUSELEAVE) {
        if (hot == h)
            hot = nullptr;
        InvalidateRect(h, nullptr, FALSE);
    }
    auto result = DefSubclassProc(h, msg, w, l);
    switch (msg) {
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
    case WM_ENABLE:
    case BM_SETSTATE:
    case BM_SETCHECK:
    case WM_LBUTTONUP:
    case WM_LBUTTONDOWN:
    case WM_KEYUP:
        InvalidateRect(h, nullptr, FALSE);
        break;
    }
    return result;
}
void arrange() {
    auto place = [](Id id, int x, int y, int w, int h) {
        MoveWindow(controls[id], px(x), px(y), px(w), px(h), TRUE);
    };
    place(Add, 360, 20, 128, 36);
    place(List, 28, 77, 456, 224);
    send(List, LB_SETITEMHEIGHT, 0, px(56));
    place(Remove, 24, 328, 104, 36);
    place(Edit, 348, 328, 140, 36);
    place(Custom, 42, 170, 260, 36);
    place(Slider, 40, 215, 356, 40);
    place(Cancel, 268, 328, 104, 36);
    place(Save, 384, 328, 104, 36);
}
void buildControls() {
    auto add = [](Id id, const wchar_t *name, DWORD style = BS_PUSHBUTTON, const wchar_t *type = L"BUTTON") {
        auto h = CreateWindowExW(0, type, name, WS_CHILD | WS_TABSTOP | style, 0, 0, 0, 0, window,
                                 HMENU(INT_PTR(id)), GetModuleHandleW(nullptr), nullptr);
        if (!h)
            throw std::system_error(GetLastError(), std::system_category());
        controls[id] = h;
        if (id != List)
            SetWindowSubclass(h, widget, id, 0);
    };
    add(Add, L"Add game");
    add(List, L"Games", LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | WS_VSCROLL,
        L"LISTBOX");
    add(Remove, L"Remove");
    add(Edit, L"Edit intensity");
    add(Custom, L"Set HDR intensity", BS_AUTOCHECKBOX);
    add(Slider, L"HDR intensity", TBS_NOTICKS, TRACKBAR_CLASSW);
    send(Slider, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
    send(Slider, TBM_SETPAGESIZE, 0, 10);
    add(Cancel, L"Cancel");
    add(Save, L"Save");
    arrange();
}
void page(bool editor) {
    editing = editor;
    for (int i = Add; i < End; i++) {
        bool visible = (i >= Custom) == editor && (i != List || !games.empty());
        ShowWindow(controls[i], visible ? SW_SHOWNA : SW_HIDE);
    }
    EnableWindow(controls[Edit], selected() >= 0);
    EnableWindow(controls[Remove], selected() >= 0);
    ShowWindow(controls[Slider], editing && custom() ? SW_SHOWNA : SW_HIDE);
    SetFocus(controls[editor ? Custom : games.empty() ? Add : List]);
    repaint();
}
void refresh(const wstring &preferred = {}) {
    auto next = profiles.games();
    send(List, LB_RESETCONTENT);
    games = std::move(next);
    int index = 0;
    for (auto &g : games) {
        auto i = send(List, LB_ADDSTRING, 0, LPARAM(g.name.c_str()));
        if (!_wcsicmp(preferred.c_str(), g.name.c_str()))
            index = int(i);
    }
    if (!games.empty())
        send(List, LB_SETCURSEL, index);
    page(false);
}
void require(HRESULT hr) {
    if (FAILED(hr))
        throw std::system_error(int(hr), std::system_category());
}
wstring pick() {
    ComPtr<IFileOpenDialog> dialog;
    require(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)));
    COMDLG_FILTERSPEC filter{L"Game executable", L"*.exe"};
    require(dialog->SetFileTypes(1, &filter));
    require(dialog->SetTitle(L"Select the game executable"));
    require(dialog->SetOptions(FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST |
                               FOS_DONTADDTORECENT));
    auto status = dialog->Show(window);
    if (status == HRESULT_FROM_WIN32(ERROR_CANCELLED))
        return {};
    require(status);
    ComPtr<IShellItem> file;
    require(dialog->GetResult(&file));
    PWSTR value{};
    require(file->GetDisplayName(SIGDN_FILESYSPATH, &value));
    wstring result(value);
    CoTaskMemFree(value);
    return result;
}
void edit(const Game *existing) {
    auto file = existing ? existing->path : L"";
    if (file.empty())
        file = pick();
    if (file.empty())
        return;
    auto name = basename(file);
    if (name.size() <= 4 || _wcsicmp(name.c_str() + name.size() - 4, L".exe")) {
        error(L"Choose an executable file (.exe).");
        return;
    }
    if (existing && _wcsicmp(name.c_str(), existing->name.c_str())) {
        error(L"Select " + existing->name + L" to set its intensity.");
        return;
    }
    auto n = profiles.intensity(file);
    path = file;
    SetWindowTextW(controls[Custom], (L"Set HDR intensity for " + file).c_str());
    send(Custom, BM_SETCHECK, existing || n ? BST_CHECKED : BST_UNCHECKED);
    send(Slider, TBM_SETPOS, TRUE, n.value_or(50));
    page(true);
}
void action(int id, int event) {
    if (id == IDCANCEL) {
        if (editing)
            page(false);
        else
            DestroyWindow(window);
        return;
    }
    if (editing) {
        if (id == Custom) {
            ShowWindow(controls[Slider], editing && custom() ? SW_SHOWNA : SW_HIDE);
            repaint();
        } else if (id == Cancel)
            page(false);
        else if (id == Save) {
            profiles.apply(path, custom() ? std::optional<int>(level()) : std::nullopt);
            refresh(basename(path));
        }
        return;
    }
    if (id == Add) {
        edit(nullptr);
        return;
    }
    int i = selected();
    if (i < 0 || i >= int(games.size()))
        return;
    if (id == Edit || (id == List && event == LBN_DBLCLK))
        edit(&games[i]);
    if (id == Remove) {
        wstring name = games[i].name;
        auto message = L"Remove the Auto HDR override for " + name +
                       L"?\n\nWindows will keep any saved intensity settings.";
        if (MessageBoxW(window, message.c_str(), L"Remove game",
                        MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) == IDYES) {
            profiles.remove(name);
            refresh();
        }
    }
}

constexpr DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
RECT dimensions() {
    RECT r{0, 0, px(width), px(height)};
    AdjustWindowRectExForDpi(&r, style, FALSE, 0, dpi);
    return {0, 0, r.right - r.left, r.bottom - r.top};
}
LRESULT CALLBACK procedure(HWND h, UINT msg, WPARAM w, LPARAM l) try {
    switch (msg) {
    case WM_CREATE:
        window = h;
        dpi = GetDpiForWindow(h);
        buildControls();
        theme();
        page(false);
        refresh();
        return 0;
    case WM_DPICHANGED: {
        dpi = HIWORD(w);
        auto suggested = reinterpret_cast<RECT *>(l);
        auto size = dimensions();
        SetWindowPos(h, nullptr, suggested->left, suggested->top, size.right, size.bottom,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        arrange();
        repaint();
        return 0;
    }
    case WM_SETTINGCHANGE:
    case WM_DWMCOMPOSITIONCHANGED:
        theme();
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PRINTCLIENT:
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc = msg == WM_PAINT ? BeginPaint(h, &ps) : HDC(w);
        try {
            Canvas c(gfx, dc, client(h), dpi);
            background(c);
        } catch (...) {
            if (msg == WM_PAINT)
                EndPaint(h, &ps);
            throw;
        }
        if (msg == WM_PAINT)
            EndPaint(h, &ps);
        return 0;
    }
    case WM_MEASUREITEM:
        reinterpret_cast<MEASUREITEMSTRUCT *>(l)->itemHeight = px(56);
        return TRUE;
    case WM_DRAWITEM:
        row(*reinterpret_cast<DRAWITEMSTRUCT *>(l));
        return TRUE;
    case WM_CTLCOLORLISTBOX:
        return LRESULT(listBrush);
    case WM_HSCROLL:
        InvalidateRect(h, nullptr, FALSE);
        InvalidateRect(controls[Slider], nullptr, FALSE);
        return 0;
    case WM_COMMAND:
        action(LOWORD(w), HIWORD(w));
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, w, l);
} catch (const std::system_error &e) {
    report(e);
    return msg == WM_CREATE && !controls[Save] ? -1 : 0;
} catch (...) {
    error(L"Unable to display the application.");
    PostQuitMessage(1);
    return 0;
}
int run(HINSTANCE instance, int show) {
    if (!gfx.start())
        return 1;
    INITCOMMONCONTROLSEX init{sizeof(init), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&init);
    WNDCLASSW wc{};
    wc.hInstance = instance;
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCE(1));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpfnWndProc = procedure;
    wc.lpszClassName = L"AutoHdrProfiles";
    if (!RegisterClassW(&wc))
        return 1;
    dpi = GetDpiForSystem();
    auto size = dimensions();
    RECT area{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    if (!CreateWindowExW(0, wc.lpszClassName, L"ForceAutoHDR", style,
                         (area.left + area.right - size.right) / 2,
                         (area.top + area.bottom - size.bottom) / 2, size.right, size.bottom, nullptr,
                         nullptr, instance, nullptr))
        return 1;
    ShowWindow(window, show);
    MSG m{};
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (m.message == WM_KEYDOWN) {
            if (m.wParam == VK_RETURN) {
                int id = GetDlgCtrlID(m.hwnd);
                if (id == List)
                    id = Edit;
                else if (id == Slider || id == Custom)
                    id = Save;
                if (id >= Add && id < End && IsWindowEnabled(controls[id]))
                    send(Id(id), BM_CLICK);
                continue;
            }
            if (m.wParam == VK_DELETE && m.hwnd == controls[List]) {
                send(Remove, BM_CLICK);
                continue;
            }
        }
        if (!IsDialogMessageW(window, &m)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
    DeleteObject(listBrush);
    return int(m.wParam);
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
        return 1;
    int result = run(instance, show);
    CoUninitialize();
    return result;
}
