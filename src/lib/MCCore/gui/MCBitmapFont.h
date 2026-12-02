#pragma once
#include "vfx/MCVfx.h"

namespace MCBitmapFont
{
    void Load();
    void Load(const std::filesystem::path& file);
    bool Available();
    bool Contains(uint32_t cp);
    inline int Tier(int height) { return height <= 8 ? 8 : height <= 10 ? 10 : 12; }
    int Advance(uint32_t cp, int tier);
    // y is the original text origin; outputSize is in screen pixels.
    int Draw(const MCPane& pane, int x, int y, uint32_t cp, int tier, int color, int outputSize, int shadow = -1);
}
