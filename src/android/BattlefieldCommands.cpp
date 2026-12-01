#include "stdafx.h"
#include "BattlefieldCommands.h"
#include "TouchInput.h"
#include "camera/MCMainWindow.h"
#include "gui/MCGuiInput.h"
#include "gui/MCGuiGlobals.h"
#include "gui/MCGuiSystem.h"
#include "gui/MCUpdateDisplay.h"
#include "iface/MCTacticalInterface.h"
#include "main/MCMissionGlobals.h"
#include "mission/MCMission.h"
#include "mission/MCScenario.h"
#include "platform/MCInput.h"
#include "terrain/MCTacticalMap.h"
#include "terrain/MCTerrain.h"
#include <atomic>

namespace Battlefield {
namespace {
using Key = MCKeyCommand;
using Mode = MCInterfaceMode;
constexpr Command commands[] = {
    {"battle_stop", Kind::Instant, Key::Stop},
    {"battle_select_multiple_units", Kind::Hold, Key::Unused},
    {"battle_link_lance1", Kind::Instant, Key::LinkLance1},
    {"battle_link_lance2", Kind::Instant, Key::LinkLance2},
    {"battle_link_lance3", Kind::Instant, Key::LinkLance3},
    {"battle_link_lance4", Kind::Instant, Key::LinkLance4},
    {"battle_select_lance1", Kind::Instant, Key::SelectLance1},
    {"battle_select_lance2", Kind::Instant, Key::SelectLance2},
    {"battle_select_lance3", Kind::Instant, Key::SelectLance3},
    {"battle_select_lance4", Kind::Instant, Key::SelectLance4},
    {"battle_add_lance1", Kind::Instant, Key::AddLance1},
    {"battle_add_lance2", Kind::Instant, Key::AddLance2},
    {"battle_add_lance3", Kind::Instant, Key::AddLance3},
    {"battle_add_lance4", Kind::Instant, Key::AddLance4},
    {"battle_break_lances", Kind::Instant, Key::BreakLances},
    {"battle_select_visible", Kind::Instant, Key::SelectVisible},
    {"battle_power_up", Kind::Instant, Key::PowerUp},
    {"battle_power_down", Kind::Instant, Key::PowerDown},
    {"battle_zoom_in", Kind::Instant, Key::ZoomIn, Key::ZoomInAlternate},
    {"battle_zoom_out", Kind::Instant, Key::ZoomOut, Key::ZoomOutAlternate},
    {"battle_run", Kind::Instant, Mode::Run},
    {"battle_jump", Kind::Instant, Mode::Jump},
    {"battle_info", Kind::Oneshot, Key::Info},
    {"battle_attack_from_position", Kind::Instant, Mode::AttackFromPosition},
    {"battle_attack_short_range", Kind::Instant, Mode::AttackShortRange},
    {"battle_attack_medium_range", Kind::Instant, Mode::AttackMediumRange},
    {"battle_attack_long_range", Kind::Instant, Mode::AttackLongRange},
    {"battle_attack_conserving_ammo", Kind::Oneshot, Key::AttackConservingAmmo},
    {"battle_attack_optimal_range", Kind::Oneshot, Key::AttackOptimalRange},
    {"battle_guard", Kind::Instant, Mode::Guard},
    {"battle_lay_mines", Kind::Oneshot, Key::LayMines, Key::LayMinesAlternate},
    {"battle_artillery1", Kind::Instant, Support::SmallArtillery},
    {"battle_artillery2", Kind::Instant, Support::LargeArtillery},
    {"battle_artillery3", Kind::Instant, Support::SensorProbe},
    {"battle_artillery4", Kind::Instant, Support::CameraDrone},
    {"battle_eject", Kind::Oneshot, Key::Eject},
    {"battle_camera_follow", Kind::Oneshot, Key::CameraFollow},
    {"battle_aim_head", Kind::Oneshot, Key::AimHead},
    {"battle_aim_center_torso", Kind::Oneshot, Key::AimCenterTorso},
    {"battle_aim_left_torso", Kind::Oneshot, Key::AimLeftTorso},
    {"battle_aim_right_torso", Kind::Oneshot, Key::AimRightTorso},
    {"battle_aim_left_arm", Kind::Oneshot, Key::AimLeftArm},
    {"battle_aim_right_arm", Kind::Oneshot, Key::AimRightArm},
    {"battle_aim_left_leg", Kind::Oneshot, Key::AimLeftLeg},
    {"battle_aim_right_leg", Kind::Oneshot, Key::AimRightLeg},
    {"battle_forced_order", Kind::Hold, Key::ForcedOrder, Key::ForcedOrderAlternate},
    {"battle_forced_run", Kind::Hold, Key::ForcedRun},
    {"battle_forced_jump", Kind::Hold, Key::ForcedJump},
    {"battle_lay_mines_alternate", Kind::Hold, Key::LayMinesAlternate},
};

std::atomic<const Command*> armed{nullptr};
std::vector<SDL_Scancode> heldKeys;
std::vector<SDL_Scancode> clickKeys;
struct Modifier { uint32_t bit; SDL_Scancode scan, other; SDL_Keymod mask; int leftVk, rightVk; };
constexpr Modifier modifiers[] = {
    {KeyCtrl, SDL_SCANCODE_LCTRL, SDL_SCANCODE_RCTRL, SDL_KMOD_LCTRL, VK_LCONTROL, VK_RCONTROL},
    {KeyShift, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RSHIFT, SDL_KMOD_LSHIFT, VK_LSHIFT, VK_RSHIFT},
    {KeyAlt, SDL_SCANCODE_LALT, SDL_SCANCODE_RALT, SDL_KMOD_LALT, VK_LMENU, VK_RMENU}
};

SDL_Scancode scanFor(uint32_t binding) {
    const auto code = binding & ~MCKeyBindings::ModifierBits;
    for (int i = 1; i < SDL_SCANCODE_COUNT; ++i) {
        auto scan = static_cast<SDL_Scancode>(i);
        auto pc = MCInput::Win32ScanCode(scan);
        if (pc.Code && (pc.Code | (pc.Extended ? 0x100u : 0u)) == code) return scan;
    }
    return SDL_SCANCODE_UNKNOWN;
}

int virtualKey(SDL_Scancode scan) {
    const auto mods = SDL_GetModState();
    return MCInput::VirtualKeyFromScancode(scan, SDL_GetKeyFromScancode(scan, mods, false), mods & SDL_KMOD_NUM);
}

void send(SDL_Scancode scan, bool down) {
    SDL_Keymod mods = SDL_GetModState();
    for (const auto& mod : modifiers) {
        bool own = scan == mod.scan || scan == mod.other;
        if (own ? down : MCInput::IsKeyDown(virtualKey(mod.scan))) mods |= mod.mask;
    }
    SDL_Event event{};
    event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.scancode = scan;
    event.key.key = SDL_GetKeyFromScancode(scan, mods, false);
    event.key.mod = mods;
    event.key.down = down;
    MCInput::HandleEvent(event);
}

bool press(uint32_t binding, std::vector<SDL_Scancode>& owned) {
    if (binding == MCKeyBindings::NoKey) return false;
    auto main = scanFor(binding);
    if (main == SDL_SCANCODE_UNKNOWN || !virtualKey(main)) return false;
    auto acquire = [&](SDL_Scancode scan) {
        if (MCInput::IsKeyDown(virtualKey(scan))) return;
        owned.push_back(scan);
        send(scan, true);
    };
    for (const auto& mod : modifiers)
        if (binding & mod.bit && main != mod.scan && main != mod.other) acquire(mod.scan);
    acquire(main);
    return true;
}

void release(std::vector<SDL_Scancode>& owned) {
    if (owned.empty()) return;
    const bool* physical = SDL_GetKeyboardState(nullptr);
    for (auto scan : std::views::reverse(owned)) {
        // A hardware key can take ownership after the touch chord began.
        if (physical[scan]) continue;
        send(scan, false);
        // Redux also stores an aggregate VK_SHIFT/CONTROL/MENU. Restore it if the
        // opposite hardware key had *already reached Redux* before this cleanup.
        for (const auto& mod : modifiers) {
            if (scan != mod.scan && scan != mod.other) continue;
            auto other = scan == mod.scan ? mod.other : mod.scan;
            int sidedVk = other == mod.other ? mod.rightVk : mod.leftVk;
            if (physical[other] && MCInput::IsKeyDown(sidedVk)) send(other, true);
        }
    }
    owned.clear();
}

uint32_t boundKey(Key key, Key alternate = Key::Unused) {
    auto iface = TacticalInterface();
    auto binding = iface->Key(key);
    if (binding == MCKeyBindings::NoKey && alternate != Key::Unused) binding = iface->Key(alternate);
    return binding;
}

uint32_t bindingFor(const Command& command) {
    // Multi-selection always reads Shift directly in the game's mouse handler.
    auto key = std::get<Key>(command.action);
    if (key == Key::Unused) return KeyShift | MCInput::Win32ScanCode(SDL_SCANCODE_LSHIFT).Code;
    return boundKey(key, command.alternate);
}

bool waypoint(const Command* command) {
    return command && command->kind == Kind::Hold && std::get<Key>(command->action) != Key::Unused;
}

std::shared_ptr<MCGuiButton> panelButton(const Command& command, MCTacticalMap& map) {
    if (auto mode = std::get_if<Mode>(&command.action)) {
        for (const auto& handle : map.ToolButtons) {
            auto button = handle.Lock();
            if (button && button->Action == *mode) return button;
        }
    } else if (auto support = std::get_if<Support>(&command.action)) {
        return map.ArtilleryButtons[static_cast<size_t>(*support)].Lock();
    }
    return nullptr;
}

void clickPanelButton(const Command& command) {
    auto map = TacticalMap();
    if (!map || GuiSystem().ModalObject()) return;
    auto button = panelButton(command, *map);
    if (!button) return;
    MCGuiEvent event{};
    event.X = button->GlobalX() + button->Width()/2;
    event.Y = button->GlobalY() + button->Height()/2;
    auto receiver = GuiSystem().GrabbedObject();
    if (receiver) {
        // A support strike waiting for its target owns the next click, even on the HUD.
        // A covered or hidden control must never supply a battlefield target coordinate.
        if (!targetingSupport() || ScreenWindow()->FindObject(event.X, event.Y) != button) return;
    } else {
        receiver = button;
    }
    event.Target = receiver;
    event.Type = MCGuiEventType::LeftButtonDown;
    event.LeftButton = 0xff;
    receiver->HandleEvent(event);
    event.Type = MCGuiEventType::LeftButtonUp;
    event.LeftButton = 0;
    receiver->HandleEvent(event);
}

bool attackMode(const Command& command) {
    if (auto mode = std::get_if<Mode>(&command.action)) {
        return *mode == Mode::AttackFromPosition || *mode == Mode::AttackShortRange ||
               *mode == Mode::AttackMediumRange || *mode == Mode::AttackLongRange;
    }
    auto key = std::get_if<Key>(&command.action);
    return key && (*key == Key::AttackConservingAmmo || *key == Key::AttackOptimalRange);
}

// E/O share the native attack buttons' exclusion group, but not their state ownership.
// Use the real button's release action: a global Escape also opens the pause menu.
bool prepareAttack(const Command& command) {
    if (!attackMode(command)) return true;
    const auto state = snapshot();
    if (std::ranges::find(state.selected, &command) != state.selected.end()) return true;
    for (const auto* old : state.selected) {
        if (!attackMode(*old)) continue;
        if (old == pending()) {
            cancel();
        } else {
            // A captured/modal interaction must not turn this cancellation into a target click.
            if (GuiSystem().GrabbedObject() || GuiSystem().ModalObject()) return false;
            clickPanelButton(*old);
            const auto map = TacticalMap();
            const auto button = map ? std::static_pointer_cast<MCToolPalButton>(panelButton(*old, *map)) : nullptr;
            if (button && button->Pushed) return false;
        }
    }
    return true;
}
} // namespace

std::span<const Command> catalog() { return commands; }

const Command* find(std::string_view id) {
    for (const auto& command : commands)
        if (command.id == id) return &command;
    return nullptr;
}

const Command* pending() { return armed.load(); }

bool cancellableByChord() {
    const auto* command = pending();
    if (!command) return false;
    const auto* key = std::get_if<Key>(&command->action);
    return !key || (*key != Key::AttackConservingAmmo && *key != Key::AttackOptimalRange);
}

StateSnapshot snapshot() {
    StateSnapshot state;
    if (!available()) return state;
    state.pending = pending();
    const auto map = TacticalMap();
    const auto support = targetingSupport();
    for (const auto& command : commands) {
        bool selected = state.pending == &command;
        if (map) {
            if (const auto* mode = std::get_if<Mode>(&command.action)) {
                for (const auto& handle : map->ToolButtons) {
                    const auto button = handle.Lock();
                    if (button && button->Action == *mode) {
                        selected = button->Pushed && !button->Disabled;
                        break;
                    }
                }
            } else if (const auto* slot = std::get_if<Support>(&command.action)) {
                const auto button = map->ArtilleryButtons[static_cast<size_t>(*slot)].Lock();
                selected = button && button == support && !button->Disabled;
            }
        }
        if (selected) state.selected.push_back(&command);
    }
    return state;
}

bool available() {
    return HasGuiSystem() && ScreenWindow() && TacticalInterface() && Scenario() && Turn > 0 &&
           Mission() && Mission()->State == MCMissionState::Scenario &&
           !GamePaused && !GameAsked && !EventsToMissionResultsScreen;
}

std::shared_ptr<MCArtilleryButton> targetingSupport() {
    auto strike = std::dynamic_pointer_cast<MCArtilleryButton>(GuiSystem().GrabbedObject());
    return strike && strike->Armed ? strike : nullptr;
}

void cancel() {
    TouchInput::forgetTap();
    release(clickKeys);
    release(heldKeys);
    armed.store(nullptr);
}

void instantChord(uint32_t binding) {
    cancel();
    if (!available()) return;
    std::vector<SDL_Scancode> keys;
    press(binding, keys);
    release(keys);
}

void activate(std::string_view id) {
    auto entry = find(id);
    if (!entry) return;
    const auto& command = *entry;
    TouchInput::forgetTap();
    if (!available()) { cancel(); return; }
    if (!prepareAttack(command)) return;
    if (pending() == &command) { cancel(); return; }
    if (!std::holds_alternative<Key>(command.action)) {
        if (!waypoint(pending())) cancel();
        clickPanelButton(command);
        return;
    }
    auto binding = bindingFor(command);
    if (command.kind == Kind::Instant) { instantChord(binding); return; }
    cancel();
    bool mineWaypoint = std::get<Key>(command.action) == Key::LayMinesAlternate;
    if (mineWaypoint && binding == MCKeyBindings::NoKey) binding = TacticalInterface()->Key(Key::LayMines);
    if (scanFor(binding) == SDL_SCANCODE_UNKNOWN) return;
    if (command.kind == Kind::Hold) {
        if (!press(binding, heldKeys)) { cancel(); return; }
        // With a plain rebound mine key, select mining before pressing the force key:
        // the laptop preset's force key is Ctrl and would change the preceding binding.
        if (mineWaypoint && !(binding & KeyCtrl) && !press(boundKey(Key::ForcedOrder, Key::ForcedOrderAlternate), heldKeys)) {
            cancel();
            return;
        }
    }
    armed.store(&command);
}

bool beginClick(bool doubleTapRun) {
    const auto* cmd = pending();
    if (cmd && attackMode(*cmd) && HasGuiSystem() && !GuiSystem().GrabbedObject() && !GuiSystem().ModalObject()) {
        // A tap on a native attack button is a mode selection, not an E/O target.
        // Consume the old oneshot before its key could interfere with that button's click.
        const auto map = TacticalMap();
        const auto target = ScreenWindow()->FindObject(MouseScreenX, MouseScreenY);
        if (map) for (const auto& next : commands) {
            if (!attackMode(next) || !std::holds_alternative<Mode>(next.action)) continue;
            const auto button = std::static_pointer_cast<MCToolPalButton>(panelButton(next, *map));
            if (button && target == button && !button->Pushed) {
                if (!prepareAttack(next)) return false;
                cmd = pending();
                break;
            }
        }
    }
    if (cmd && cmd->kind == Kind::Oneshot) {
        if (!press(bindingFor(*cmd), clickKeys)) { cancel(); return false; }
    } else if (!cmd && doubleTapRun) {
        press(boundKey(Key::Run, Key::RunAlternate), clickKeys);
    }
    // Do the tactical cursor update that normally falls between hardware key-down and mouse-down.
    if ((cmd || doubleTapRun) && available()) UpdateMouseStateCallback();
    return true;
}

void endClick() {
    release(clickKeys);
    auto cmd = pending();
    if (cmd && cmd->kind == Kind::Oneshot) armed.store(nullptr);
}
}
