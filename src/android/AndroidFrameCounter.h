#pragma once

#include "platform/MCSdlHandle.h"

// Redux samples on the game thread. The SDL presenter draws the same game font in RGBA
// so a cutscene's private palette cannot recolor it or leave old digits in the backbuffer.
class AndroidFrameCounter {
public:
    static void SetSample(int fps);
    void Draw(SDL_Renderer& renderer, int width, float scale);
private:
    MCSdlHandle<SDL_Texture> _Texture;
    int _RenderedFps = -1;
};
