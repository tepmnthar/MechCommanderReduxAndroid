package org.mechcommander.redux;

import android.app.ActivityManager;
import android.content.Context;
import android.content.Intent;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.Process;
import android.os.SystemClock;
import java.io.IOException;
import java.util.HashSet;
import java.util.List;
import java.util.Set;
import java.util.UUID;
import java.util.concurrent.Executors;
import org.json.JSONObject;

/** Main-process launch transaction. Preparation completes before a live engine is stopped. */
final class GameLauncher {
    static final String TICKET = "game.launchTicket";
    private static final Handler UI = new Handler(Looper.getMainLooper());
    private static final java.util.concurrent.ExecutorService WORKER = Executors.newSingleThreadExecutor();
    private static final Set<Runnable> listeners = new HashSet<>();
    private static Job job;
    static final class Job {
        int stage = R.string.localization_preparing;
        String error;
        Intent ready;
        boolean finished;
    }
    static Job current() { return job; }
    static void observe(Runnable listener) { listeners.add(listener); }
    static void forget(Runnable listener) { listeners.remove(listener); }
    static void changed() { for (Runnable listener : new HashSet<>(listeners)) listener.run(); }
    static void consume(Job expected) { if (job == expected) job = null; }
    static int enginePid(Context context) {
        List<ActivityManager.RunningAppProcessInfo> processes =
                context.getSystemService(ActivityManager.class).getRunningAppProcesses();
        if (processes != null) for (ActivityManager.RunningAppProcessInfo process : processes)
            if (process.uid == Process.myUid() && (context.getPackageName() + ":engine").equals(process.processName))
                return process.pid;
        return 0;
    }
    static void begin(Context context, boolean replace, boolean apply) {
        if (job != null) return; // An Activity recreation joins the existing transaction.
        Context app = context.getApplicationContext();
        Job pending = new Job(); job = pending;
        if (!replace && !apply && enginePid(app) != 0) {
            pending.ready = new Intent(app, GameActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK |
                    Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_SINGLE_TOP);
            pending.finished = true; changed(); return;
        }
        changed();
        WORKER.execute(() -> {
            try {
                LocalizationStore.Selection selection = apply ? LocalizationStore.draft(app) : LocalizationStore.active(app);
                if (apply && selection.identity().equals(LocalizationStore.active(app).identity()) && enginePid(app) != 0) {
                    UI.post(() -> {
                        pending.ready = new Intent(app, GameActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK |
                                Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_SINGLE_TOP);
                        pending.finished = true; changed();
                    });
                    return;
                }
                String root = PortSettings.preferences(app).getString(PortSettings.GAME_ROOT, "");
                if (root.isEmpty()) throw new IOException(app.getString(R.string.choose_folder_help));
                String directory = LocalizationStore.prepare(app, selection);
                JSONObject record = new JSONObject().put("ticket", UUID.randomUUID().toString())
                        .put("root", root).put("localization", directory).put("package", selection.identity()).put("claimed", false);
                UI.post(() -> { pending.stage = R.string.localization_restarting; changed(); });
                int previous = enginePid(app);
                if (previous != 0) Process.killProcess(previous);
                long deadline = SystemClock.uptimeMillis() + 10000;
                while (previous != 0 && enginePid(app) == previous) {
                    if (SystemClock.uptimeMillis() >= deadline) throw new IOException("The previous engine did not exit");
                    SystemClock.sleep(50);
                }
                LocalizationStore.publishLaunch(app, selection, apply, record);
                LocalizationStore.pruneRuns(app, directory);
                Intent launch = new Intent(app, GameActivity.class).putExtra(TICKET, record.getString("ticket"))
                        .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
                UI.post(() -> { pending.ready = launch; pending.finished = true; changed(); });
            } catch (Exception | LinkageError e) {
                UI.post(() -> { pending.error = e.getMessage() == null ? e.toString() : e.getMessage(); pending.finished = true; changed(); });
            }
        });
    }
    /** A ticket can start Redux exactly once. Recents cannot reuse a run after process death. */
    static synchronized Bundle claim(Context context, String ticket) {
        try {
            JSONObject record = new JSONObject(PortSettings.preferences(context).getString(LocalizationStore.LAUNCH, ""));
            if (ticket == null || !ticket.equals(record.getString("ticket")) || record.getBoolean("claimed")) return null;
            record.put("claimed", true);
            if (!PortSettings.preferences(context).edit().putString(LocalizationStore.LAUNCH, record.toString()).commit()) return null;
            Bundle result = new Bundle();
            result.putString("root", record.getString("root"));
            result.putString("localization", record.getString("localization"));
            return result;
        } catch (Exception e) { return null; }
    }
}
