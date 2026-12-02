package org.mechcommander.redux;

import android.content.Context;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.content.Intent;
import android.os.Build;
import android.os.Bundle;
import android.view.KeyEvent;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.util.TypedValue;
import android.widget.Button;
import android.widget.RelativeLayout;
import android.content.pm.ActivityInfo;
import android.view.MotionEvent;
import android.os.Handler;
import android.os.Looper;
import android.os.Process;
import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

public final class GameActivity extends SDLActivity {
    private static native void setShowFps(boolean enabled);
    private TouchSurface touch;
    private BattlefieldControls controls;
    private BattlefieldOverlay overlay;
    private boolean resumed;
    private String[] launchArguments;

    BattlefieldControls battlefieldControls() {
        if (controls == null) controls = new BattlefieldControls(touch);
        return controls;
    }

    // Called by the game thread on pause/results/mission exit.
    public void battlefieldExited() {
        if (touch != null) touch.battlefieldExited();
    }
    // Called only when the battlefield viewport, protected HUD or armed command changes.
    public void setBattlefieldOverlay(int[] scene, String[] selectedIds, String pendingId) {
        runOnUiThread(() -> {
            if (overlay != null && !isDestroyed()) overlay.scene(scene, new BattlefieldControls.State(selectedIds, pendingId));
        });
    }

    private Button abortEntry, settingsEntry, resumeEntry;
    private final Handler ui = new Handler(Looper.getMainLooper());
    private final Runnable hideBars = this::hideGameBars;

