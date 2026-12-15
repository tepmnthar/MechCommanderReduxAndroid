package org.mechcommander.redux;

import android.app.Dialog;
import android.content.Context;
import android.content.SharedPreferences;
import android.view.View;
import android.view.ViewConfiguration;
import android.view.Window;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.RadioGroup;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;

final class PortSettings {
    private static final int MIN = 150, MAX = 800, STEP = 25;
    private static final String USE_SYSTEM = "touch.hold.system", CUSTOM_MS = "touch.hold.ms";

    private static final int TAP_MAX = 600;
    private static final String SYSTEM_TAP = "touch.doubleTap.system", CUSTOM_TAP = "touch.doubleTap.ms";

    static final String GAME_ROOT = "game.root";
    static final String TOUCH_ENABLED = "touch.enabled";
    static final String SHOW_BATTLEFIELD_BUTTONS = "touch.showBattlefieldButtons";
    static final String OPACITY = "overlay.opacityPercent";
    static final String BUTTON_LAYOUT = "touch.buttonLayout";
    static final String DEFAULT_LAYOUT = "full";
    static final String SHOW_FPS = "display.fps";
    static final boolean DEFAULT_TOUCH_ENABLED = true, DEFAULT_SHOW_BUTTONS = true, DEFAULT_SHOW_FPS = false;
    static final int DEFAULT_OPACITY = 100;
    private static final String ON_MOVEMENT = "touch.hold.onMovement";

    static SharedPreferences preferences(Context context) {
        return context.getSharedPreferences("port_settings", Context.MODE_PRIVATE);
    }

    private static int customDelay(SharedPreferences prefs) {
        return roundedDelay(prefs.getInt(CUSTOM_MS, ViewConfiguration.getLongPressTimeout()), MAX);
    }

    private static int roundedDelay(int value, int max) {
        value = Math.max(MIN, Math.min(max, value));
        return MIN + Math.round((value - MIN) / (float) STEP) * STEP;
    }

    static int holdDelay(Context context) {
        SharedPreferences prefs = preferences(context);
        if (prefs.getBoolean(ON_MOVEMENT, false)) return 0;
        return prefs.getBoolean(USE_SYSTEM, true) ? ViewConfiguration.getLongPressTimeout() : customDelay(prefs);
    }

    static int doubleTapInterval(Context context) {
        SharedPreferences prefs = preferences(context);
        int system = ViewConfiguration.getDoubleTapTimeout();
        return prefs.getBoolean(SYSTEM_TAP, true) ? system : roundedDelay(prefs.getInt(CUSTOM_TAP, system), TAP_MAX);
    }

    private interface Bind { void bind(View page); }
    private static final class Section {
        final int title, layout;
        final Bind binder;
        Section(int title, int layout, Bind binder) {
            this.title = title;
            this.layout = layout;
            this.binder = binder;
        }
    }
    private static Section[] sections(PortSettingsActivity activity) {
        return new Section[] {
            new Section(R.string.settings_language, R.layout.language_settings, activity::bindLanguage),
            new Section(R.string.game_files, R.layout.game_files, activity::bindGameFiles),
            new Section(R.string.localization, R.layout.localization_settings, activity::bindLocalization),
            new Section(R.string.overlay_gestures, R.layout.touch_settings, PortSettings::bindTouch),
            new Section(R.string.overlay_settings, R.layout.battlefield_settings, PortSettings::bindBattlefield),
            new Section(R.string.display, R.layout.display_settings, PortSettings::bindDisplay),
            new Section(R.string.tutorial, R.layout.settings_article, PortSettingsContent::tutorial),
            new Section(R.string.credits, R.layout.settings_article, PortSettingsContent::credits)
        };
    }

