#pragma once

namespace TouchInput {
// Window coordinates except for Scroll (window delta).
enum Action {
#define MC_TOUCH_ACTION(cpp, java, value) cpp = value,
#include "TouchActions.def"
#undef MC_TOUCH_ACTION
};
bool ownsCursor();
bool showingPointer();
void dispatch(Action kind, float x = 0, float y = 0);
bool battlefieldExited();
void forgetTap();
}
