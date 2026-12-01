// Android UI threads only enqueue work. All game pointers and cursor state below belong to the SDL thread.
#include "stdafx.h"
#include "TouchInput.h"
#include "BattlefieldCommands.h"
#include "PortMenu.h"
#include "camera/MCCamera.h"
#include "camera/MCMainWindow.h"
#include "camera/MCViewWindow.h"
#include "gui/MCGuiInput.h"
#include "gui/MCGuiSmackerWindow.h"
#include "gui/MCGuiSystem.h"
#include "gui/MCUpdateDisplay.h"
#include "gui/MCHardwareCursor.h"
#include "iface/MCKeyBindings.h"
#include "iface/MCTacticalInterface.h"
#include "main/MCMissionGlobals.h"
#include "mission/MCMission.h"
#include "mission/MCMissionResultsScreen.h"
#include "mission/MCScenario.h"
#include "platform/MCDisplay.h"
#include "platform/MCInput.h"
#include "terrain/MCTacticalMap.h"
#include "terrain/MCTacticalMapLayout.h"
#include "terrain/MCTerrain.h"
#ifdef __ANDROID__
#include <jni.h>
#include <sys/system_properties.h>
#endif

namespace {
using namespace TouchInput;
enum class Route { None, List, Terrain, Minimap };
using Object = std::shared_ptr<MCGuiObject>;

struct Touch {
    bool source = false, active = false, trace = false, pointer = false;
    MCPoint pos{}, anchor{};
    float startX = 0, startY = 0, carryX = 0, carryY = 0;
    Uint8 button = 0;
    bool cancelChord = false, deferredLeft = false;
    Uint64 idleSampleAt = 0;
    Route route = Route::None;
    std::weak_ptr<MCGuiObject> target, modal, grab, previousTapPane;
    MCTacmapPage page{};
};
thread_local Touch touch;
thread_local bool checkingScrollEdge = false;

bool descendsFrom(Object child, const Object& ancestor) {
    while (child && child != ancestor) child = child->ParentObject();
    return child && child == ancestor;
}

Object rootWindow() {
    if (EventsToMissionResultsScreen && Mission()) return Mission()->ResultsScreen.Lock();
    return ScreenWindow();
}

Object hit() {
    auto root = rootWindow();
    auto target = root ? root->FindObject(touch.anchor.x, touch.anchor.y) : nullptr;
    auto modal = GuiSystem().ModalObject();
    return !modal || descendsFrom(target, modal) ? target : nullptr;
}

void selectRoute() {
    touch.route = Route::None;
    touch.grab = GuiSystem().GrabbedObject();
    touch.modal = GuiSystem().ModalObject();
    // A support button captures the eventual target click. Two-finger pans still
    // follow the surface under the first finger, without releasing that capture.
    Object grab = touch.grab.lock();
    bool routeUnderGrab = !grab || Battlefield::targetingSupport();
    Object target = routeUnderGrab ? hit() : grab;
    touch.target = target;
    if (!target) return;
    if (routeUnderGrab && touch.modal.expired() && !EventsToMissionResultsScreen &&
        Scenario() && Turn > 0 && MainHolder() && target == MainHolder()->GetActivePane()) {
        touch.route = Route::Terrain;
        return;
    }
    auto map = TacticalMap();
    if (map && descendsFrom(target, map)) {
        touch.page = map->DisplayType;
        if (touch.page == MCTacmapPage::Map) {
            using namespace MCTacmapLayout;
            float x = touch.anchor.x - map->GlobalX() - MapLeft;
            float y = touch.anchor.y - map->GlobalY() - MapTop;
            if (target == map && x >= 0 && y >= 0 && x < MapPictureSide && y < MapPictureSide) {
                touch.route = Route::Minimap;
            }
            return; // Wheel events would zoom the map, even on some of its child controls.
        }
    }
    touch.route = Route::List;
}

int whole(float& remainder, float amount) {
    remainder += amount;
    int steps = static_cast<int>(remainder);
    remainder -= steps;
    return steps;
}

void pan(MCDisplay& display, float dx, float dy) {
    auto target = touch.target.lock();
    Object visible = target;
    const Object root = rootWindow();
    while (visible && visible != root && visible->IsShowing()) visible = visible->ParentObject();
    if (!target || !root || visible != root ||
        GuiSystem().ModalObject() != touch.modal.lock() || GuiSystem().GrabbedObject() != touch.grab.lock()) {
        touch.route = Route::None;
        return;
    }
    float x0, y0, x1, y1;
    display.WindowToLogical(touch.startX, touch.startY, x0, y0);
    display.WindowToLogical(touch.startX + dx, touch.startY + dy, x1, y1);
    dx = x1 - x0;
    dy = y1 - y0;
    auto map = TacticalMap();
    if (map && descendsFrom(target, map) && map->DisplayType != touch.page) {
        touch.route = Route::None;
        return;
    }
    if (touch.route == Route::Terrain) {
        auto camera = target->GetCamera();
        if (!camera || !camera->View() || !MainHolder() || target != MainHolder()->GetActivePane()) return;
        float sx = camera->View()->WorldScaleX() * 2 * MCTerrain::ProjectionCos;
        float sy = camera->View()->WorldScaleY() * 2 * MCTerrain::ProjectionSin;
        if (sx <= 0 || sy <= 0) return;
        camera->ScrollCamera(-dx / sx, -dy / sy);
        if (touch.trace) SDL_Log("Touch terrain %.2f %.2f camera %.1f %.1f scale %.2f selected %zu", dx, dy,
            camera->Position.X, camera->Position.Y, sx, TacticalInterface()->SelectedMovers.size());
    } else if (touch.route == Route::Minimap && map) {
        float factor = MCTacmapLayout::PictureToPixels / map->Zoom;
        int mx = whole(touch.carryX, -dx * map->MapWidth * factor);
        int my = whole(touch.carryY, -dy * map->MapHeight * factor);
        // ScrollMap rejects an axis when the entire step would overshoot its boundary.
        while (mx || my) {
            int x = std::clamp(mx, -1, 1), y = std::clamp(my, -1, 1);
            map->ScrollMap(x, y);
            mx -= x; my -= y;
        }
        if (touch.trace) SDL_Log("Touch minimap %d %d zoom %d", map->ScrollX, map->ScrollY, map->Zoom);
    } else if (touch.route == Route::List) {
        int steps = whole(touch.carryY, -dy / 16.0f);
        if (!steps) return;
        for (Object row = target; row; row = row->ParentObject()) {
            if (row->MouseWheel(steps, touch.anchor.x, touch.anchor.y)) {
                touch.target = row; // Rows may be recycled; pin routing to the scrolling owner.
                if (touch.trace) SDL_Log("Touch wheel %d at %d %d owner %p", steps, touch.anchor.x, touch.anchor.y, static_cast<void*>(row.get()));
                break;
            }
            if (row == touch.grab.lock() || row == touch.modal.lock()) break;
        }
    }
}

void place(MCDisplay& display, MCPoint point) {
    touch.pos = point;
    SDL_Event motion{};
    motion.type = SDL_EVENT_MOUSE_MOTION;
    motion.motion.windowID = SDL_GetWindowID(&display.Window());
    display.LogicalToWindow(point.x + 0.5f, point.y + 0.5f, motion.motion.x, motion.motion.y);
    MCInput::HandleEvent(motion);
    MouseScreenX = point.x;
    MouseScreenY = point.y;
    CheckMouse();
}

void button(MCDisplay& display, Uint8 key, bool down) {
    if (down ? touch.button != 0 : touch.button != key) return;
    SDL_Event event{};
    event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.windowID = SDL_GetWindowID(&display.Window());
    display.LogicalToWindow(touch.pos.x + 0.5f, touch.pos.y + 0.5f, event.button.x, event.button.y);
    event.button.button = key;
    event.button.down = down;
    touch.button = down ? key : 0;
    MCInput::HandleEvent(event);
    // Redux polls buttons once per frame. Consume each transition at its own position,
    // even if DOWN and UP arrived in a single Android input batch.
    CheckMouse();
    if (touch.trace) SDL_Log("Touch button %u %s at %d %d", key, down ? "down" : "up", touch.pos.x, touch.pos.y);
}

void keyEvent(SDL_Scancode scan, SDL_Keymod mods, bool down) {
    SDL_Event event{};
    event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.scancode = scan;
    event.key.key = SDL_GetKeyFromScancode(scan, mods, false);
    event.key.mod = mods;
    event.key.down = down;
    MCInput::HandleEvent(event);
}

void tap(MCDisplay& display, MCPoint end, bool twice) {
    auto pane = touch.target.lock();
    bool terrain = !Battlefield::pending() && touch.route == Route::Terrain && pane &&
                   MainHolder() && pane == MainHolder()->GetActivePane() &&
                   Battlefield::available() && !GuiSystem().GrabbedObject() && !GuiSystem().ModalObject();
    bool run = twice && terrain && pane == touch.previousTapPane.lock();
    touch.previousTapPane = terrain && !run ? pane : nullptr;
    if (!Battlefield::beginClick(run)) return;
    button(display, SDL_BUTTON_LEFT, true);
    if (end.x != touch.pos.x || end.y != touch.pos.y) place(display, end);
    button(display, SDL_BUTTON_LEFT, false);
    Battlefield::endClick();
}

// Opt-in diagnostics for device acceptance (debug.mcredux.touch). Sample the live camera,
// not a screenshot: animated units can make two frames differ while the view is stationary.
void traceCamera(const char* phase) {
    if (!touch.trace || !MainHolder() || !MainHolder()->GetActivePane() || !TacticalInterface()) return;
    if (auto camera = MainHolder()->GetActivePane()->GetCamera()) {
        SDL_Log("Touch %s camera %.3f %.3f selected %zu", phase, camera->Position.X, camera->Position.Y,
                TacticalInterface()->SelectedMovers.size());
    }
}

void finishTouch(MCDisplay& display, bool cancelled = false) {
    if (cancelled && touch.button) {
        // Cancel a combat selection without converting an interrupted press into an order.
        if (auto tactical = TacticalInterface(); tactical && Scenario() && Turn > 0) {
            tactical->MouseDown = false;
            if (auto pane = tactical->DragTarget.lock()) {
                pane->SelectionBox = {};
                if (GuiSystem().Grabs(*pane)) GuiSystem().Release();
                tactical->DragTarget.reset();
                GuiSystem().SetCursorVisible(true);
            }
        }
        // A grabbed GUI control must see the release to clear its tracking state. Standard
        // buttons only invoke their callback if released inside. Do not send a drag to (0,0).
        MouseScreenX = OldMouseX = -1;
        MouseScreenY = OldMouseY = -1;
        button(display, touch.button, false);
        MouseScreenX = OldMouseX = touch.pos.x;
        MouseScreenY = OldMouseY = touch.pos.y;
    } else if (touch.button) {
        button(display, touch.button, false);
    }
    touch.active = false;
    touch.deferredLeft = false;
    touch.cancelChord = false;
    touch.route = Route::None;
    touch.target.reset();
    if (touch.trace) {
        SDL_Log("Touch ended at %d %d", touch.pos.x, touch.pos.y);
        traceCamera("released");
        touch.idleSampleAt = SDL_GetTicks() + 600;
    }
}

} // namespace

