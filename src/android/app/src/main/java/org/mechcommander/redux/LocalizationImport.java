package org.mechcommander.redux;

import android.content.Context;
import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import java.util.HashSet;
import java.util.Set;
import java.util.concurrent.Executors;

/** Survives settings Activity recreation; never holds an Activity or alters a live engine. */
final class LocalizationImport {
    private static final Handler UI = new Handler(Looper.getMainLooper());
    private static final java.util.concurrent.ExecutorService WORKER = Executors.newSingleThreadExecutor();
    private static final Set<Runnable> listeners = new HashSet<>();
    static boolean busy;
    static int stage;
    static String error;
    static void observe(Runnable listener) { listeners.add(listener); listener.run(); }
    static void forget(Runnable listener) { listeners.remove(listener); }
    static void notifyChanged() { for (Runnable listener : new HashSet<>(listeners)) listener.run(); }
    static void start(Context context, Uri uri) {
        if (busy) return;
        Context app = context.getApplicationContext();
        busy = true; error = null; stage = R.string.localization_copying; notifyChanged();
        WORKER.execute(() -> {
            String failure = null;
            try {
                org.json.JSONObject pack = LocalizationStore.importZip(app, uri,
                        message -> UI.post(() -> { stage = message; notifyChanged(); }));
                LocalizationStore.saveDraft(app, new LocalizationStore.Selection(pack, true));
            } catch (Exception | LinkageError e) { failure = e.getMessage() == null ? e.toString() : e.getMessage(); }
            final String result = failure;
            UI.post(() -> { busy = false; error = result; notifyChanged(); });
        });
    }
}
