#include "stdafx.h"
#include "camera/MCMainWindow.h"
#include "camera/MCViewWindow.h"
#include "gui/MCGuiSystem.h"
#include "logistics/MCSplashScreen.h"
#include "main/MCLogistics.h"
#include "main/MCMissionGlobals.h"
#include "mission/MCScenario.h"
#include "platform/MCDisplay.h"
#include "platform/MCInput.h"
#include "PortMenu.h"
#include "TouchInput.h"
#include "BattlefieldCommands.h"
#include "iface/MCMechBar.h"
#include "iface/MCTacticalInterface.h"
#include "terrain/MCTacticalMap.h"
#include "terrain/MCTerrain.h"
#include <jni.h>
#include <atomic>

namespace {
std::atomic<bool> showFps{false};
std::atomic<bool> refreshBattlefield{true};

SDL_Rect menuEntry(bool paused) {
    if (!HasGuiSystem() || !ScreenWindow() || GuiSystem().ModalObject() || GuiSystem().GrabbedObject()) return {};
    if (paused) {
        auto pane = MainHolder()->GetActivePane();
        return {pane->GlobalX() + (pane->Width() - 120) / 2, pane->GlobalY() + 110, 120, 34};
    }
    auto log = GlobalLog();
    if (!log || !log->PrefScreen || log->CurrentScreen() != log->PrefScreen || !log->PrefScreen->IsShowing()) return {};
    // As in AddPreferencesPanel, element 4 is the music slider in the sound group.
    // Anchor to the live group so moving the panel or opening Controls moves/hides the entry.
    if (log->PrefScreen->NumElements() <= 4) return {};
    auto slider = log->PrefScreen->Element<MCGuiObject>(4);
    auto sound = slider ? slider->ParentObject() : nullptr;
    auto panel = sound ? sound->ParentObject() : nullptr;
    if (!panel || !panel->IsShowing() || !sound->IsShowing()) return {};
    return {sound->GlobalX(), sound->GlobalY() + sound->Height() + 10, sound->Width(), 36};
}

void notifyBattlefieldExit() {
    auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    if (!env || env->PushLocalFrame(2) < 0) return;
    auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (activity) {
        auto method = env->GetMethodID(env->GetObjectClass(activity), "battlefieldExited", "()V");
        if (method) env->CallVoidMethod(activity, method);
    }
    env->PopLocalFrame(nullptr);
}

// A complete post-frame snapshot, never optimistic state based on which button Android clicked.
void updateBattlefieldOverlay() {
    std::array<jint, 7> state{};
    const auto buttons = Battlefield::snapshot();
    auto display = MCInput::Display();
    if (Battlefield::available() && display && !GuiSystem().ModalObject()) {
        const auto view = display->View();
        auto bar = TacticalInterface()->MechBar.Lock();
        auto map = TacticalMap();
        int mapRight = view.x, mapBottom = view.y;
        if (map && map->IsShowing()) {
            mapRight = map->GlobalX() + map->Width();
            mapBottom = map->GlobalY() + map->Height();
            for (const auto& handle : map->ChildList) {
                auto child = handle.Lock();
                if (!child || !child->IsShowing()) continue;
                mapRight = std::max(mapRight, child->GlobalX() + child->Width());
                mapBottom = std::max(mapBottom, child->GlobalY() + child->Height());
            }
        }
        auto point = [&](int x, int y) {
            float wx, wy;
            display->LogicalToWindow(x, y, wx, wy);
            return std::pair{jint(std::round(wx)), jint(std::round(wy))};
        };
        auto [left, top] = point(view.x, view.y);
        auto [right, bottom] = point(view.x + view.w, view.y + view.h);
        auto [hudRight, hudBottom] = point(mapRight, mapBottom);
        int barTop = bar ? point(view.x, bar->GlobalY()).second : bottom;
        state = {left, top, right, bottom, barTop, hudRight, hudBottom};
    }
    static std::array<jint, 7> previous{};
    static Battlefield::StateSnapshot previousButtons;
    const bool force = refreshBattlefield.exchange(false);
    if (!force && state == previous && buttons == previousButtons) return;
    auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    if (!env || env->PushLocalFrame(int(buttons.selected.size()) + 8) < 0) {
        refreshBattlefield.store(true);
        return;
    }
    bool delivered = false;
    auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (activity) {
        auto update = env->GetMethodID(env->GetObjectClass(activity), "setBattlefieldOverlay",
                                      "([I[Ljava/lang/String;Ljava/lang/String;)V");
        auto values = env->NewIntArray(state.size());
        auto selected = env->NewObjectArray(buttons.selected.size(), env->FindClass("java/lang/String"), nullptr);
        auto pending = buttons.pending ? env->NewStringUTF(buttons.pending->id) : nullptr;
        if (update && values && selected && !env->ExceptionCheck()) {
            for (size_t i = 0; i < buttons.selected.size(); ++i)
                env->SetObjectArrayElement(selected, i, env->NewStringUTF(buttons.selected[i]->id));
            env->SetIntArrayRegion(values, 0, state.size(), state.data());
            if (!env->ExceptionCheck()) {
                env->CallVoidMethod(activity, update, values, selected, pending);
                if (!env->ExceptionCheck()) {
                    previous = state;
                    previousButtons = buttons;
                    delivered = true;
                }
            }
        }
    }
    if (!delivered) refreshBattlefield.store(true);
    env->PopLocalFrame(nullptr);
}

void updateEntry() {
    static SDL_Rect previous{};
    static bool previousPause = false;
    bool paused = MissionPauseMenuVisible();
    SDL_Rect rect = menuEntry(paused);
    if (rect.w) {
        auto display = MCInput::Display();
        if (!display) return;
        float x0, y0, x1, y1;
        display->LogicalToWindow(rect.x, rect.y, x0, y0);
        display->LogicalToWindow(rect.x + rect.w, rect.y + rect.h, x1, y1);
        rect = {int(std::round(x0)), int(std::round(y0)), int(std::round(x1-x0)), int(std::round(y1-y0))};
    }
    if (paused == previousPause && SDL_RectsEqual(&rect, &previous)) return;
    auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    if (!env || env->PushLocalFrame(3) < 0) return;
    auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (activity) {
        jmethodID setEntry = env->GetMethodID(env->GetObjectClass(activity), "setPortSettingsEntry", "(IIIIZ)V");
        if (setEntry) {
            env->CallVoidMethod(activity, setEntry, rect.x, rect.y, rect.w, rect.h, static_cast<jboolean>(paused));
            previousPause = paused;
            previous = rect;
        }
    }
    env->PopLocalFrame(nullptr);
}
}