bool MissionPauseMenuVisible() {
    return GamePaused && !GameAsked && !EventsToMissionResultsScreen && Scenario() && MainHolder() &&
           MainHolder()->GetActivePane() && HasGuiSystem() && ScreenWindow() &&
           !GuiSystem().ModalObject() && !GuiSystem().GrabbedObject();
}

void TouchInput::forgetTap() { touch.previousTapPane.reset(); }
bool TouchInput::ownsCursor() { return touch.source; }
bool TouchInput::showingPointer() { return touch.pointer; }

bool TouchInput::battlefieldExited() {
    static bool wasAvailable = false;
    bool available = Battlefield::available();
    bool exited = wasAvailable && !available;
    wasAvailable = available;
    if (exited || (!available && (Battlefield::pending() || touch.pointer))) dispatch(Cancel);
    return exited;
}

void TouchInput::dispatch(Action kind, float wx, float wy) {
    auto display = MCInput::Display();
    bool gui = display && HasGuiSystem() && ScreenWindow();
    if (kind == Cancel || kind == PhysicalMouse || kind == Escape || kind == PauseAbort || kind == PauseResume) {
        touch.pointer = false;
        if (touch.active) {
            if (gui) finishTouch(*display, true);
            else {
                if (touch.button) {
                    SDL_Event release{};
                    release.type = SDL_EVENT_MOUSE_BUTTON_UP;
                    release.button.button = touch.button;
                    MCInput::HandleEvent(release);
                }
                touch = {};
            }
        }
        Battlefield::cancel();
    }
    if (kind == PhysicalMouse) {
        touch.source = false;
        touch.idleSampleAt = 0;
        if (touch.trace) SDL_Log("Touch external pointer restored");
        return;
    }
    if (kind == PointerEnd) { touch.pointer = false; return; }
    if (!gui || kind == Cancel) return;
    if (kind == PauseAbort || kind == PauseResume) {
        if (MissionPauseMenuVisible()) {
            auto scan = kind == PauseAbort ? SDL_SCANCODE_RETURN : SDL_SCANCODE_ESCAPE;
            keyEvent(scan, SDL_GetModState(), true);
            keyEvent(scan, SDL_GetModState(), false);
        }
        return;
    }
    if (kind == Escape) {
        touch.previousTapPane.reset();
        bool movie = GuiSystem().SmackerWindow != nullptr;
        bool paused = GamePaused;
        keyEvent(SDL_SCANCODE_ESCAPE, SDL_GetModState(), true);
        keyEvent(SDL_SCANCODE_ESCAPE, SDL_GetModState(), false);
        if (touch.trace) SDL_Log("Touch Back Esc movie %d paused %d -> %d", int(movie), int(paused), int(GamePaused));
        return;
    }
    if (kind == End) {
        if (touch.active) finishTouch(*display);
        return;
    }
    if (kind == ChordBegin) {
        touch.cancelChord = Battlefield::cancellableByChord();
        forgetTap();
        return;
    }
    if (kind == ChordTap) {
        if (touch.cancelChord) {
            if (Battlefield::cancellableByChord()) Battlefield::cancel();
        }
        return;
    }
    if (touch.cancelChord && (kind == RightDown || kind == RightUp || kind == Move)) return;
    if (kind == Scroll) {
        if (touch.active && !touch.button && touch.route != Route::None) pan(*display, wx, wy);
        return;
    }
    float x, y;
    bool inside = display->WindowToLogical(wx, wy, x, y);
    const SDL_Rect view = display->View();
    if (view.w <= 0 || view.h <= 0) return;
    MCPoint point{std::clamp(int(x), view.x, view.x + view.w - 1),
                  std::clamp(int(y), view.y, view.y + view.h - 1)};
    if (kind == PointerBegin || kind == PointerMove) {
        if (!Battlefield::available() || touch.active || (kind == PointerMove && !touch.pointer)) return;
        if (kind == PointerBegin) forgetTap();
        touch.source = touch.pointer = true;
        place(*display, point);
        return;
    }
    if (kind == Begin) {
        if (touch.active) finishTouch(*display, true);
        touch.cancelChord = false;
        if (!inside) {
            touch.previousTapPane.reset();
            return;
        }
        touch.source = true;
        touch.active = true;
        touch.idleSampleAt = 0;
        touch.anchor = point;
        touch.startX = wx; touch.startY = wy;
        touch.carryX = touch.carryY = 0;
#ifdef __ANDROID__
        char trace[PROP_VALUE_MAX]{};
        __system_property_get("debug.mcredux.touch", trace);
        touch.trace = trace[0] == '1';
#endif
        selectRoute();
        if (!GuiSystem().CurrentObject()) OldMouseX = -1;
        place(*display, point);
        return;
    }
    if (!touch.active) return;
    if (kind == Tap || kind == DoubleTap) {
        tap(*display, point, kind == DoubleTap);
        return;
    }
    if (kind == LeftDown) {
        forgetTap();
        auto cmd = Battlefield::pending();
        touch.deferredLeft = cmd && cmd->kind == Battlefield::Kind::Oneshot;
    }
    if (touch.deferredLeft) {
        // Until movement passes slop, this could still be a stationary full click.
        if (kind == LeftUp) {
            touch.deferredLeft = false;
            tap(*display, point, false);
        } else if (kind == DragThreshold) {
            touch.deferredLeft = false;
            button(*display, SDL_BUTTON_LEFT, true);
        }
        return;
    }
    if (kind == DragThreshold) return;
    place(*display, point);
    if (kind == LeftDown || kind == LeftUp) button(*display, SDL_BUTTON_LEFT, kind == LeftDown);
    if (kind == RightDown || kind == RightUp) button(*display, SDL_BUTTON_RIGHT, kind == RightDown);
}

