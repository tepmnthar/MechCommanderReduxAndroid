#pragma once

#include "iface/MCKeyBindings.h"
#include <span>
#include <variant>
#include <vector>

class MCArtilleryButton;

namespace Battlefield {
enum class Kind { Instant, Oneshot, Hold };
// The four slots in the tactical map, in screen order.
enum class Support { SmallArtillery, LargeArtillery, SensorProbe, CameraDrone };
struct Command {
    const char* id; // Stable Android string resource name and UI identifier.
    Kind kind;
    std::variant<MCKeyCommand, MCInterfaceMode, Support> action;
    MCKeyCommand alternate = MCKeyCommand::Unused;
};
std::span<const Command> catalog();
const Command* find(std::string_view id);
const Command* pending(); // Snapshot safe to read on the Android UI thread.
bool cancellableByChord(); // E/O are oneshots, but never consume a two-finger right click.
struct StateSnapshot {
    const Command* pending = nullptr;
    std::vector<const Command*> selected;
    bool operator==(const StateSnapshot&) const = default;
};
StateSnapshot snapshot(); // Read only, on the game thread after the native UI updates.

// All mutations, including the complete click between beginClick/endClick, run on the SDL thread.
bool available();
std::shared_ptr<MCArtilleryButton> targetingSupport();
void activate(std::string_view id);
void instantChord(uint32_t packedBinding);
void cancel();
bool beginClick(bool doubleTapRun);
void endClick();
}