extern "C" JNIEXPORT void JNICALL
Java_org_mechcommander_redux_GameActivity_setShowFps(JNIEnv*, jclass, jboolean enabled) {
    showFps.store(enabled == JNI_TRUE, std::memory_order_relaxed);
}

extern "C" JNIEXPORT void JNICALL
Java_org_mechcommander_redux_BattlefieldControls_requestSnapshot(JNIEnv*, jclass) {
    refreshBattlefield.store(true);
}

// Link wrapping keeps Redux untouched. Read after logic, palette updates and drawing,
// including state changes caused by native panel clicks or physical keyboard events.
extern "C" int32_t __real__Z13UpdateDisplaybbibi(bool, bool, int32_t, bool, int32_t);
extern "C" int32_t __wrap__Z13UpdateDisplaybbibi(bool shot, bool noise, int32_t chance, bool progress, int32_t amount) {
    const auto result = __real__Z13UpdateDisplaybbibi(shot, noise, chance, progress, amount);
    updateBattlefieldOverlay();
    return result;
}

// Invalidate gestures from a closed battlefield before SDL drains queued input.
extern "C" bool __real__ZN7MCInput12PumpMessagesEv();
extern "C" bool __wrap__ZN7MCInput12PumpMessagesEv() {
    if (TouchInput::battlefieldExited()) notifyBattlefieldExit();
    bool running = __real__ZN7MCInput12PumpMessagesEv();
    if (running) {
        GShowFps = showFps.load(std::memory_order_relaxed);
        updateEntry();
    } else {
        TouchInput::dispatch(TouchInput::Cancel);
    }
    return running;
}
