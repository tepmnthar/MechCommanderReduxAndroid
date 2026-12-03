#include "LauncherStore.h"
#include <shobjidl.h>
#include <shellapi.h>
#include <commctrl.h>
#include <memory>
#include <thread>

using namespace launcher;
namespace {
constexpr UINT ProgressMessage = WM_APP + 1, DoneMessage = WM_APP + 2, ShowSettings = WM_APP + 3;
constexpr int Game = 101, Browse = 102, Package = 201, Import = 202, Enabled = 203, Start = 301, Status = 401;
HWND window;
HFONT font;
int scale = 96;
std::unique_ptr<Store> store;
std::unique_ptr<Engine> engine;
Settings settings;
std::thread worker;
bool busy = false;
struct Result { bool importing = false, applying = true; Selection selection; fs::path run; std::string error; };
int Px(int x) { return MulDiv(x, scale, 96); }
std::wstring DisplayPath(const fs::path& path) {
    auto value = path.wstring();
    if (value.rfind(L"\\\\?\\UNC\\", 0) == 0) return L"\\\\" + value.substr(8);
    if (value.rfind(L"\\\\?\\", 0) == 0) return value.substr(4);
    return value;
}
void ErrorBox(const std::string& error) {
    ShowWindow(window, SW_RESTORE);
    MessageBoxW(window, Wide(error).c_str(), L"MechCommander Gold", MB_OK | MB_ICONERROR);
}
void Refresh() {
    SetDlgItemTextW(window, Game, DisplayPath(settings.draft.game).c_str());
    const auto title = settings.draft.digest.empty() ? L"尚未导入（可不启用本地化直接运行）" :
        Wide(settings.draft.title + "  [" + settings.draft.locale + "]");
    SetDlgItemTextW(window, Package, title.c_str());
    CheckDlgButton(window, Enabled, settings.draft.enabled ? BST_CHECKED : BST_UNCHECKED);
    for (int id : {Browse, Import, Enabled, Start}) EnableWindow(GetDlgItem(window, id), !busy);
    EnableWindow(GetDlgItem(window, Enabled), !busy && !settings.draft.digest.empty());
    SetDlgItemTextW(window, Start, engine->Running() ? L"应用设置并重启游戏" : L"开始游戏");
}
void ReportProgress(const wchar_t* text) {
    auto message = new std::wstring(text);
    if (!PostMessageW(window, ProgressMessage, 0, reinterpret_cast<LPARAM>(message))) delete message;
}
fs::path Pick(bool folder) {
    IFileOpenDialog* dialog = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog));
    if (FAILED(hr)) throw std::runtime_error("Cannot open Windows file picker");
    DWORD flags = 0; dialog->GetOptions(&flags);
    dialog->SetOptions(flags | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR |
        (folder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST));
    dialog->SetTitle(folder ? L"选择包含 SYSTEM.CFG 和 MCX.EXE 的游戏目录" : L"导入本地化 ZIP");
    COMDLG_FILTERSPEC filter{L"本地化 ZIP", L"*.zip"};
    if (!folder) dialog->SetFileTypes(1, &filter);
    fs::path result;
    hr = dialog->Show(window);
    if (SUCCEEDED(hr)) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dialog->GetResult(&item))) {
            PWSTR name = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &name))) { result = name; CoTaskMemFree(name); }
            item->Release();
        }
    }
    dialog->Release();
    if (FAILED(hr) && hr != HRESULT_FROM_WIN32(ERROR_CANCELLED)) throw std::runtime_error("Windows file picker failed");
    return result;
}
void Begin(bool importing, const fs::path& zip = {}, bool automatic = false) {
    if (busy) return;
    const auto selected = automatic ? settings.active : settings.draft;
    if (!importing && engine->Running()) {
        const auto& old = settings.active;
        if (old.game == selected.game && old.enabled == selected.enabled && (!old.enabled || old.digest == selected.digest)) {
            SetDlgItemTextW(window, Status, L"相同配置的游戏已在运行，无需重新启动。"); return;
        }
        if (MessageBoxW(window, L"应用设置将重新启动游戏，未保存的进度会丢失。是否继续？",
            L"应用并重启", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;
    }
    busy = true; Refresh(); SetDlgItemTextW(window, Status, L"正在准备…");
    worker = std::thread([importing, zip, selected, automatic] {
        auto result = new Result; result->importing = importing; result->applying = !automatic; result->selection = selected;
        try {
            if (importing) result->selection = store->Import(zip, selected, ReportProgress);
            else result->run = store->Prepare(selected, ReportProgress);
        } catch (const std::exception& e) { result->error = e.what(); }
        PostMessageW(window, DoneMessage, 0, reinterpret_cast<LPARAM>(result));
    });
}
void Control(const wchar_t* type, const wchar_t* text, DWORD style, int id, int x, int y, int w, int h) {
    HWND child = CreateWindowExW(type == std::wstring(L"EDIT") ? WS_EX_CLIENTEDGE : 0, type, text,
        WS_CHILD | WS_VISIBLE | style, Px(x), Px(y), Px(w), Px(h), window,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
    SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
}
LRESULT CALLBACK Procedure(HWND hwnd, UINT message, WPARAM wp, LPARAM lp) {
    try {
        switch (message) {
        case WM_CTLCOLORSTATIC:
            SetBkColor(reinterpret_cast<HDC>(wp), GetSysColor(COLOR_WINDOW));
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
        case WM_CREATE: {
            window = hwnd;
            HDC dc = GetDC(hwnd); scale = GetDeviceCaps(dc, LOGPIXELSX); ReleaseDC(hwnd, dc);
            font = CreateFontW(-Px(16), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
            Control(L"STATIC", L"MechCommander Gold", 0, 0, 24, 18, 630, 28);
            Control(L"STATIC", L"游戏目录（存档和游戏设置也保存在此目录）", 0, 0, 24, 62, 620, 24);
            Control(L"EDIT", L"", ES_READONLY | ES_AUTOHSCROLL | WS_TABSTOP, Game, 24, 90, 518, 30);
            Control(L"BUTTON", L"选择目录…", WS_TABSTOP, Browse, 552, 90, 112, 30);
            Control(L"STATIC", L"本地化包", 0, 0, 24, 143, 620, 24);
            Control(L"EDIT", L"", ES_READONLY | ES_AUTOHSCROLL | WS_TABSTOP, Package, 24, 172, 518, 30);
            Control(L"BUTTON", L"导入 ZIP…", WS_TABSTOP, Import, 552, 172, 112, 30);
            Control(L"BUTTON", L"启用本地化", BS_AUTOCHECKBOX | WS_TABSTOP, Enabled, 24, 216, 180, 28);
            Control(L"STATIC", L"导入后会保存内部副本，原 ZIP 可以移走。更新译文时请重新导入。", 0, 0, 24, 260, 640, 44);
            Control(L"STATIC", L"设置与缓存位于程序旁的 launcher-data。关闭游戏后可整体搬迁。", 0, 0, 24, 307, 640, 44);
            Control(L"BUTTON", L"开始游戏", BS_DEFPUSHBUTTON | WS_TABSTOP, Start, 424, 363, 240, 38);
            Control(L"STATIC", L"请选择游戏目录，可选导入本地化 ZIP。", 0, Status, 24, 421, 640, 44);
            SetTimer(hwnd, 1, 500, nullptr); return 0;
        }
        case WM_COMMAND:
            if (busy) return 0;
            switch (LOWORD(wp)) {
            case Browse: {
                auto path = Pick(true);
                if (!path.empty()) {
                    Store::ValidateGame(path);
                    auto updated = settings; updated.draft.game = path; store->Save(updated); settings = updated; Refresh();
                }
                break;
            }
            case Import: { auto path = Pick(false); if (!path.empty()) Begin(true, path); break; }
            case Enabled: {
                auto updated = settings; updated.draft.enabled = IsDlgButtonChecked(hwnd, Enabled) == BST_CHECKED;
                store->Save(updated); settings = updated; Refresh(); break;
            }
            case IDOK:
            case Start: Begin(false); break;
            }
            return 0;
        case ProgressMessage: {
            std::unique_ptr<std::wstring> text(reinterpret_cast<std::wstring*>(lp));
            SetDlgItemTextW(hwnd, Status, text->c_str()); return 0;
        }
        case DoneMessage: {
            std::unique_ptr<Result> result(reinterpret_cast<Result*>(lp));
            worker.join(); busy = false;
            if (!result->error.empty()) { Refresh(); SetDlgItemTextW(hwnd, Status, L"操作失败，原有设置和有效本地化包已保留。"); ErrorBox(result->error); return 0; }
            if (result->importing) {
                auto updated = settings; updated.draft = result->selection;
                store->Save(updated); settings = updated;
                SetDlgItemTextW(hwnd, Status, L"导入成功。开始游戏或应用并重启后生效。");
            } else {
                engine->Stop();
                engine->Start(result->selection, result->run);
                auto updated = settings; updated.active = result->selection; updated.configured = true;
                if (result->applying) updated.draft = result->selection;
                try { store->Save(updated); } catch (...) { engine->Stop(); throw; }
                settings = updated;
                store->PruneRuns(engine->Run());
                SetDlgItemTextW(hwnd, Status, L"游戏运行中。恢复此窗口可更改设置，关闭此窗口会将它最小化。");
                ShowWindow(hwnd, SW_MINIMIZE);
            }
            Refresh(); return 0;
        }
        case WM_TIMER:
            if (!busy && engine->Poll()) {
                store->PruneRuns({}); Refresh(); ShowWindow(hwnd, SW_RESTORE);
                const auto text = L"游戏已退出（代码 " + std::to_wstring(engine->ExitCode()) + L"）。可修改设置或再次开始。";
                SetDlgItemTextW(hwnd, Status, text.c_str());
            }
            return 0;
        case ShowSettings: ShowWindow(hwnd, SW_RESTORE); SetForegroundWindow(hwnd); return 0;
        case WM_CLOSE:
            if (busy) { SetDlgItemTextW(hwnd, Status, L"正在处理，请完成后关闭。可以先将窗口最小化。"); return 0; }
            if (engine->Running()) { ShowWindow(hwnd, SW_MINIMIZE); return 0; }
            DestroyWindow(hwnd); return 0;
        case WM_DESTROY: KillTimer(hwnd, 1); DeleteObject(font); PostQuitMessage(0); return 0;
        }
    } catch (const std::exception& e) { Refresh(); ErrorBox(e.what()); }
    return DefWindowProcW(hwnd, message, wp, lp);
}
}
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR arguments, int) {
    HANDLE mutex = nullptr;
    try {
        std::wstring location(32768, L'\0');
        DWORD length = GetModuleFileNameW(nullptr, location.data(), DWORD(location.size()));
        if (!length || length >= location.size()) throw std::runtime_error("Cannot locate launcher");
        location.resize(length); const auto directory = fs::path(location).parent_path();
        auto identity = Absolute(directory).wstring();
        for (auto& c : identity) c = towlower(c);
        const auto name = L"MCGLauncher-" + std::to_wstring(std::hash<std::wstring>{}(identity));
        mutex = CreateMutexW(nullptr, FALSE, (L"Local\\" + name).c_str());
        if (!mutex) throw std::runtime_error("Cannot create launcher lock");
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            for (int i = 0; i < 50; ++i) {
                if (auto existing = FindWindowW(name.c_str(), nullptr)) { PostMessageW(existing, ShowSettings, 0, 0); break; }
                Sleep(100);
            }
            CloseHandle(mutex); return 0;
        }
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_STANDARD_CLASSES}; InitCommonControlsEx(&controls);
        store = std::make_unique<Store>(directory / "launcher-data");
        settings = store->Load();
        engine = std::make_unique<Engine>(directory / "MCRedux.exe", store->Root());
        store->PruneRuns(engine->Run());
        WNDCLASSW wc{}; wc.lpfnWndProc = Procedure; wc.hInstance = instance; wc.lpszClassName = name.c_str();
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1); RegisterClassW(&wc);
        HDC dc = GetDC(nullptr); scale = GetDeviceCaps(dc, LOGPIXELSX); ReleaseDC(nullptr, dc);
        RECT rect{0, 0, Px(690), Px(480)};
        const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
        AdjustWindowRectEx(&rect, style, FALSE, WS_EX_CONTROLPARENT);
        window = CreateWindowExW(WS_EX_CONTROLPARENT, name.c_str(), L"MechCommander Gold 启动器", style,
            CW_USEDEFAULT, CW_USEDEFAULT, rect.right - rect.left, rect.bottom - rect.top, nullptr, nullptr, instance, nullptr);
        if (!window) throw std::runtime_error("Cannot create launcher window");
        Refresh(); ShowWindow(window, SW_SHOW);
        if (settings.configured && !engine->Running() && std::wstring(arguments).find(L"--settings") == std::wstring::npos) Begin(false, {}, true);
        if (engine->Running()) SetDlgItemTextW(window, Status, L"已接管仍在运行的游戏，可继续管理设置。");
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (!IsDialogMessageW(window, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        }
        CoUninitialize(); CloseHandle(mutex); return 0;
    } catch (const std::exception& e) {
        MessageBoxW(nullptr, Wide(e.what()).c_str(), L"启动器无法启动", MB_ICONERROR);
        if (mutex) CloseHandle(mutex); return 1;
    }
}