#ifdef __ANDROID__
// A finger has no system mouse sprite on which to carry the inventory art.
// Returning false asks the existing drag widget to paint itself in the game frame.
extern "C" bool __real__Z21MCHardwareCursorCarryR11MCGuiObjectRK6MCPane(MCGuiObject&, const MCPane&);
extern "C" bool __wrap__Z21MCHardwareCursorCarryR11MCGuiObjectRK6MCPane(MCGuiObject& obj, const MCPane& pixels) {
    return !touch.source && __real__Z21MCHardwareCursorCarryR11MCGuiObjectRK6MCPane(obj, pixels);
}

// Only the battlefield edge check gets an inset position. Hit testing and the normal
// per-frame tactical update keep reading the last real touch, including after release.
MCPoint originalCursor() asm("__real__ZN7MCInput12GetCursorPosEv");
MCPoint androidCursor() asm("__wrap__ZN7MCInput12GetCursorPosEv");
MCPoint androidCursor() {
    if (!touch.source) return originalCursor();
    if (checkingScrollEdge) {
        const auto& area = GuiSystem().ScrollRect;
        if (area.left < area.right && area.top < area.bottom) {
            return {std::clamp(touch.pos.x, area.left, area.right - 1),
                    std::clamp(touch.pos.y, area.top, area.bottom - 1)};
        }
    }
    return touch.pos;
}
extern "C" void __real__Z12ScrollScreenv();
extern "C" void __wrap__Z12ScrollScreenv() {
    checkingScrollEdge = true;
    __real__Z12ScrollScreenv();
    checkingScrollEdge = false;
    if (touch.idleSampleAt && SDL_GetTicks() >= touch.idleSampleAt) {
        touch.idleSampleAt = 0;
        traceCamera("idle");
    }
}

namespace {
struct Input { TouchInput::Action kind; float x, y; };
void SDLCALL process(void* raw) {
    std::unique_ptr<Input> in(static_cast<Input*>(raw));
    TouchInput::dispatch(in->kind, in->x, in->y);
}
}

extern "C" JNIEXPORT void JNICALL
Java_org_mechcommander_redux_TouchSurface_input(JNIEnv*, jclass, jint kind, jfloat x, jfloat y) {
    if (!(SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO)) return;
    auto event = std::make_unique<Input>(Input{static_cast<Action>(kind), x, y});
    auto* data = event.release();
    if (!SDL_RunOnMainThread(process, data, false)) delete data;
}

#endif