    @Override protected void onCreate(Bundle savedState) {
        super.onCreate(savedState);
        if (touch == null) return;
        overlay = new BattlefieldOverlay(this, touch);
        mLayout.addView(overlay, new RelativeLayout.LayoutParams(-1, -1));
        touch.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> {
            if (l != ol || t != ot || r != or || b != ob) overlay.foreground(resumed && hasWindowFocus());
        });
        abortEntry = menuButton(() -> touch.pauseAction(true));
        settingsEntry = menuButton(() -> {
            touch.cancelGesture();
            startActivity(new Intent(this, PortSettingsActivity.class));
        });
        resumeEntry = menuButton(() -> touch.pauseAction(false));
        if (Build.VERSION.SDK_INT >= 30) {
            mLayout.setOnApplyWindowInsetsListener((view, insets) -> {
                if (insets.isVisible(WindowInsets.Type.statusBars()) ||
                        insets.isVisible(WindowInsets.Type.navigationBars())) scheduleHide();
                return view.onApplyWindowInsets(insets);
            });
        }
        if (Build.VERSION.SDK_INT >= 33) {
            getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
                    android.window.OnBackInvokedDispatcher.PRIORITY_DEFAULT, this::gameBack);
        }
    }

    private Button menuButton(Runnable action) {
        Button button = new Button(this);
        button.setAllCaps(false);
        button.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL));
        button.setLetterSpacing(0);
        button.setBackgroundResource(R.drawable.settings_entry);
        button.setTextColor(0xffe4f4f2);
        button.setPadding(4, 0, 4, 0);
        button.setMinWidth(0);
        button.setMinHeight(0);
        button.setSingleLine();
        button.setVisibility(View.GONE);
        button.setOnClickListener(v -> action.run());
        mLayout.addView(button);
        return button;
    }

    private static void setMenuText(Button button, Context labels, int resource) {
        button.setTextLocales(labels.getResources().getConfiguration().getLocales());
        button.setText(labels.getText(resource));
    }

    private void fitMenuText() {
        if (settingsEntry.getVisibility() != View.VISIBLE) return;
        int width = settingsEntry.getLayoutParams().width, height = settingsEntry.getLayoutParams().height;
        Button[] buttons = {abortEntry, settingsEntry, resumeEntry};
        Paint measure = new Paint(settingsEntry.getPaint());
        float size = TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_SP, 16, getResources().getDisplayMetrics());
        measure.setTextSize(size);
        float longest = 1f;
        for (Button button : buttons) {
            if (button.getVisibility() == View.VISIBLE)
                longest = Math.max(longest, measure.measureText(button.getText().toString()));
        }
        float fit = Math.min(1f, Math.min((width - 12f) / longest, height * .74f / measure.getFontSpacing()));
        for (Button button : buttons)
            button.setTextSize(TypedValue.COMPLEX_UNIT_PX, Math.max(1f, size * fit));
    }

    // Positions come from the active Redux pane, including the SDL viewport transform.
    public void setPortSettingsEntry(int x, int y, int width, int height, boolean paused) {
        runOnUiThread(() -> {
            if (settingsEntry == null || isDestroyed()) return;
            Button[] buttons = {abortEntry, settingsEntry, resumeEntry};
            int gap = Math.round(width * .05f);
            for (int i = 0; i < buttons.length; i++) {
                Button button = buttons[i];
                if (width <= 0 || height <= 0 || (!paused && button != settingsEntry)) {
                    button.setVisibility(View.GONE);
                    continue;
                }
                RelativeLayout.LayoutParams params = new RelativeLayout.LayoutParams(width, height);
                params.leftMargin = touch.getLeft() + x + (i - 1) * (width + gap);
                params.topMargin = touch.getTop() + y;
                button.setLayoutParams(params);
                button.setVisibility(View.VISIBLE);
            }
            fitMenuText();
        });
    }

    private void gameBack() {
        if (touch != null) touch.escape();
    }

    @Override public void onBackPressed() {
        if (touch == null) super.onBackPressed();
        else gameBack();
    }

    @Override public boolean dispatchTouchEvent(MotionEvent event) {
        if (touch != null && event.getActionMasked() == MotionEvent.ACTION_DOWN &&
                event.getToolType(0) == MotionEvent.TOOL_TYPE_MOUSE) externalPointer();
        if (overlay != null && overlay.route(event)) return true;
        return super.dispatchTouchEvent(event);
    }

    private void externalPointer() {
        if (overlay != null) overlay.disarm();
        touch.externalPointer();
    }

    @Override public boolean dispatchKeyEvent(KeyEvent event) {
        // Some devices deliver Back as a hardware key even in gesture navigation.
        if (event.getKeyCode() == KeyEvent.KEYCODE_BACK && touch != null &&
                !event.isFromSource(android.view.InputDevice.SOURCE_MOUSE)) {
            if (event.getAction() == KeyEvent.ACTION_UP && !event.isCanceled()) gameBack();
            return true;
        }
        if (touch != null && !event.isSystem() && event.isFromSource(android.view.InputDevice.SOURCE_KEYBOARD))
            externalPointer();
        return super.dispatchKeyEvent(event);
    }

    @Override public void setOrientationBis(int width, int height, boolean resizable, String hint) {
        // SDL's resizable-window default also allows portrait; Redux always targets landscape.
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
    }

    @Override protected SDLSurface createSDLSurface(Context context) {
        touch = new TouchSurface(context);
        return touch;
    }

    @Override public boolean dispatchGenericMotionEvent(MotionEvent event) {
        if (touch != null && event.getPointerCount() > 0 && event.getToolType(0) == MotionEvent.TOOL_TYPE_MOUSE)
            externalPointer();
        return super.dispatchGenericMotionEvent(event);
    }

    @Override public void onWindowFocusChanged(boolean focused) {
        if (!focused && touch != null) touch.cancelGesture();
        super.onWindowFocusChanged(focused);
        if (overlay != null) overlay.foreground(resumed && focused);
        ui.removeCallbacks(hideBars);
        if (focused) hideGameBars();
    }

    @Override public void onSystemUiVisibilityChange(int visibility) {
        // Own the timer here so SDL cannot switch the window back to sticky navigation.
        if ((visibility & View.SYSTEM_UI_FLAG_FULLSCREEN) == 0 ||
                (visibility & View.SYSTEM_UI_FLAG_HIDE_NAVIGATION) == 0) scheduleHide();
    }

    private void scheduleHide() {
        if (!hasWindowFocus()) return;
        ui.removeCallbacks(hideBars);
        ui.postDelayed(hideBars, 2000);
    }

    private void hideGameBars() {
        if (!hasWindowFocus() || isFinishing() || isDestroyed()) return;
        View decor = getWindow().getDecorView();
        if (Build.VERSION.SDK_INT >= 30) {
            WindowInsetsController bars = getWindow().getInsetsController();
            if (bars != null) {
                // Sticky mode reserves the first side swipe; keep single-swipe Back available.
                bars.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_DEFAULT);
                bars.hide(WindowInsets.Type.systemBars());
            }
        } else {
            decor.setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN |
                    View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_FULLSCREEN |
                    View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE);
        }
    }

    @Override protected void onResume() {
        super.onResume();
        resumed = true;
        if (touch != null) {
            PortSettingsSnapshot settings = GameSettingsProvider.read(this);
            Context labels = UiLanguage.context(this, settings.uiLanguage);
            setMenuText(abortEntry, labels, R.string.pause_abort);
            setMenuText(settingsEntry, labels, R.string.port_settings);
            setMenuText(resumeEntry, labels, R.string.pause_resume);
            fitMenuText();
            touch.setTouchEnabled(settings.touchEnabled);
            overlay.configure(settings.showButtons, settings.buttonLayout, settings.opacityPercent / 100f, labels);
            overlay.foreground(hasWindowFocus());
            touch.doubleTapInterval = settings.doubleTapInterval;
            touch.holdDelay = settings.holdDelay;
            setShowFps(settings.showFps);
        }
    }

    @Override protected void onPause() {
        resumed = false;
        if (overlay != null) overlay.foreground(false);
        if (touch != null) touch.cancelGesture();
        ui.removeCallbacks(hideBars);
        super.onPause();
    }

    @Override
    protected void main() {
        // Android may resurrect an old Recents intent in a new process. Claiming a launch
        // ticket once prevents that process from reusing yesterday's mutable run directory.
        Bundle launch = getContentResolver().call(android.net.Uri.parse("content://" + getPackageName() + ".gameSettings"),
                "claimLaunch", getIntent().getStringExtra(GameLauncher.TICKET), null);
        if (launch == null) {
            runOnUiThread(() -> startActivity(new Intent(this, PrepareActivity.class)
                    .putExtra("restart", true).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)));
            return;
        }
        String root = launch.getString("root", ""), localization = launch.getString("localization", "");
        launchArguments = localization.isEmpty() ? new String[]{"--data", root, "--user", root, "-renderer", "software"} :
                new String[]{"--data", root, "--user", root, "--localization", localization, "-renderer", "software"};
        android.util.Log.i("MCGLocalization", "Starting data/user=" + root + " localization=" + localization);
        super.main();
    }

    @Override
    protected String[] getArguments() {
        return launchArguments;
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        // Redux owns process-lifetime state. Start the next session in a fresh
        // engine process after Android finishes destroying the SDL activity.
        new Handler(Looper.getMainLooper()).post(() -> Process.killProcess(Process.myPid()));
    }
}
