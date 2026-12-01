# Battlefield overlay state

The game thread owns all Redux objects and all commands. Android sends stable command IDs through `BattlefieldControls.trigger`; `requestSnapshot()` only requests a fresh read. Neither action predicts selection in the view.

`Battlefield::snapshot()` reads the pending command, native tool button selection, and armed support button with mouse capture. The Android-only `UpdateDisplay` linker wrapper samples after the native interface draws. A complete snapshot (`selectedIds`, `pendingId`, viewport/HUD bounds) is sent after changes or an explicit refresh request. IDs absent from `selectedIds` are unselected. Geometry changes rebuild the layout; selection changes only invalidate affected keys. Activity restoration, layout changes and expanding the overlay request a fresh snapshot.

Selected paths use stateful vector colors, preserving each layer's alpha. Finger-down only changes the border; the hand retains its separate pressed treatment. State delivery never disarms an active pointer.

The six attack commands (C/S/M/L/E/O) share an exclusion group. Before activating an unselected attack command, the game-thread adapter cancels any selected member: native modes through the already-selected panel button's toggle action, E/O through pending-command cleanup. Escape is not used because Redux also routes it to the pause menu. Native selection remains authoritative and is never predicted by Android. Tapping the native C/S/M/L panel while E/O is pending performs the same cleanup before injecting the click, so an E/O key release cannot reset the newly selected mode. Repeating a selected command retains its existing toggle-off behavior; movement and support commands are outside this group.

Two-finger priority is menu dismissal, cancellable pending command, then the original mouse gesture. E/O are pending oneshots but are not chord-cancellable. Menu ownership is Android-side; command cancellation is decided in queue order on the game thread. Panning preserves pending commands. Overlay hiding/disable and lifecycle cleanup release only port-owned keys and pending commands; they do not reset or restore native modes. If normal key releases change Redux state, the next snapshot reports that change.

The desktop `battlefield_input_test` exercises both binding presets, native panel and physical keyboard state, support capture, E/O exceptions, and key ownership with dummy SDL video/audio. Android verification additionally covers JNI delivery, actual multi-touch routing, lifecycle and rendered layouts.
