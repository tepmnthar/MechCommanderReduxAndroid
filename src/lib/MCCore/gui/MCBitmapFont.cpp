#include "stdafx.h"
#include "gui/MCBitmapFont.h"
#include "Localization.h"
#include "platform/MCFileSystem.h"
#include "main/MCGamePaths.h"
#include "vfx/MCVfxFunctions.h"

namespace
{
    constexpr size_t RecordSize = 67;
    std::vector<uint8_t> rows;
    uint32_t U32(const uint8_t* p)
    {
        return p[0] | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
    }
    const uint8_t* Lookup(uint32_t cp, int tier)
    {
        size_t lo = 0, hi = rows.size() / RecordSize;
        while (lo < hi)
        {
            const size_t mid = lo + (hi - lo) / 2;
            if (U32(rows.data() + mid * RecordSize) < cp) lo = mid + 1;
            else hi = mid;
        }
        if (lo == rows.size() / RecordSize) return nullptr;
        const auto* p = rows.data() + lo * RecordSize;
        if (U32(p) != cp) return nullptr;
        const auto* glyph = p + (tier == 8 ? 4 : tier == 10 ? 21 : 42);
        return *glyph ? glyph : nullptr;
    }
}

void MCBitmapFont::Load()
{
    rows.clear();
    if (const auto pack = mcloc::Active())
    {
        auto font = pack->Addition("font.bitmap");
        if (!font) font = pack->Addition("font.cjk"); // Existing version-1 packages.
        if (font) Load(*font);
    }
}

void MCBitmapFont::Load(const std::filesystem::path& path)
{
    rows.clear();
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file || file.tellg() < 16 || file.tellg() > 16 + 0x110000 * RecordSize)
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Missing or invalid bitmap font: %s", MCFileSystem::ToUtf8(path).c_str());
        return;
    }
    const auto size = static_cast<size_t>(file.tellg());
    file.seekg(0);
    std::array<uint8_t, 16> header{};
    file.read(reinterpret_cast<char*>(header.data()), header.size());
    std::vector<uint8_t> data(size - 16);
    file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
    bool valid = file && !data.empty() && std::memcmp(header.data(), "MCZ4", 4) == 0 &&
        U32(header.data()+8) == RecordSize && uint64_t(U32(header.data()+4)) * RecordSize == data.size() &&
        SDL_crc32(0, data.data(), data.size()) == U32(header.data()+12);
    for (size_t i = 0; valid && i < data.size(); i += RecordSize)
    {
        const auto* p = data.data() + i;
        valid = (!i || U32(p - RecordSize) < U32(p)) && U32(p) <= 0x10ffff && (p[4] || p[21] || p[42]);
    }
    if (valid) rows.swap(data);
    else SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Corrupt bitmap font: %s", MCFileSystem::ToUtf8(path).c_str());
}

bool MCBitmapFont::Available() { return !rows.empty(); }
bool MCBitmapFont::Contains(uint32_t cp) { return Lookup(cp, 8) || Lookup(cp, 10) || Lookup(cp, 12); }

int MCBitmapFont::Advance(uint32_t cp, int tier)
{
    const auto* g = Lookup(cp, tier);
    return g ? *g : tier;
}

int MCBitmapFont::Draw(const MCPane& pane, int x, int y, uint32_t cp, int tier, int color, int outputSize, int shadow)
{
    const auto* glyph = Lookup(cp, tier);
    const int advance = (glyph ? *glyph : tier) * outputSize / tier;
    int previous = 0;
    for (int row = 0; row < outputSize; ++row)
    {
        const int sy = row * tier / outputSize;
        const int bits = glyph ? glyph[1 + 2 * sy] | (glyph[2 + 2 * sy] << 8) :
            (sy == 1 || sy == tier - 2 ? (1 << (tier - 1)) - 2 : sy > 1 && sy < tier - 2 ? 2 | (1 << (tier - 2)) : 0);
        // The two drop FNTs store shadow below and below-right, clipped to the cell.
        const int under = previous | (previous << 1);
        previous = bits;
        int start = 0, runColor = -1;
        for (int col = 0; col <= outputSize; ++col)
        {
            int pixel = -1;
            if (col < outputSize)
            {
                const int mask = 1 << (col * tier / outputSize);
                if (bits & mask) pixel = color;
                else if (col < advance && (under & mask)) pixel = shadow;
            }
            if (pixel != runColor)
            {
                if (runColor >= 0) VfxLineDraw(pane, x + start, y + row, x + col - 1, y + row, runColor);
                start = col;
                runColor = pixel;
            }
        }
    }
    return advance;
}
