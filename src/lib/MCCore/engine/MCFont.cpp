#include "stdafx.h"
#include "gui/MCTextCodec.h"
#include "gui/MCBitmapFont.h"
#include "engine/MCFont.h"
#include "lib/MCFile.h"
#include "main/MCGamePaths.h"
#include "vfx/MCVfxFunctions.h"

namespace
{
    /// <summary>The offset of the letter after the one at <paramref name="letter"/> in <paramref name="data"/>.</summary>
    size_t NextLetter(std::span<const uint8_t> data, size_t letter)
    {
        size_t stroke = letter + 3;

        while (data[stroke] != 0)
        {
            stroke += 5;
        }

        return stroke + 1;
    }
}

MCFont::MCFont(std::vector<uint8_t> data) : _Data(std::move(data))
{
    if (_Data.empty())
    {
        return;
    }

    // The tallest letter, 0xFF not counted.
    for (size_t letter = 0; _Data[letter] != 0; letter = NextLetter(_Data, letter))
    {
        if (_Data[letter] != 0xff)
        {
            FontHeight = std::max(FontHeight, _Data[letter + 2]);
        }
    }
}

auto MCFont::Create(std::string_view fontName) -> std::expected<std::unique_ptr<MCFont>, std::string>
{
    const std::string fileName = GamePath(FontPath, fontName, ".bin");
    MCFile file;

    if (const int32_t result = file.Open(fileName); result != 0)
    {
        return std::unexpected(std::format("Could not open font {} ({:#x})", fileName, static_cast<uint32_t>(result)));
    }

    std::vector<uint8_t> data(file.FileSize());
    file.Read(data);
    auto font = std::make_unique<MCFont>(std::move(data));
    return font;
}

auto MCFont::Find(uint8_t letter) -> std::span<const uint8_t>
{
    std::optional<size_t>& cached = _Letters[letter];

    if (!cached.has_value())
    {
        std::optional<size_t> found;

        if (!_Data.empty())
        {
            for (size_t entry = 0; _Data[entry] != 0; entry = NextLetter(_Data, entry))
            {
                if (_Data[entry] == letter)
                {
                    found = entry;
                    break;
                }
            }
        }

        // A letter the font lacks is looked up again next time, as the original didn't cache misses.
        if (!found.has_value())
        {
            return {};
        }

        cached = found;
    }

    return std::span<const uint8_t>(_Data).subspan(*cached);
}

auto MCFont::FindLetter(uint8_t letter) -> std::span<const uint8_t>
{
    std::span<const uint8_t> data = Find(letter);

    if (data.empty() && letter > 0x60 && letter < 0x7b)
    {
        data = Find(letter ^ 0x20);
    }

    return data;
}

auto MCFont::ScaledSize(uint32_t size) const -> int32_t
{
    if (!Scaled)
    {
        return static_cast<int32_t>(size);
    }

    // Rounded down and cut to 16 bits, as the original's __ftol into a short.
    return static_cast<int16_t>(
        static_cast<int32_t>(std::floor(static_cast<double>(static_cast<float>(size) * Scale))));
}

auto MCFont::PrintWidth(uint8_t letter) -> int32_t
{
    if (letter == 0)
    {
        return 0;
    }

    const std::span<const uint8_t> data = FindLetter(letter);
    return !data.empty() ? ScaledSize(data[1]) : 0;
}

auto MCFont::PrintWidth(std::string_view text, bool multiLine) -> int32_t
{
    int32_t width = 0;
    const int latinHeight = ScaledSize(FontHeight ? FontHeight : 8);
    const int tier = MCBitmapFont::Tier(latinHeight);

    if (!multiLine)
    {
        while (!text.empty())
        {
            const auto [c, bytes] = MCText::NextFontGlyph(text);
            text.remove_prefix(bytes);
            width += MCText::UsesBitmapFont(c) ? (latinHeight * MCBitmapFont::Advance(c, tier) / tier) : PrintWidth(static_cast<uint8_t>(c));
        }

        return width;
    }

    int32_t widest = 0;

    while (!text.empty())
    {
        const auto [c, bytes] = MCText::NextFontGlyph(text);
        text.remove_prefix(bytes);
        if (c == '\n')
        {
            widest = std::max(widest, width);
            width = 0;
        }
        else
        {
            width += MCText::UsesBitmapFont(c) ? (latinHeight * MCBitmapFont::Advance(c, tier) / tier) : PrintWidth(static_cast<uint8_t>(c));
        }
    }

    return std::max(widest, width);
}

auto MCFont::Print(uint8_t letter, MCPane& pane) -> int32_t
{
    const std::span<const uint8_t> data = FindLetter(letter);

    if (data.empty())
    {
        return 0;
    }

    const int32_t width = ScaledSize(data[1]);
    const int32_t height = ScaledSize(data[2]);

    for (std::span<const uint8_t> stroke = data.subspan(3); stroke[0] != 0; stroke = stroke.subspan(5))
    {
        if (stroke[0] == 1)
        {
            // Pixel coordinates, scaled like the letter's size.
            VfxLineDraw(pane, CurX + ScaledSize(stroke[1]), CurY + ScaledSize(stroke[2]), CurX + ScaledSize(stroke[3]),
                        CurY + ScaledSize(stroke[4]), Color);
        }
        else if (stroke[0] == 2)
        {
            // 1/256ths of the letter's cell.
            VfxLineDraw(pane, ((stroke[1] * width) >> 8) + CurX, ((stroke[2] * height) >> 8) + CurY,
                        ((stroke[3] * width) >> 8) + CurX, ((stroke[4] * height) >> 8) + CurY, Color);
        }
    }

    return width;
}

int32_t MCFont::PrintGlyph(uint32_t cp, MCPane& pane)
{
    if (!MCText::UsesBitmapFont(cp)) return Print(static_cast<uint8_t>(cp), pane);
    const int latinHeight = ScaledSize(FontHeight ? FontHeight : 8);
    return MCBitmapFont::Draw(pane, CurX, CurY, cp, MCBitmapFont::Tier(latinHeight), Color, latinHeight);
}

auto MCFont::Print(std::string_view text, int32_t newColor, MCPane& pane) -> void
{
    if (newColor != -1)
    {
        Color = newColor;
    }

    while (!text.empty())
    {
        const auto [c, bytes] = MCText::NextFontGlyph(text);
        text.remove_prefix(bytes);
        // A NUL ends the text, as in the original's C string.
        if (c == 0)
        {
            break;
        }

        CurX += PrintGlyph(c, pane);
    }
}

auto MCFont::Print(int32_t x, int32_t y, std::string_view text, int32_t newColor, MCPane& pane) -> void
{
    CurX = x;
    CurY = y;
    Print(text, newColor, pane);
}

auto MCFont::PrintToNewline(std::string_view text, int32_t newColor, MCPane& pane) -> int32_t
{
    int32_t count = 0;

    if (newColor != -1)
    {
        Color = newColor;
    }

    while (!text.empty())
    {
        const auto [c, bytes] = MCText::NextFontGlyph(text);
        text.remove_prefix(bytes);
        if (c == 0 || c == '\n')
        {
            break;
        }

        CurX += PrintGlyph(c, pane);
        count += static_cast<int>(bytes);
    }

    return count;
}

auto MCFont::PrintToNewline(int32_t x, int32_t y, std::string_view text, int32_t newColor, MCPane& pane) -> int32_t
{
    CurX = x;
    CurY = y;
    return PrintToNewline(text, newColor, pane);
}
