#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mcloc
{
// Immutable package metadata. A prepared run has a private writable game-file tree.
// Never share a prepared run between engine processes or reuse it on a new launch.
class Package
{
public:
    static std::shared_ptr<const Package> Import(const std::filesystem::path& zip,
                                               const std::filesystem::path& cache,
                                               std::string& error);
    std::shared_ptr<const Package> PrepareRun(const std::filesystem::path& runs, std::string& error) const;
    static std::shared_ptr<const Package> OpenPrepared(const std::filesystem::path& directory, std::string& error);
    std::optional<std::filesystem::path> File(std::string_view gamePath) const;
    std::optional<std::filesystem::path> Packet(std::string_view container, uint32_t member) const;
    std::optional<std::string> Text(std::string_view table, uint32_t id) const;
    std::optional<std::filesystem::path> Addition(std::string_view role) const;
    std::optional<std::string> AdditionFormat(std::string_view role) const;
    std::vector<std::string> FilesIn(std::string_view directory) const;
    std::optional<std::filesystem::path> WritableFile(std::string_view gamePath) const;
    bool Hidden(std::string_view gamePath) const;
    bool RemoveFile(std::string_view gamePath) const;
    static bool IsSessionFile(std::string_view gamePath);
    static bool IsPersistentFile(std::string_view gamePath);
    const std::string& Id() const { return id_; }
    const std::string& Locale() const { return locale_; }
    const std::string& Title() const { return title_; }
    const std::string& Digest() const { return digest_; }
    const std::filesystem::path& Root() const { return root_; }
    static std::string Normalize(std::string_view path);

private:
    std::string id_, locale_, title_, digest_;
    std::filesystem::path root_;
    bool prepared_ = false;
    std::map<std::string, std::string> files_, packets_, additions_, formats_;
    std::map<std::string, std::map<uint32_t, std::string>> strings_;
};

// Host integration. Import failures leave the previous package active.
bool ActivatePrepared(const std::filesystem::path& directory, std::string& error);
void Deactivate();
bool IsActive();
std::shared_ptr<const Package> Active();
}
