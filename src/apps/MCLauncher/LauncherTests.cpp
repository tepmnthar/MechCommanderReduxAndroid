#include "LauncherStore.h"
#include <fstream>
#include <iostream>
#include <shellapi.h>

using namespace launcher;
void Check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
void Write(const fs::path& path, const std::string& text) { fs::create_directories(path.parent_path()); std::ofstream(path, std::ios::binary) << text; }
std::string Read(const fs::path& path) { std::ifstream in(path, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
const auto Quiet = [](const wchar_t*) {};
template<class F> void Fails(F f, const char* message) { bool failed = false; try { f(); } catch (...) { failed = true; } Check(failed, message); }
int wmain(int argc, wchar_t** argv) {
    // The same binary acts as a controllable child process for the engine lease tests.
    if (argc > 2 && std::wstring(argv[1]) == L"--data") {
        Write(fs::path(argv[2]) / "child-started", "ready");
        for (;;) Sleep(100);
    }
    try {
        Check(argc == 3, "Usage: launcher_tests <localization.zip> <work-directory>");
        const auto root = Absolute(fs::path(argv[2]) / (L"启动器 验证-" + std::to_wstring(GetCurrentProcessId())));
        Check(!fs::exists(root), "Use a fresh test work directory");
        fs::create_directories(root);
        auto game = root / L"游戏 目录"; fs::create_directories(game / "data" / "savegame");
        Write(game / "SYSTEM.CFG", "test"); Write(game / "MCX.EXE", "test");
        Store store(root / "launcher-data");
        Check(!store.Load().configured, "fresh install must show settings");
        auto source = root / L"本地化 副本.zip"; fs::copy_file(Absolute(argv[1]), source);
        Selection selection; selection.game = game;
        selection = store.Import(source, selection, Quiet);
        Settings settings{selection, selection, true}; store.Save(settings);
        Check(store.Load().active.digest == selection.digest && store.Load().draft.game == game, "settings roundtrip");
        fs::remove(source);
        auto run = store.Prepare(selection, Quiet);
        Check(fs::is_regular_file(run / "prepared.json"), "imported copy survives deleted source");
        auto second = store.Prepare(selection, Quiet);
        Check(run != second, "fresh launch must not reuse run");
        fs::remove_all(store.Root() / "cache" / "packages");
        Check(fs::exists(store.Prepare(selection, Quiet) / "prepared.json"), "cache recovery");
        fs::path payload;
        for (auto& e : fs::recursive_directory_iterator(store.Root() / "cache" / "packages"))
            if (e.is_regular_file() && e.path().extension() == L".json") { payload = e.path(); break; }
        if (!payload.empty()) Write(payload, "corrupt");
        Check(fs::exists(store.Prepare(selection, Quiet) / "prepared.json"), "corrupt cache recovery");
        Write(root / "bad.zip", "not a zip");
        Fails([&]{ store.Import(root / "bad.zip", selection, Quiet); }, "invalid ZIP accepted");
        Check(store.Load().active.digest == selection.digest, "failed import changed settings");
        Write(store.Root() / "packages" / "import-interrupted.zip", "partial");
        selection = store.Import(Absolute(argv[1]), selection, Quiet);
        Check(!fs::exists(store.Root() / "packages" / "import-interrupted.zip"), "interrupted import not cleaned");
        auto disabled = selection; disabled.enabled = false;
        Check(store.Prepare(disabled, Quiet).empty(), "disabled localization prepared a run");
        Fails([&]{ Store::ValidateGame(root); }, "invalid game directory accepted");
        auto longRoot = root;
        for (int i = 0; i < 12; ++i) longRoot /= L"长路径 Windows 验证目录";
        Store longStore(longRoot / "launcher-data");
        auto longSelection = longStore.Import(Absolute(argv[1]), selection, Quiet);
        Check(fs::exists(longStore.Prepare(longSelection, Quiet) / "prepared.json"), "long Unicode cache path failed");
        const std::wstring tricky = L"C:\\有 空格\\尾部\\";
        int parsedCount = 0;
        auto parsed = CommandLineToArgvW((L"test " + Quote(tricky)).c_str(), &parsedCount);
        Check(parsed && parsedCount == 2 && parsed[1] == tricky, "Windows argument quoting"); LocalFree(parsed);
        const auto executable = root / "MCRedux.exe"; fs::copy_file(Absolute(argv[0]), executable);
        {
            Engine first(executable, store.Root()); first.Start(selection, run);
            for (int i = 0; i < 100 && !fs::exists(game / "child-started"); ++i) Sleep(20);
            Check(first.Running() && fs::exists(game / "child-started"), "child process did not start with Unicode arguments");
            Fails([&]{ first.Start(selection, second); }, "duplicate engine allowed");
            Fails([&]{ auto bad = selection; bad.digest = std::string(64, '0'); store.Prepare(bad, Quiet); }, "missing retained package accepted");
            Check(first.Running(), "failed preparation killed current engine");
        } // Simulates launcher disappearing while game remains alive.
        {
            Engine recovered(executable, store.Root());
            Check(recovered.Running() && recovered.Run() == run, "failed to reattach after launcher exit");
            store.PruneRuns(recovered.Run());
            Check(fs::exists(run) && !fs::exists(second), "pruning removed active run or kept abandoned run");
            recovered.Stop(); Check(!recovered.Running(), "confirmed restart did not stop old engine");
            auto fresh = store.Prepare(selection, Quiet); recovered.Start(selection, fresh);
            Check(recovered.Run() != run, "restart reused a mutable run"); recovered.Stop();
        }
        // Moving the entire directory preserves selections and retained ZIPs, using relative package storage.
        auto moved = root / "moved-data"; fs::rename(store.Root(), moved);
        Store relocated(moved);
        Check(fs::exists(relocated.Prepare(relocated.Load().active, Quiet) / "prepared.json"), "relocated store failed");
        std::cout << "PASS: import, settings, deleted source, invalid/interrupted import, cache recovery, Unicode/long paths, process recovery, restart, pruning and relocation\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << "FAIL: " << e.what() << '\n'; return 1; }
}
