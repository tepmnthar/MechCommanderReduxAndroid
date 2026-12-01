#include "stdafx.h"
#include "AndroidFrameCounter.h"
#include "gui/MCGuiFont.h"
#include "gui/MCGuiGlobals.h"

namespace {
int sampledFps = -1;

MCSdlHandle<SDL_Texture> MakeLabel(SDL_Renderer& renderer, MCGuiFont& font, int fps) {
    const auto text = std::to_string(fps);
    const int width = font.Width(text) + 2;
    const int height = font.Height() + 2;
    auto mask = MCWindow::Make(width, height);
    font.WriteString(MCPane::Over(mask), 1, 1, text);

    const auto ink = mask->Bytes();
    std::vector<SDL_Color> pixels(ink.size(), SDL_Color{0, 0, 0, 0});
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            int i = y * width + x;
            if (ink[i]) pixels[i] = {94, 255, 104, 255};
            else if ((x && ink[i-1]) || (x+1 < width && ink[i+1]) ||
                     (y && ink[i-width]) || (y+1 < height && ink[i+width]))
                pixels[i] = {10, 22, 11, 255};
        }
    }
    MCSdlHandle<SDL_Texture> texture(SDL_CreateTexture(&renderer, SDL_PIXELFORMAT_RGBA32,
                                                      SDL_TEXTUREACCESS_STATIC, width, height));
    if (!texture || !SDL_UpdateTexture(texture.get(), nullptr, pixels.data(), width * sizeof(SDL_Color))) return {};
    SDL_SetTextureBlendMode(texture.get(), SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(texture.get(), SDL_SCALEMODE_NEAREST);
    return texture;
}
}

void AndroidFrameCounter::SetSample(int fps) { sampledFps = fps; }

void AndroidFrameCounter::Draw(SDL_Renderer& renderer, int width, float scale) {
    if (!GShowFps || sampledFps < 0 || !MedGreenFont || scale <= 0) return;
    if (!_Texture || _RenderedFps != sampledFps) {
        _Texture = MakeLabel(renderer, *MedGreenFont, sampledFps);
        if (!_Texture) return;
        _RenderedFps = sampledFps;
    }
    float w, h;
    if (!SDL_GetTextureSize(_Texture.get(), &w, &h)) return;
    SDL_FRect target{std::round((width - w * scale) / 2), 3 * scale, w * scale, h * scale};
    SDL_RenderTexture(&renderer, _Texture.get(), nullptr, &target);
}
