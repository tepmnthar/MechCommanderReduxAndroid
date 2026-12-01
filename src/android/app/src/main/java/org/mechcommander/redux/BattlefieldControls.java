package org.mechcommander.redux;

import android.content.Context;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.Arrays;
import java.util.HashSet;
import java.util.Set;

/** GameActivity API for a battle overlay. Trigger only after the owning finger releases inside its button. */
final class BattlefieldControls {
    enum Kind { INSTANT, ONESHOT, HOLD }

    static final class Command {
        final String id;
        final int label;
        final Kind kind;
        private final int index;
        private Command(String id, int label, int index) {
            this.id = id;
            this.label = label;
            this.index = index;
            this.kind = Kind.values()[kind(index)];
        }
    }

    static final class State {
        static final State EMPTY = new State(new String[0], null);
        final Set<String> selected;
        final String pendingId;
        State(String[] selectedIds, String pendingId) {
            this.selected = Collections.unmodifiableSet(new HashSet<>(Arrays.asList(selectedIds)));
            this.pendingId = pendingId;
        }
    }

    static native void requestSnapshot();

    private final TouchSurface touch;
    private final List<Command> commands;

    BattlefieldControls(TouchSurface touch) {
        this.touch = touch;
        Context context = touch.getContext();
        String[] ids = entries();
        List<Command> list = new ArrayList<>(ids.length);
        for (String id : ids) {
            int label = context.getResources().getIdentifier(id, "string", context.getPackageName());
            if (label == 0) throw new IllegalStateException("Missing command label " + id);
            list.add(new Command(id, label, list.size()));
        }
        commands = Collections.unmodifiableList(list);
    }

    List<Command> catalog() { return commands; }
    void trigger(Command command) {
        if (touch.acceptOverlayInput()) activate(command.index);
    }
    void cancel() {
        touch.clearTapHistory();
        chord(-1);
    }
    Command pending() {
        int index = activeIndex();
        return index < 0 ? null : commands.get(index);
    }

    // Reserved for instantaneous player-defined chords. Uses the Redux packed binding format.
    void instantChord(int binding) {
        if (touch.acceptOverlayInput()) chord(binding);
    }

    private static native String[] entries();
    private static native int activeIndex();
    private static native int kind(int index);
    private static native void activate(int index);
    private static native void chord(int binding);
}
