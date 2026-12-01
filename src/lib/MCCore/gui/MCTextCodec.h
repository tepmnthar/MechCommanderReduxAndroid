#pragma once
#include "platform/MCInput.h"
#include "gui/MCBitmapFont.h"
#include "Localization.h"

// A legacy font slot (0..255), or a Unicode scalar requiring the bitmap font.
// Old FIT strings can contain bare CP1252 bytes. Consume one on invalid UTF-8.
namespace MCText
{
    struct Letter { uint32_t Glyph; size_t Bytes; };
    inline Letter NextUtf8(std::string_view s)
    {
        if (s.empty()) return {0, 0};
        const auto first = static_cast<uint8_t>(s.front());
        if (first < 0xc2 || first > 0xf4) return {first, 1};
        const size_t n = first < 0xe0 ? 2 : first < 0xf0 ? 3 : 4;
        if (s.size() < n) return {first, 1};
        uint32_t cp = first & (0x7fU >> n);
        for (size_t i = 1; i < n; ++i)
        {
            const auto byte = static_cast<uint8_t>(s[i]);
            if ((byte & 0xc0) != 0x80) return {first, 1};
            cp = (cp << 6) | (byte & 63);
        }
        if ((n == 3 && cp < 0x800) || (n == 4 && cp < 0x10000) ||
            (cp >= 0xd800 && cp <= 0xdfff) || cp > 0x10ffff) return {first, 1};
        const int slot = MCInput::CodePointToWindows1252(cp);
        return {slot < 0 ? cp : static_cast<uint32_t>(slot), n};
    }

    inline Letter Next(std::string_view text)
    {
        if (text.empty()) return {0, 0};
        return mcloc::IsActive() ? NextUtf8(text) : Letter{static_cast<uint8_t>(text.front()), 1};
    }

    // Keep the original input slots, but use the bundled glyph for a UTF-8 em dash.
    inline Letter NextFontGlyph(std::string_view text)
    {
        Letter letter = Next(text);
        if (letter.Glyph == 0x97 && letter.Bytes == 3 && MCBitmapFont::Contains(0x2014)) letter.Glyph = 0x2014;
        if (letter.Glyph > 255 && !MCBitmapFont::Available()) letter.Glyph = '?';
        return letter;
    }

    inline bool UsesBitmapFont(uint32_t glyph)
    {
        return MCBitmapFont::Available() && (glyph > 255 || MCBitmapFont::Contains(glyph));
    }

    inline bool HasWide(std::string_view text)
    {
        while (!text.empty())
        {
            const auto [cp, bytes] = NextFontGlyph(text);
            if (UsesBitmapFont(cp)) return true;
            text.remove_prefix(bytes);
        }
        return false;
    }

    inline void Append(std::string& s, uint32_t cp)
    {
        if (cp < 128) { s.push_back(static_cast<char>(cp)); return; }
        const int n = cp < 0x800 ? 2 : cp < 0x10000 ? 3 : 4;
        s.push_back(static_cast<char>((0xffU << (8 - n)) | (cp >> (6 * (n - 1)))));
        for (int shift = (n - 2) * 6; shift >= 0; shift -= 6)
            s.push_back(static_cast<char>(0x80 | ((cp >> shift) & 63)));
    }

    inline size_t Prefix(std::string_view s, size_t byteLimit)
    {
        size_t i = 0;
        while (i < s.size() && i < byteLimit)
        {
            const size_t n = Next(s.substr(i)).Bytes;
            if (n > byteLimit - i) break;
            i += n;
        }
        return i;
    }
}
