#include "Localization.h"
#include "json.hpp"
#include "picosha2.h"
#include "miniz.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <mutex>
#include <set>
#include <stdexcept>

namespace fs = std::filesystem;
namespace mcloc
{
namespace
{
using Json = nlohmann::json;
constexpr size_t MaxFile = 128 * 1024 * 1024;
constexpr size_t MaxPackage = 1024 * 1024 * 1024;
std::mutex activeMutex;
std::shared_ptr<const Package> active;
std::atomic<bool> enabled{false};
std::atomic<uint64_t> sequence{0};

// Extended Windows paths require native separators; on POSIX make_preferred is a no-op.
fs::path ResourcePath(const std::string& value)
{
    return fs::u8path(value).make_preferred();
}


std::vector<uint8_t> Read(const fs::path& path, size_t limit)
{
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input || input.tellg() < 0 || static_cast<uint64_t>(input.tellg()) > limit)
        throw std::runtime_error("Cannot read file or file exceeds limit: " + path.u8string());
    std::vector<uint8_t> data(static_cast<size_t>(input.tellg()));
    input.seekg(0);
    if (!data.empty() && !input.read(reinterpret_cast<char*>(data.data()), data.size()))
        throw std::runtime_error("Incomplete file: " + path.u8string());
    return data;
}

std::string Hash(const std::vector<uint8_t>& bytes)
{
    return picosha2::hash256_hex_string(bytes);
}

bool IsHash(const std::string& s)
{
    return s.size() == 64 && std::all_of(s.begin(), s.end(), [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    });
}

std::string Safe(const std::string& path)
{
    const std::string result = Package::Normalize(path);
    if (result.empty()) throw std::runtime_error("Unsafe relative path: " + path);
    return result;
}

std::string Field(const Json& object, const char* name)
{
    const auto result = object.at(name).get<std::string>();
    if (result.empty() || result.find('\0') != std::string::npos)
        throw std::runtime_error(std::string("Empty or invalid field: ") + name);
    return result;
}

uint32_t Number(const Json& value)
{
    if (!value.is_number_unsigned() || value.get<uint64_t>() > UINT32_MAX)
        throw std::runtime_error("Invalid unsigned resource ID");
    return value.get<uint32_t>();
}

struct Zip
{
    mz_zip_archive value{};
    bool open = false;
    ~Zip() { if (open) mz_zip_reader_end(&value); }
    std::vector<uint8_t> Extract(mz_uint index)
    {
        mz_zip_archive_file_stat info{};
        if (!mz_zip_reader_file_stat(&value, index, &info) || info.m_uncomp_size > MaxFile)
            throw std::runtime_error("Invalid ZIP member or member too large");
        std::vector<uint8_t> bytes(static_cast<size_t>(info.m_uncomp_size));
        if (!mz_zip_reader_extract_to_mem(&value, index, bytes.data(), bytes.size(), 0))
            throw std::runtime_error("ZIP extraction or CRC failed: " + std::string(info.m_filename));
        return bytes;
    }
};

void Unique(std::map<std::string, std::string>& map, const std::string& key, const std::string& value)
{
    if (!map.emplace(key, value).second) throw std::runtime_error("Duplicate mapping: " + key);
}

void Write(const fs::path& path, const std::string& text)
{
    fs::create_directories(path.parent_path());
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    stream.write(text.data(), static_cast<std::streamsize>(text.size()));
    stream.close();
    if (!stream) throw std::runtime_error("Cannot write localization metadata");
}

bool EndsWith(const std::string& text, const char* suffix)
{
    const std::string tail(suffix);
    return text.size() >= tail.size() && text.compare(text.size() - tail.size(), tail.size(), tail) == 0;
}

void ValidateBitmapFont(const std::vector<uint8_t>& bytes)
{
    const auto u32 = [&](size_t at) {
        return uint32_t(bytes[at]) | uint32_t(bytes[at + 1]) << 8 |
               uint32_t(bytes[at + 2]) << 16 | uint32_t(bytes[at + 3]) << 24;
    };
    if (bytes.size() < 16 || std::string(bytes.begin(), bytes.begin() + 4) != "MCZ4" ||
        u32(8) != 67 || u32(4) == 0 || uint64_t(u32(4)) * 67 != bytes.size() - 16 ||
        mz_crc32(0, bytes.data() + 16, bytes.size() - 16) != u32(12))
        throw std::runtime_error("Invalid MCZ4 bitmap font");
    for (size_t at = 16; at < bytes.size(); at += 67)
    {
        const auto cp = u32(at);
        if (cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff) || (at > 16 && u32(at - 67) >= cp) ||
            !(bytes[at + 4] || bytes[at + 21] || bytes[at + 42]) ||
            bytes[at + 4] > 16 || bytes[at + 21] > 16 || bytes[at + 42] > 16)
            throw std::runtime_error("Invalid MCZ4 glyph record");
    }
}

