#pragma once

namespace TouchInput {
// Values are shared with TouchSurface. Window coordinates except for Scroll (window delta).
enum Action { Begin, Move, LeftDown, LeftUp, RightDown, RightUp, Scroll, End, PhysicalMouse, Cancel,
              Tap, DoubleTap, Escape, PauseAbort, PauseResume, ChordBegin, ChordTap, DragThreshold,
              PointerBegin, PointerMove, PointerEnd };
bool ownsCursor();
bool showingPointer();
void dispatch(Action kind, float x = 0, float y = 0);
bool battlefieldExited();
void forgetTap();
}