    static Dialog show(PortSettingsActivity activity, int initialSection) {
        Dialog dialog = new Dialog(activity, R.style.PortDialog);
        dialog.setContentView(R.layout.port_settings);
        dialog.setTitle(R.string.port_settings);
        dialog.findViewById(R.id.done).setOnClickListener(v -> dialog.dismiss());
        ScrollView content = dialog.findViewById(R.id.settings_content);
        LinearLayout sections = dialog.findViewById(R.id.sections);
        Section[] pages = sections(activity);
        Section selected = pages[0];
        for (Section section : pages) {
            if (section.title == initialSection) selected = section;
            Button link = (Button) activity.getLayoutInflater().inflate(R.layout.settings_link, sections, false);
            link.setId(section.title);
            link.setText(section.title);
            link.setOnClickListener(v -> showSection(content, section, sections));
            sections.addView(link);
        }
        showSection(content, selected, sections);
        Window window = dialog.getWindow();
        window.addFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE);
        window.getDecorView().setSystemUiVisibility(activity.getWindow().getDecorView().getSystemUiVisibility());
        dialog.show();
        window.clearFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE);
        View root = activity.getWindow().getDecorView();
        int width = root.getWidth(), height = root.getHeight();
        if (width == 0 || height == 0) {
            width = activity.getResources().getDisplayMetrics().widthPixels;
            height = activity.getResources().getDisplayMetrics().heightPixels;
        }
        if (android.os.Build.VERSION.SDK_INT >= 30) {
            android.view.WindowMetrics metrics = activity.getWindowManager().getCurrentWindowMetrics();
            android.graphics.Insets cutout = metrics.getWindowInsets().getInsetsIgnoringVisibility(
                    android.view.WindowInsets.Type.displayCutout());
            width = Math.min(width, metrics.getBounds().width() - cutout.left - cutout.right);
        } else if (android.os.Build.VERSION.SDK_INT >= 28 && root.getRootWindowInsets() != null) {
            android.view.DisplayCutout cutout = root.getRootWindowInsets().getDisplayCutout();
            if (cutout != null) {
                int fullWidth = activity.getResources().getDisplayMetrics().widthPixels;
                width = Math.min(width, fullWidth - cutout.getSafeInsetLeft() - cutout.getSafeInsetRight());
            }
        }
        window.setLayout(Math.round(width * 0.90f), Math.round(height * 0.90f));
        return dialog;
    }

    private static void showSection(ScrollView content, Section section, LinearLayout links) {
        content.removeAllViews();
        View page = android.view.LayoutInflater.from(content.getContext()).inflate(section.layout, content, false);
        content.addView(page);
        section.binder.bind(page);
        content.scrollTo(0, 0);
        for (int i = 0; i < links.getChildCount(); ++i) links.getChildAt(i).setSelected(links.getChildAt(i).getId() == section.title);
    }

    private static void bindDisplay(View page) {
        SharedPreferences prefs = preferences(page.getContext());
        android.widget.Switch toggle = page.findViewById(R.id.show_fps);
        toggle.setChecked(prefs.getBoolean(SHOW_FPS, DEFAULT_SHOW_FPS));
        toggle.setOnCheckedChangeListener((button, enabled) -> prefs.edit().putBoolean(SHOW_FPS, enabled).apply());
    }

    private static void bindTouch(View page) {
        Context context = page.getContext();
        SharedPreferences prefs = preferences(context);
        android.widget.Switch toggle = page.findViewById(R.id.touch_enabled);
        toggle.setChecked(prefs.getBoolean(TOUCH_ENABLED, DEFAULT_TOUCH_ENABLED));
        View holdOptions = page.findViewById(R.id.hold_options);
        RadioGroup mode = page.findViewById(R.id.delay_mode);
        SeekBar slider = page.findViewById(R.id.delay);
        TextView current = page.findViewById(R.id.current_delay);
        ((TextView) page.findViewById(R.id.min_delay)).setText(context.getString(R.string.delay_ms, MIN));
        ((TextView) page.findViewById(R.id.max_delay)).setText(context.getString(R.string.delay_ms, MAX));
        Runnable refresh = () -> {
            holdOptions.setVisibility(toggle.isChecked() ? View.VISIBLE : View.GONE);
            int selected = mode.getCheckedRadioButtonId();
            boolean system = selected == R.id.system_delay;
            boolean sliding = selected != R.id.movement_delay;
            slider.setVisibility(sliding ? View.VISIBLE : View.GONE);
            page.findViewById(R.id.delay_values).setVisibility(sliding ? View.VISIBLE : View.GONE);
            int value = system ? ViewConfiguration.getLongPressTimeout() : customDelay(prefs);
            slider.setEnabled(!system);
            slider.setProgress(Math.round((value - MIN) / (float) STEP));
            current.setText(context.getString(R.string.delay_ms, value));
        };
        int selected = prefs.getBoolean(USE_SYSTEM, true) ? R.id.system_delay : R.id.custom_delay;
        mode.check(prefs.getBoolean(ON_MOVEMENT, false) ? R.id.movement_delay : selected);
        slider.setMax((MAX - MIN) / STEP);
        refresh.run();
        toggle.setOnCheckedChangeListener((button, enabled) -> {
            prefs.edit().putBoolean(TOUCH_ENABLED, enabled).apply();
            refresh.run();
        });
        mode.setOnCheckedChangeListener((group, id) -> {
            SharedPreferences.Editor edit = prefs.edit().putBoolean(ON_MOVEMENT, id == R.id.movement_delay);
            if (id != R.id.movement_delay) edit.putBoolean(USE_SYSTEM, id == R.id.system_delay);
            edit.apply();
            refresh.run();
        });
        bindSlider(slider, current, prefs, CUSTOM_MS);
        bindDoubleTap(page, prefs);
    }

    private static void bindBattlefield(View page) {
        Context context = page.getContext();
        SharedPreferences prefs = preferences(context);
        android.widget.Switch showButtons = page.findViewById(R.id.show_battlefield_buttons);
        showButtons.setChecked(prefs.getBoolean(SHOW_BATTLEFIELD_BUTTONS, DEFAULT_SHOW_BUTTONS));
        View layoutOptions = page.findViewById(R.id.button_layout_options);
        layoutOptions.setVisibility(showButtons.isChecked() ? View.VISIBLE : View.GONE);
        showButtons.setOnCheckedChangeListener((button, shown) -> {
            prefs.edit().putBoolean(SHOW_BATTLEFIELD_BUTTONS, shown).apply();
            layoutOptions.setVisibility(shown ? View.VISIBLE : View.GONE);
        });
        RadioGroup layouts = page.findViewById(R.id.button_layout);
        SettingsActionButton.keepEnglishSize(layouts.findViewById(R.id.layout_basic), R.string.overlay_basic);
        SettingsActionButton.keepEnglishSize(layouts.findViewById(R.id.layout_advanced), R.string.overlay_advanced);
        SettingsActionButton.keepEnglishSize(layouts.findViewById(R.id.layout_full), R.string.overlay_full);
        String preset = prefs.getString(BUTTON_LAYOUT, DEFAULT_LAYOUT);
        layouts.check("basic".equals(preset) ? R.id.layout_basic :
                "advanced".equals(preset) ? R.id.layout_advanced : R.id.layout_full);
        layouts.setOnCheckedChangeListener((group, id) -> prefs.edit().putString(BUTTON_LAYOUT,
                id == R.id.layout_basic ? "basic" : id == R.id.layout_advanced ? "advanced" : "full").apply());
        SeekBar opacity = page.findViewById(R.id.overlay_opacity_slider);
        TextView value = page.findViewById(R.id.opacity_value);
        opacity.setProgress((prefs.getInt(OPACITY, DEFAULT_OPACITY) - 20) / 5);
        Runnable refresh = () -> {
            float alpha = (20 + opacity.getProgress() * 5) / 100f;
            value.setText(String.format(context.getResources().getConfiguration().getLocales().get(0), "%.2f", alpha));
        };
        refresh.run();
        opacity.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar bar, int progress, boolean fromUser) {
                if (fromUser) prefs.edit().putInt(OPACITY, 20 + progress * 5).apply();
                refresh.run();
            }
            public void onStartTrackingTouch(SeekBar bar) {}
            public void onStopTrackingTouch(SeekBar bar) {}
        });
    }

    private static void bindDoubleTap(View page, SharedPreferences prefs) {
        Context context = page.getContext();
        RadioGroup mode = page.findViewById(R.id.tap_mode);
        SeekBar slider = page.findViewById(R.id.tap_interval);
        TextView current = page.findViewById(R.id.current_tap);
        ((TextView) page.findViewById(R.id.min_tap)).setText(context.getString(R.string.delay_ms, MIN));
        ((TextView) page.findViewById(R.id.max_tap)).setText(context.getString(R.string.delay_ms, TAP_MAX));
        slider.setMax((TAP_MAX - MIN) / STEP);
        Runnable refresh = () -> {
            int value = doubleTapInterval(context);
            current.setText(context.getString(R.string.delay_ms, value));
            slider.setProgress(Math.round((value - MIN) / (float) STEP));
            slider.setEnabled(mode.getCheckedRadioButtonId() == R.id.custom_tap);
        };
        mode.check(prefs.getBoolean(SYSTEM_TAP, true) ? R.id.system_tap : R.id.custom_tap);
        refresh.run();
        mode.setOnCheckedChangeListener((group, id) -> {
            prefs.edit().putBoolean(SYSTEM_TAP, id == R.id.system_tap).apply();
            refresh.run();
        });
        bindSlider(slider, current, prefs, CUSTOM_TAP);
    }

    private static void bindSlider(SeekBar slider, TextView current, SharedPreferences prefs, String key) {
        slider.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            public void onStartTrackingTouch(SeekBar bar) {}
            public void onStopTrackingTouch(SeekBar bar) {}
            public void onProgressChanged(SeekBar bar, int progress, boolean fromUser) {
                if (!fromUser) return;
                int value = MIN + STEP * progress;
                prefs.edit().putInt(key, value).apply();
                current.setText(current.getContext().getString(R.string.delay_ms, value));
            }
        });
    }
}
