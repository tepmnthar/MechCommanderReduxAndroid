#include "stdafx.h"
#include "MCTest.h"
#include "TestGame.h"
#include "platform/MCDisplay.h"
#include "platform/MCInput.h"

TEST_CASE_ISOLATED("Android test data reaches the main menu")
{
    REQUIRE(MCTestGame::Available());
    REQUIRE(SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
    REQUIRE(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
    REQUIRE(MCTestGame::StartLogistics());
    for (int i = 0; i < 30; ++i)
    {
        MCTestGame::RunFrame(1.0f / 15.0f);
    }
    REQUIRE(MCInput::Display() != nullptr);
    const auto output = MCTest::Option("screenshot");
    REQUIRE(output.has_value());
    REQUIRE(MCInput::Display()->SaveShownScreenshot(std::filesystem::path(*output)).has_value());
}
