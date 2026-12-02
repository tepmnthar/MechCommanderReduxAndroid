package org.mechcommander.redux;

import android.content.Context;
import android.content.SharedPreferences;
import android.os.Bundle;
import android.view.ViewConfiguration;

/** Immutable settings message between the launcher and the engine process. */
final class PortSettingsSnapshot {
    private static final String HOLD_DELAY = "holdDelay", DOUBLE_TAP = "doubleTapInterval";
    final String gameRoot, buttonLayout, uiLanguage;
    final boolean touchEnabled, showButtons, showFps;
    final int opacityPercent, holdDelay, doubleTapInterval;

    private PortSettingsSnapshot(Bundle values) {
        gameRoot = values.getString(PortSettings.GAME_ROOT, "");
        uiLanguage = values.getString(UiLanguage.PREFERENCE, UiLanguage.ENGLISH);
        buttonLayout = values.getString(PortSettings.BUTTON_LAYOUT, PortSettings.DEFAULT_LAYOUT);
        touchEnabled = values.getBoolean(PortSettings.TOUCH_ENABLED, PortSettings.DEFAULT_TOUCH_ENABLED);
        showButtons = values.getBoolean(PortSettings.SHOW_BATTLEFIELD_BUTTONS, PortSettings.DEFAULT_SHOW_BUTTONS);
        showFps = values.getBoolean(PortSettings.SHOW_FPS, PortSettings.DEFAULT_SHOW_FPS);
        opacityPercent = values.getInt(PortSettings.OPACITY, PortSettings.DEFAULT_OPACITY);
        holdDelay = values.getInt(HOLD_DELAY, ViewConfiguration.getLongPressTimeout());
        doubleTapInterval = values.getInt(DOUBLE_TAP, ViewConfiguration.getDoubleTapTimeout());
    }

    static PortSettingsSnapshot fromBundle(Bundle values) {
        if (values == null) throw new IllegalStateException("Settings provider returned no snapshot");
        return new PortSettingsSnapshot(values);
    }

    static PortSettingsSnapshot read(Context context) {
        SharedPreferences prefs = PortSettings.preferences(context);
        Bundle values = new Bundle();
        values.putString(UiLanguage.PREFERENCE, UiLanguage.selected(context));
        values.putString(PortSettings.GAME_ROOT, prefs.getString(PortSettings.GAME_ROOT, ""));
        values.putString(PortSettings.BUTTON_LAYOUT, prefs.getString(PortSettings.BUTTON_LAYOUT, PortSettings.DEFAULT_LAYOUT));
        values.putBoolean(PortSettings.TOUCH_ENABLED, prefs.getBoolean(PortSettings.TOUCH_ENABLED, PortSettings.DEFAULT_TOUCH_ENABLED));
        values.putBoolean(PortSettings.SHOW_BATTLEFIELD_BUTTONS, prefs.getBoolean(PortSettings.SHOW_BATTLEFIELD_BUTTONS, PortSettings.DEFAULT_SHOW_BUTTONS));
        values.putBoolean(PortSettings.SHOW_FPS, prefs.getBoolean(PortSettings.SHOW_FPS, PortSettings.DEFAULT_SHOW_FPS));
        values.putInt(PortSettings.OPACITY, prefs.getInt(PortSettings.OPACITY, PortSettings.DEFAULT_OPACITY));
        values.putInt(HOLD_DELAY, PortSettings.holdDelay(context));
        values.putInt(DOUBLE_TAP, PortSettings.doubleTapInterval(context));
        return fromBundle(values);
    }

    Bundle toBundle() {
        Bundle values = new Bundle();
        values.putString(UiLanguage.PREFERENCE, uiLanguage);
        values.putString(PortSettings.GAME_ROOT, gameRoot);
        values.putString(PortSettings.BUTTON_LAYOUT, buttonLayout);
        values.putBoolean(PortSettings.TOUCH_ENABLED, touchEnabled);
        values.putBoolean(PortSettings.SHOW_BATTLEFIELD_BUTTONS, showButtons);
        values.putBoolean(PortSettings.SHOW_FPS, showFps);
        values.putInt(PortSettings.OPACITY, opacityPercent);
        values.putInt(HOLD_DELAY, holdDelay);
        values.putInt(DOUBLE_TAP, doubleTapInterval);
        return values;
    }
}
