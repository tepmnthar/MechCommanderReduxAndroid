#pragma once
#include <windows.h>
#include <filesystem>
#include <functional>
#include <string>
#include "json.hpp"

namespace launcher {
namespace fs = std::filesystem;
using Json = nlohmann::json;
std::string Utf8(const std::wstring& value);
std::wstring Wide(const std::string& value);
fs::path Absolute(const fs::path& path);
std::wstring Quote(const std::wstring& argument);
struct Selection {
    fs::path game;
    bool enabled = false;
    std::string digest, title, locale;
};
struct Settings { Selection active, draft; bool configured = false; };
using Progress = std::function<void(const wchar_t*)>;
class Store {
public:
    explicit Store(fs::path root);
    const fs::path& Root() const { return root_; }
    Settings Load() const;
    void Save(const Settings& settings) const;
    Selection Import(const fs::path& zip, Selection selection, const Progress& progress) const;
    fs::path Prepare(const Selection& selection, const Progress& progress) const;
    static void ValidateGame(const fs::path& game);
    void PruneRuns(const fs::path& keep) const;
private:
    fs::path root_;
};
// A persisted lease lets a replacement launcher attach after a launcher crash.
// PID, process creation time AND executable path must all match before using a handle.
class Engine {
public:
    Engine(fs::path executable, fs::path store);
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;
    bool Running() const;
    bool Poll(); // true once when an owned game has exited
    DWORD ExitCode() const { return exitCode_; }
    const fs::path& Run() const { return run_; }
    void Start(const Selection& selection, const fs::path& run);
    void Stop(); // caller has obtained confirmation
private:
    fs::path executable_, store_, run_;
    HANDLE process_ = nullptr;
    DWORD exitCode_ = 0;
};
}
