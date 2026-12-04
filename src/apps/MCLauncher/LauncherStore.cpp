#include "LauncherStore.h"
#include "Localization.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace launcher {
namespace {
std::string Error(const char* what) { return std::string(what) + " (Windows " + std::to_string(GetLastError()) + ")"; }
std::string Unique() {
    static unsigned count = 0;
    return std::to_string(GetCurrentProcessId()) + "-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "-" + std::to_string(++count);
}
bool Digest(const std::string& value) {
    return value.size() == 64 && value.find_first_not_of("0123456789abcdef") == std::string::npos;
}
Json ReadJson(const fs::path& path) {
    if (fs::file_size(path) > 1024 * 1024) throw std::runtime_error("Settings file is too large");
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot read settings");
    return Json::parse(in);
}
void AtomicJson(const fs::path& path, const Json& value) {
    fs::create_directories(path.parent_path());
    auto tmp = path; tmp += L".tmp";
    const auto bytes = value.dump(2);
    HANDLE file = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) throw std::runtime_error(Error("Cannot save settings"));
    DWORD written = 0;
    const bool ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) &&
        written == bytes.size() && FlushFileBuffers(file);
    CloseHandle(file);
    if (!ok || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error(Error("Cannot publish settings"));
}
Json Encode(const Selection& s) {
    return {{"game", Utf8(s.game.wstring())}, {"enabled", s.enabled}, {"digest", s.digest},
        {"title", s.title}, {"locale", s.locale}};
}
Selection Decode(const Json& j) {
    Selection s;
    s.game = Wide(j.value("game", "")); s.enabled = j.value("enabled", false);
    s.digest = j.value("digest", ""); s.title = j.value("title", ""); s.locale = j.value("locale", "");
    if ((!s.digest.empty() && !Digest(s.digest)) || (s.enabled && s.digest.empty()))
        throw std::runtime_error("Invalid saved package digest");
    return s;
}
uint64_t Created(HANDLE process) {
    FILETIME a{}, b{}, c{}, d{};
    if (!GetProcessTimes(process, &a, &b, &c, &d)) throw std::runtime_error(Error("Cannot identify game process"));
    return uint64_t(a.dwHighDateTime) << 32 | a.dwLowDateTime;
}
void Probe(const fs::path& dir) {
    const auto path = dir / (".mcg-write-check-" + Unique());
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
        FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (file == INVALID_HANDLE_VALUE) throw std::runtime_error("Directory is not writable: " + Utf8(dir.wstring()));
    CloseHandle(file);
}
}
std::string Utf8(const std::wstring& value) {
    if (value.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), int(value.size()), nullptr, 0, nullptr, nullptr);
    if (!n) throw std::runtime_error("Invalid Unicode path");
    std::string out(n, '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), int(value.size()), out.data(), n, nullptr, nullptr);
    return out;
}
std::wstring Wide(const std::string& value) {
    if (value.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), int(value.size()), nullptr, 0);
    if (!n) throw std::runtime_error("Invalid UTF-8 text");
    std::wstring out(n, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), int(value.size()), out.data(), n);
    return out;
}
fs::path Absolute(const fs::path& path) {
    auto value = fs::absolute(path).lexically_normal().make_preferred().wstring();
    if (value.rfind(L"\\\\?\\", 0) == 0) return value;
    if (value.rfind(L"\\\\", 0) == 0) return L"\\\\?\\UNC\\" + value.substr(2);
    return L"\\\\?\\" + value;
}
std::wstring Quote(const std::wstring& argument) {
    std::wstring out = L"\""; size_t slashes = 0;
    for (wchar_t c : argument) {
        if (c == L'\\') { ++slashes; continue; }
        out.append(slashes * (c == L'"' ? 2 : 1), L'\\'); slashes = 0;
        if (c == L'"') out += L'\\';
        out += c;
    }
    out.append(slashes * 2, L'\\'); return out + L'"';
}
Store::Store(fs::path root) : root_(Absolute(root)) { fs::create_directories(root_); Probe(root_); }
Settings Store::Load() const {
    if (!fs::exists(root_ / "settings.json")) return {};
    const auto j = ReadJson(root_ / "settings.json");
    if (j.at("version") != 1) throw std::runtime_error("Unsupported launcher settings version");
    return {Decode(j.at("active")), Decode(j.at("draft")), j.at("configured").get<bool>()};
}
void Store::Save(const Settings& settings) const {
    AtomicJson(root_ / "settings.json", {{"version", 1}, {"configured", settings.configured},
        {"active", Encode(settings.active)}, {"draft", Encode(settings.draft)}});
}
Selection Store::Import(const fs::path& zip, Selection selection, const Progress& progress) const {
    const auto packages = root_ / "packages"; fs::create_directories(packages);
    // The UI serializes imports; startup can safely discard incomplete copies.
    for (const auto& entry : fs::directory_iterator(packages))
        if (entry.path().filename().wstring().rfind(L"import-", 0) == 0 && entry.is_regular_file()) fs::remove(entry.path());
    auto temporary = packages / ("import-" + Unique() + ".zip");
    try {
        progress(L"正在复制本地化 ZIP…");
        std::ifstream in(Absolute(zip), std::ios::binary);
        std::ofstream out(temporary, std::ios::binary);
        if (!in || !out) throw std::runtime_error("Cannot open localization ZIP or internal copy");
        std::array<char, 65536> bytes; uint64_t total = 0;
        while (in) {
            in.read(bytes.data(), bytes.size()); const auto n = in.gcount(); total += n;
            if (total > 1024ull * 1024 * 1024) throw std::runtime_error("ZIP exceeds 1 GiB");
            out.write(bytes.data(), n);
        }
        if (!in.eof() || !out) throw std::runtime_error("ZIP copy interrupted");
        out.close(); if (!out) throw std::runtime_error("Cannot finish ZIP copy");
        progress(L"正在校验本地化包及资源摘要…");
        std::string error;
        auto pack = mcloc::Package::Import(temporary, root_ / "cache" / "packages", error);
        if (!pack) throw std::runtime_error(error);
        const auto destination = packages / (pack->Digest() + ".zip");
        if (!MoveFileExW(temporary.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error(Error("Cannot retain localization ZIP"));
        selection.enabled = true; selection.digest = pack->Digest(); selection.title = pack->Title(); selection.locale = pack->Locale();
        return selection;
    } catch (...) { std::error_code ec; fs::remove(temporary, ec); throw; }
}
void Store::ValidateGame(const fs::path& game) {
    if (game.empty()) throw std::runtime_error("请先选择游戏目录。");
    auto path = Absolute(game);
    if (!fs::is_regular_file(path / "SYSTEM.CFG") || !fs::is_regular_file(path / "MCX.EXE"))
        throw std::runtime_error("请选择同时包含 SYSTEM.CFG 和 MCX.EXE 的完整游戏目录。");
    Probe(path);
    if (fs::is_directory(path / "data" / "savegame")) Probe(path / "data" / "savegame");
}
fs::path Store::Prepare(const Selection& selection, const Progress& progress) const {
    ValidateGame(selection.game);
    if (!selection.enabled) return {};
    if (!Digest(selection.digest)) throw std::runtime_error("请先导入本地化 ZIP。");
    progress(L"正在验证内部 ZIP 并准备本次游戏…");
    std::string error;
    auto pack = mcloc::Package::Import(root_ / "packages" / (selection.digest + ".zip"), root_ / "cache" / "packages", error);
    if (!pack) throw std::runtime_error(error);
    if (pack->Digest() != selection.digest) throw std::runtime_error("Internal ZIP digest changed; please reimport the package");
    auto run = pack->PrepareRun(root_ / "cache" / "runs", error);
    if (!run) throw std::runtime_error(error);
    return run->Root();
}
void Store::PruneRuns(const fs::path& keep) const {
    // A game inherits this lock. Even a crash between process creation and lease publication
    // cannot make an unrecorded live run look disposable.
    if (keep.empty()) {
        HANDLE lock = CreateFileW((root_ / "engine.lock").c_str(), GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (lock == INVALID_HANDLE_VALUE) return;
        CloseHandle(lock);
    }
    const auto parent = root_ / "cache" / "runs";
    if (!fs::exists(parent)) return;
    for (const auto& entry : fs::directory_iterator(parent)) {
        if (entry.path() == keep || entry.path().filename().wstring().rfind(L"run-", 0) != 0) continue;
        // Never traverse a junction supplied in place of a cache directory.
        if (GetFileAttributesW(entry.path().c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        std::error_code ec; fs::remove_all(entry.path(), ec);
    }
}
Engine::Engine(fs::path executable, fs::path store) : executable_(Absolute(executable)), store_(Absolute(store)) {
    const auto lease = store_ / "engine.json";
    if (!fs::exists(lease)) return;
    const auto j = ReadJson(lease);
    HANDLE candidate = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE, FALSE, j.at("pid").get<DWORD>());
    if (!candidate) {
        if (GetLastError() != ERROR_INVALID_PARAMETER) throw std::runtime_error(Error("Cannot check previous game; its run will be preserved"));
        return;
    }
    try {
        std::wstring image(32768, L'\0'); DWORD size = DWORD(image.size());
        const bool matched = WaitForSingleObject(candidate, 0) == WAIT_TIMEOUT &&
            Created(candidate) == j.at("created").get<uint64_t>() &&
            QueryFullProcessImageNameW(candidate, 0, image.data(), &size);
        image.resize(size);
        if (matched && fs::equivalent(Absolute(image), executable_)) {
            if (j.value("starting", false)) {
                HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_QUERY_LIMITED_INFORMATION, FALSE, j.at("thread").get<DWORD>());
                if (thread) {
                    if (GetProcessIdOfThread(thread) == j.at("pid").get<DWORD>()) ResumeThread(thread);
                    CloseHandle(thread);
                }
            }
            process_ = candidate; run_ = Wide(j.value("run", "")); return;
        }
        CloseHandle(candidate);
    } catch (...) { CloseHandle(candidate); throw; }
}
Engine::~Engine() { if (process_) CloseHandle(process_); }
bool Engine::Running() const { return process_ && WaitForSingleObject(process_, 0) == WAIT_TIMEOUT; }
bool Engine::Poll() {
    if (!process_ || Running()) return false;
    GetExitCodeProcess(process_, &exitCode_); CloseHandle(process_); process_ = nullptr;
    std::error_code ec; fs::remove(store_ / "engine.json", ec); run_.clear(); return true;
}
void Engine::Stop() {
    if (Running()) {
        if (!TerminateProcess(process_, 0) || WaitForSingleObject(process_, 10000) != WAIT_OBJECT_0)
            throw std::runtime_error(Error("The previous game did not exit"));
    }
    Poll();
}
void Engine::Start(const Selection& selection, const fs::path& run) {
    if (Running()) throw std::runtime_error("Game is already running");
    Poll();
    auto game = Absolute(selection.game);
    auto command = Quote(executable_.wstring()) + L" --data " + Quote(game.wstring()) + L" --user " + Quote(game.wstring());
    if (!run.empty()) command += L" --localization " + Quote(run.wstring());
    if (command.size() >= 32767) throw std::runtime_error("Game command line is too long");
    SECURITY_ATTRIBUTES security{sizeof(security), nullptr, TRUE};
    HANDLE lock = CreateFileW((store_ / "engine.lock").c_str(), GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ, &security, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (lock == INVALID_HANDLE_VALUE) throw std::runtime_error("另一个游戏进程仍在使用此启动器的数据，请先退出该游戏。");
    STARTUPINFOEXW startup{}; startup.StartupInfo.cb = sizeof(startup); PROCESS_INFORMATION info{};
    SIZE_T attributeSize = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attributeSize);
    std::vector<unsigned char> attributes(attributeSize);
    startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributes.data());
    if (!InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &attributeSize)) {
        CloseHandle(lock); throw std::runtime_error(Error("Cannot initialize process attributes"));
    }
    const bool launched = UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
        &lock, sizeof(lock), nullptr, nullptr) &&
        CreateProcessW(executable_.c_str(), command.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT,
            nullptr, executable_.parent_path().c_str(), &startup.StartupInfo, &info);
    DeleteProcThreadAttributeList(startup.lpAttributeList); CloseHandle(lock);
    if (!launched) throw std::runtime_error(Error("Cannot start MCRedux.exe"));
    try {
        Json record = {{"pid", info.dwProcessId}, {"created", Created(info.hProcess)}, {"run", Utf8(run.wstring())},
            {"thread", info.dwThreadId}, {"starting", true}};
        AtomicJson(store_ / "engine.json", record);
        if (ResumeThread(info.hThread) == DWORD(-1)) throw std::runtime_error(Error("Cannot resume game"));
        record["starting"] = false; AtomicJson(store_ / "engine.json", record);
    } catch (...) {
        TerminateProcess(info.hProcess, 1); WaitForSingleObject(info.hProcess, 10000);
        CloseHandle(info.hThread); CloseHandle(info.hProcess); throw;
    }
    CloseHandle(info.hThread); process_ = info.hProcess; run_ = run;
}
}
