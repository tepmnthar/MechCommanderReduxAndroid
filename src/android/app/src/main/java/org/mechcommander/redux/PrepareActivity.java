package org.mechcommander.redux;

import android.content.Intent;
import android.os.Bundle;
import android.view.View;
import android.widget.TextView;

/** Home-screen entry point and main-process preparation progress. */
public final class PrepareActivity extends PortUiActivity {
    private boolean resumed;
    private final Runnable update = this::refresh;
    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN |
                View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
        if (PortSettings.preferences(this).getString(PortSettings.GAME_ROOT, "").isEmpty()) {
            startActivity(new Intent(this, PortSettingsActivity.class).putExtra("gameFiles", true)); finish(); return;
        }
        setContentView(R.layout.prepare_game);
        findViewById(R.id.prepare_settings).setOnClickListener(v -> {
            GameLauncher.Job job = GameLauncher.current();
            if (job != null && job.finished) GameLauncher.consume(job);
            startActivity(new Intent(this, PortSettingsActivity.class).putExtra("localization", true)); finish();
        });
        beginLaunch(state == null);
    }
    @Override protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        beginLaunch(true);
        refresh();
    }
    private void beginLaunch(boolean newRequest) {
        GameLauncher.Job previous = GameLauncher.current();
        // A fresh request retries an abandoned result; recreation joins in-flight work.
        if (newRequest && previous != null && previous.finished) GameLauncher.consume(previous);
        GameLauncher.begin(this, getIntent().getBooleanExtra("restart", false), getIntent().getBooleanExtra("applyLocalization", false));
    }
    private void refresh() {
        if (isFinishing() || !resumed) return;
        GameLauncher.Job job = GameLauncher.current();
        if (job == null) return;
        if (job.ready != null) { startActivity(job.ready); GameLauncher.consume(job); finish(); return; }
        TextView status = findViewById(R.id.prepare_status);
        if (status == null) return;
        status.setText(job.error == null ? getString(job.stage)
                : getString(R.string.localization_start_failed, UiFailure.describe(this, job.error)));
        findViewById(R.id.prepare_progress).setVisibility(job.finished ? View.GONE : View.VISIBLE);
        findViewById(R.id.prepare_settings).setVisibility(job.finished ? View.VISIBLE : View.GONE);
    }
    @Override protected void onResume() { super.onResume(); resumed = true; GameLauncher.observe(update); refresh(); }
    @Override protected void onPause() { resumed = false; GameLauncher.forget(update); super.onPause(); }
    static void startFromSettings(PortSettingsActivity activity) { startFromSettings(activity, false); }
    static void startFromSettings(PortSettingsActivity activity, boolean localization) {
        activity.startActivity(new Intent(activity, PrepareActivity.class).putExtra("restart", true)
                .putExtra("applyLocalization", localization).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
        activity.finish();
    }
}