fs::path UniqueDirectory(const fs::path& parent, const std::string& prefix)
{
    fs::create_directories(parent);
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    for (int attempt = 0; attempt < 100; ++attempt)
    {
        auto path = fs::absolute(parent) / (prefix + std::to_string(stamp) + "-" + std::to_string(sequence++));
        if (fs::create_directory(path)) return path;
    }
    throw std::runtime_error("Cannot create localization run directory");
}
}

std::string Package::Normalize(std::string_view path)
{
    std::string result;
    for (unsigned char c : path)
    {
        if (c < 32 || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') return {};
        result += c == '\\' ? '/' : c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : static_cast<char>(c);
    }
    if (result.empty() || result.front() == '/' || result.back() == '/') return {};
    size_t pos = 0;
    while (pos < result.size())
    {
        const auto end = result.find('/', pos);
        const auto part = result.substr(pos, end == std::string::npos ? end : end - pos);
        if (part.empty() || part == "." || part == ".." || part.back() == '.' || part.back() == ' ') return {};
        const auto stem = part.substr(0, part.find('.'));
        if (stem == "con" || stem == "prn" || stem == "aux" || stem == "nul" ||
            (stem.size() == 4 && (stem.substr(0, 3) == "com" || stem.substr(0, 3) == "lpt") &&
             stem[3] >= '1' && stem[3] <= '9')) return {};
        if (end == std::string::npos) break;
        pos = end + 1;
    }
    return result;
}

std::shared_ptr<const Package> Package::Import(const fs::path& zipPath, const fs::path& cache, std::string& error)
{
    fs::path staging;
    try
    {
        error.clear();
        auto package = std::make_shared<Package>();
        const auto archive = Read(zipPath, MaxPackage);
        package->digest_ = Hash(archive);
        Zip zip;
        zip.open = mz_zip_reader_init_mem(&zip.value, archive.data(), archive.size(), 0) != 0;
        if (!zip.open) throw std::runtime_error("Cannot open localization ZIP");
        std::map<std::string, mz_uint> members;
        size_t total = 0;
        const mz_uint count = mz_zip_reader_get_num_files(&zip.value);
        if (count > 100000) throw std::runtime_error("Too many ZIP members");
        for (mz_uint i = 0; i < count; ++i)
        {
            mz_zip_archive_file_stat info{};
            if (!mz_zip_reader_file_stat(&zip.value, i, &info)) throw std::runtime_error("Invalid ZIP index");
            std::string name(info.m_filename);
            if (((info.m_external_attr >> 16) & 0170000) == 0120000)
                throw std::runtime_error("ZIP links are not supported");
            if (mz_zip_reader_is_file_a_directory(&zip.value, i))
            {
                if (!name.empty() && name.back() == '/') name.pop_back();
                Safe(name);
                continue;
            }
            if (info.m_uncomp_size > MaxFile || info.m_uncomp_size > MaxPackage - total)
                throw std::runtime_error("ZIP expanded size exceeds limit");
            total += static_cast<size_t>(info.m_uncomp_size);
            if (!members.emplace(Safe(name), i).second) throw std::runtime_error("Duplicate ZIP path: " + name);
        }
        if (!members.count("manifest.json")) throw std::runtime_error("manifest.json is missing");
        const auto manifestBytes = zip.Extract(members.at("manifest.json"));
        const Json manifest = Json::parse(manifestBytes);
        if (Field(manifest, "protocol") != "mcg-localization" || manifest.at("version") != 1)
            throw std::runtime_error("Unsupported localization protocol or version");
        package->id_ = Field(manifest, "id");
        package->locale_ = Field(manifest, "locale");
        package->title_ = Field(manifest, "title");
        const auto& resources = manifest.at("resources");
        if (!resources.is_array()) throw std::runtime_error("resources must be an array");
        std::map<std::string, std::string> payloads;
        for (const auto& resource : resources)
        {
            const auto path = Safe(Field(resource, "path"));
            if (path == "manifest.json") throw std::runtime_error("Manifest cannot be a resource");
            const auto sha = Field(resource, "sha256");
            if (!IsHash(sha)) throw std::runtime_error("Invalid SHA-256: " + path);
            const auto previous = payloads.emplace(path, sha);
            if (!previous.second && previous.first->second != sha) throw std::runtime_error("Conflicting payload hashes");
            if (!members.count(path)) throw std::runtime_error("Missing ZIP payload: " + path);
            const auto kind = Field(resource, "kind");
            if (kind == "file")
            {
                const auto target = Safe(Field(resource, "target"));
                if (IsPersistentFile(target)) throw std::runtime_error("Player saves and settings cannot be localized: " + target);
                Unique(package->files_, target, path);
            }
            else if (kind == "packet")
            {
                const auto container = Safe(Field(resource, "container"));
                if (IsPersistentFile(container) || IsSessionFile(container))
                    throw std::runtime_error("Use a complete file for writable state, not a packet override");
                Unique(package->packets_, container + "#" + std::to_string(Number(resource.at("member"))), path);
            }
            else if (kind == "addition")
            {
                const auto role = Field(resource, "role");
                const auto format = Field(resource, "format");
                if ((role != "font.cjk" && role != "font.bitmap") || format != "mcz4")
                    throw std::runtime_error("Unsupported addition role or format: " + role + "/" + format);
                Unique(package->additions_, role, path);
                package->formats_[role] = format;
            }
            else if (kind == "strings")
            {
                if (Field(resource, "format") != "mcg-strings-json-v1") throw std::runtime_error("Unknown string format");
                auto bytes = zip.Extract(members.at(path));
                if (Hash(bytes) != sha) throw std::runtime_error("SHA-256 mismatch: " + path);
                const auto table = Field(resource, "table");
                if (table != "mcx") throw std::runtime_error("Unsupported string table: " + table);
                const Json strings = Json::parse(bytes);
                for (const auto& item : strings.at("entries"))
                {
                    const auto id = Number(item.at("id"));
                    const auto text = item.at("translation").get<std::string>();
                    if (text.find('\0') != std::string::npos || !package->strings_[table].emplace(id, text).second)
                        throw std::runtime_error("Invalid or duplicate string ID: " + std::to_string(id));
                }
            }
            else if (kind != "license") throw std::runtime_error("Unknown resource kind: " + kind);
        }
        if (members.size() != payloads.size() + 1) throw std::runtime_error("ZIP contains unlisted payloads");
        if (package->additions_.count("font.cjk") && package->additions_.count("font.bitmap"))
            throw std::runtime_error("Declare only one bitmap font");
        // Verify every payload, including unchanged cached files. Failed imports never publish a new package.
        const fs::path cached = fs::absolute(cache) / package->digest_;
        bool reusable = fs::is_directory(cached) && !fs::is_symlink(cached);
        for (const auto& item : payloads)
        {
            auto bytes = zip.Extract(members.at(item.first));
            if (Hash(bytes) != item.second) throw std::runtime_error("SHA-256 mismatch: " + item.first);
            for (const auto& addition : package->additions_)
                if (addition.second == item.first) ValidateBitmapFont(bytes);
            if (reusable)
            {
                try { reusable = !fs::is_symlink(cached / ResourcePath(item.first)) && Hash(Read(cached / ResourcePath(item.first), MaxFile)) == item.second; }
                catch (...) { reusable = false; }
            }
        }
        if (reusable) package->root_ = cached;
        else
        {
            fs::create_directories(fs::absolute(cache));
            const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
            for (int attempt = 0; attempt < 100; ++attempt)
            {
                staging = fs::absolute(cache) / (package->digest_ + "-import-" + std::to_string(stamp) + "-" + std::to_string(sequence++));
                if (fs::create_directory(staging)) break;
                staging.clear();
            }
            if (staging.empty()) throw std::runtime_error("Cannot create private cache directory");
            for (const auto& item : payloads)
            {
                const auto bytes = zip.Extract(members.at(item.first));
                const auto destination = staging / ResourcePath(item.first);
                fs::create_directories(destination.parent_path());
                std::ofstream output(destination, std::ios::binary);
                output.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
                output.close();
                if (!output) throw std::runtime_error("Cannot write cache: " + item.first);
            }
            // A concurrent importer may already have published this digest. Keep our complete unique copy then.
            std::error_code renameError;
            fs::rename(staging, cached, renameError);
            package->root_ = renameError ? staging : cached;
            staging.clear();
        }
        return package;
    }
    catch (const std::exception& ex)
    {
        if (!staging.empty()) { std::error_code ignored; fs::remove_all(staging, ignored); }
        error = ex.what();
        return {};
    }
}

std::optional<fs::path> Package::File(std::string_view path) const
{
    if (IsPersistentFile(path) || Hidden(path)) return {};
    if (auto writable = WritableFile(path))
    {
        std::error_code error;
        return fs::is_regular_file(*writable, error) ? writable : std::nullopt;
    }
    auto it = files_.find(Normalize(path));
    return it == files_.end() ? std::nullopt : std::optional<fs::path>(root_ / ResourcePath(it->second));
}
std::optional<fs::path> Package::Packet(std::string_view container, uint32_t member) const
{
    auto it = packets_.find(Normalize(container) + "#" + std::to_string(member));
    return it == packets_.end() ? std::nullopt : std::optional<fs::path>(root_ / ResourcePath(it->second));
}
std::optional<std::string> Package::Text(std::string_view table, uint32_t id) const
{
    auto found = strings_.find(std::string(table));
    if (found == strings_.end()) return {};
    auto text = found->second.find(id);
    return text == found->second.end() ? std::nullopt : std::optional<std::string>(text->second);
}
std::optional<fs::path> Package::Addition(std::string_view role) const
{
    auto it = additions_.find(std::string(role));
    return it == additions_.end() ? std::nullopt : std::optional<fs::path>(root_ / ResourcePath(it->second));
}
std::optional<std::string> Package::AdditionFormat(std::string_view role) const
{
    auto it = formats_.find(std::string(role));
    return it == formats_.end() ? std::nullopt : std::optional<std::string>(it->second);
}
std::vector<std::string> Package::FilesIn(std::string_view directory) const
{
    const auto normalized = Normalize(directory);
    if (!directory.empty() && normalized.empty()) return {};
    const auto prefix = normalized.empty() ? "" : normalized + "/";
    std::set<std::string> names;
    for (const auto& file : files_)
    {
        if (file.first.compare(0, prefix.size(), prefix) != 0) continue;
        const auto name = file.first.substr(prefix.size());
        if (name.find('/') == std::string::npos && !Hidden(file.first)) names.insert(name);
    }
    if (prepared_)
    {
        std::error_code error;
        for (fs::directory_iterator it(root_ / "game" / ResourcePath(normalized), error), end;
             !error && it != end; it.increment(error))
        {
            const auto name = it->path().filename().u8string();
            if (it->is_regular_file(error) && IsSessionFile(prefix + name)) names.insert(name);
        }
    }
    return {names.begin(), names.end()};
}

bool Package::IsSessionFile(std::string_view path)
{
    const auto normalized = Normalize(path);
    return EndsWith(normalized, ".pkk") || EndsWith(normalized, ".sol") || EndsWith(normalized, ".mpk");
}

bool Package::IsPersistentFile(std::string_view path)
{
    const auto normalized = Normalize(path);
    return EndsWith(normalized, ".sav") || normalized == "prefs.cfg" || normalized == "registry.cfg" ||
           normalized == "system.cfg";
}

std::optional<fs::path> Package::WritableFile(std::string_view path) const
{
    if (!prepared_ || !IsSessionFile(path)) return {};
    return root_ / "game" / ResourcePath(Normalize(path));
}

bool Package::Hidden(std::string_view path) const
{
    const auto writable = WritableFile(path);
    if (!writable) return false;
    std::error_code error;
    // Successfully recreating a file makes it visible without a separate write-tracking registry.
    return !fs::is_regular_file(*writable, error) &&
           fs::is_regular_file(root_ / "deleted" / ResourcePath(Normalize(path)), error);
}

bool Package::RemoveFile(std::string_view path) const
{
    const auto writable = WritableFile(path);
    if (!writable) return false;
    try
    {
        Write(root_ / "deleted" / ResourcePath(Normalize(path)), "");
        fs::remove(*writable);
        return true;
    }
    catch (const std::exception&) { return false; }
}

std::shared_ptr<const Package> Package::PrepareRun(const fs::path& runs, std::string& error) const
{
    fs::path directory;
    try
    {
        error.clear();
        if (prepared_) throw std::runtime_error("A run must be prepared from an immutable package");
        directory = UniqueDirectory(runs, "run-");
        auto result = std::make_shared<Package>(*this);
        result->root_ = directory;
        result->prepared_ = true;
        // Copy bytes, never links: the engine may truncate any seeded PKK/SOL/MPK.
        fs::copy(root_, directory / "payload", fs::copy_options::recursive);
        for (auto& item : result->files_)
        {
            if (IsSessionFile(item.first))
            {
                const auto destination = directory / "game" / ResourcePath(item.first);
                fs::create_directories(destination.parent_path());
                fs::copy_file(root_ / ResourcePath(item.second), destination);
            }
            item.second = "payload/" + item.second;
        }
        for (auto& item : result->packets_) item.second = "payload/" + item.second;
        for (auto& item : result->additions_) item.second = "payload/" + item.second;
        Json strings = Json::object();
        for (const auto& table : strings_)
            for (const auto& entry : table.second) strings[table.first][std::to_string(entry.first)] = entry.second;
        const Json index = {{"preparedVersion", 1}, {"id", id_}, {"locale", locale_}, {"title", title_},
            {"digest", digest_}, {"files", result->files_}, {"packets", result->packets_},
            {"additions", result->additions_}, {"formats", formats_}, {"strings", strings}};
        // The index is the completion marker. A partial directory cannot start an engine.
        Write(directory / "prepared.json", index.dump());
        return result;
    }
    catch (const std::exception& ex)
    {
        if (!directory.empty()) { std::error_code ignored; fs::remove_all(directory, ignored); }
        error = ex.what();
        return {};
    }
}

std::shared_ptr<const Package> Package::OpenPrepared(const fs::path& directory, std::string& error)
{
    try
    {
        error.clear();
        const Json index = Json::parse(Read(directory / "prepared.json", MaxFile));
        if (index.at("preparedVersion") != 1) throw std::runtime_error("Unsupported prepared localization directory");
        auto result = std::make_shared<Package>();
        result->root_ = fs::absolute(directory);
        result->prepared_ = true;
        result->id_ = Field(index, "id"); result->locale_ = Field(index, "locale");
        result->title_ = Field(index, "title"); result->digest_ = Field(index, "digest");
        if (!IsHash(result->digest_)) throw std::runtime_error("Invalid prepared package digest");
        result->files_ = index.at("files").get<std::map<std::string, std::string>>();
        result->packets_ = index.at("packets").get<std::map<std::string, std::string>>();
        result->additions_ = index.at("additions").get<std::map<std::string, std::string>>();
        result->formats_ = index.at("formats").get<std::map<std::string, std::string>>();
        for (const auto* map : {&result->files_, &result->packets_, &result->additions_})
            for (const auto& entry : *map) Safe(entry.second);
        for (const auto& entry : result->files_)
            if (Safe(entry.first) != entry.first || IsPersistentFile(entry.first))
                throw std::runtime_error("Invalid prepared resource target");
        for (auto table = index.at("strings").begin(); table != index.at("strings").end(); ++table)
            for (auto entry = table.value().begin(); entry != table.value().end(); ++entry)
            {
                size_t used = 0;
                const auto id = std::stoull(entry.key(), &used);
                if (used != entry.key().size() || id > UINT32_MAX) throw std::runtime_error("Invalid prepared string ID");
                result->strings_[table.key()][static_cast<uint32_t>(id)] = entry.value().get<std::string>();
            }
        return result;
    }
    catch (const std::exception& ex) { error = ex.what(); return {}; }
}

bool ActivatePrepared(const fs::path& directory, std::string& error)
{
    auto candidate = Package::OpenPrepared(directory, error);
    if (!candidate) return false;
    std::lock_guard<std::mutex> lock(activeMutex);
    active = std::move(candidate);
    enabled.store(true, std::memory_order_release);
    return true;
}
void Deactivate() { std::lock_guard<std::mutex> lock(activeMutex); enabled.store(false, std::memory_order_release); active.reset(); }
bool IsActive() { return enabled.load(std::memory_order_acquire); }
std::shared_ptr<const Package> Active() { std::lock_guard<std::mutex> lock(activeMutex); return active; }
}
