package org.mechcommander.redux;

import android.app.Activity;
import android.app.ActivityManager;
import android.content.Intent;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.Process;
import java.util.List;

/** Home-screen entry point. Only an explicit Start game from settings replaces a live session. */
public final class PrepareActivity extends Activity {
    static final String ROOT = "game.root";

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        String root = PortSettings.preferences(this).getString(ROOT, "");
        if (root.isEmpty()) {
            startActivity(new Intent(this, PortSettingsActivity.class).putExtra("gameFiles", true));
        } else {
            startActivity(new Intent(this, GameActivity.class)
                    .addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_SINGLE_TOP));
        }
        finish();
    }

    private static int enginePid(Activity activity) {
        String engine = activity.getPackageName() + ":engine";
        List<ActivityManager.RunningAppProcessInfo> processes =
                activity.getSystemService(ActivityManager.class).getRunningAppProcesses();
        if (processes != null) {
            for (ActivityManager.RunningAppProcessInfo process : processes) {
                if (process.uid == Process.myUid() && engine.equals(process.processName)) return process.pid;
            }
        }
        return 0;
    }

    static void startFromSettings(PortSettingsActivity activity) {
        int previous = enginePid(activity);
        if (previous != 0) Process.killProcess(previous);
        // A blocked native thread cannot acknowledge a quit request. Wait for Android to
        // retire this PID before starting a new task with freshly read arguments.
        new Runnable() {
            final Handler handler = new Handler(Looper.getMainLooper());
            @Override public void run() {
                if (activity.isDestroyed() || activity.isFinishing()) return;
                if (previous != 0 && enginePid(activity) == previous) {
                    handler.postDelayed(this, 50);
                    return;
                }
                activity.startActivity(new Intent(activity, GameActivity.class)
                        .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
                activity.finish();
            }
        }.run();
    }
}
