package org.mechcommander.redux;

import android.content.Context;
import android.content.SharedPreferences;
import android.net.Uri;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.util.Comparator;
import org.json.JSONException;
import org.json.JSONObject;

/** Main-process storage. Package bytes and writable runs never share files. */
final class LocalizationStore {
    private static final String ACTIVE = "localization.active", ENABLED = "localization.enabled";
    private static final String DRAFT = "localization.draft", DRAFT_ENABLED = "localization.draftEnabled";
    static final String LAUNCH = "localization.launch";
    private static final long MAX_ZIP = 1024L * 1024 * 1024;

    static final class Selection {
        final JSONObject pack;
        final boolean enabled;
        Selection(JSONObject pack, boolean enabled) { this.pack = pack; this.enabled = pack != null && enabled; }
        String identity() { return enabled ? pack.optString("digest") : ""; }
        String json() { return pack == null ? "" : pack.toString(); }
    }
    interface Progress { void stage(int message); }
    static File packages(Context c) { return new File(c.getFilesDir(), "localization/packages"); }
    static File cache(Context c) { return new File(c.getCacheDir(), "localization/packages"); }
    static File runs(Context c) { return new File(c.getCacheDir(), "localization/runs"); }

    private static Selection read(Context c, String key, String enabledKey) throws IOException {
        SharedPreferences prefs = PortSettings.preferences(c);
        String json = prefs.getString(key, "");
        try { return new Selection(json.isEmpty() ? null : new JSONObject(json), prefs.getBoolean(enabledKey, false)); }
        catch (JSONException e) { throw new IOException("Saved localization selection is invalid", e); }
    }
    static Selection active(Context c) throws IOException { return read(c, ACTIVE, ENABLED); }
    static Selection draft(Context c) throws IOException {
        return PortSettings.preferences(c).contains(DRAFT) ? read(c, DRAFT, DRAFT_ENABLED) : active(c);
    }
    static void saveDraft(Context c, Selection selection) throws IOException {
        if (!PortSettings.preferences(c).edit().putString(DRAFT, selection.json())
                .putBoolean(DRAFT_ENABLED, selection.enabled).commit()) throw new IOException("Cannot save package selection");
    }
    static void publishLaunch(Context c, Selection selection, boolean apply, JSONObject launch) throws IOException {
        SharedPreferences.Editor edit = PortSettings.preferences(c).edit().putString(LAUNCH, launch.toString());
        if (apply) edit.putString(ACTIVE, selection.json()).putBoolean(ENABLED, selection.enabled);
        if (!edit.commit()) throw new IOException("Cannot save game launch settings");
    }

    static JSONObject importZip(Context c, Uri uri, Progress progress) throws IOException {
        Files.createDirectories(packages(c).toPath());
        // Imports are serialized. Remove incomplete copies left by a killed importer.
        File[] abandoned = packages(c).listFiles((directory, name) -> name.startsWith("import-") && name.endsWith(".zip"));
        if (abandoned != null) for (File file : abandoned) Files.deleteIfExists(file.toPath());
        File temporary = File.createTempFile("import-", ".zip", packages(c));
        try {
            progress.stage(R.string.localization_copying);
            try (InputStream input = c.getContentResolver().openInputStream(uri);
                 FileOutputStream output = new FileOutputStream(temporary)) {
                if (input == null) throw new IOException("Cannot open the selected ZIP");
                byte[] buffer = new byte[65536];
                long total = 0;
                for (int count; (count = input.read(buffer)) != -1;) {
                    total += count;
                    if (total > MAX_ZIP) throw new IOException("ZIP exceeds the 1 GiB limit");
                    output.write(buffer, 0, count);
                }
                output.getFD().sync();
            }
            progress.stage(R.string.localization_checking);
            JSONObject candidate = LocalizationBridge.inspect(temporary, cache(c));
            // Cache paths are implementation details, not saved package metadata.
            candidate.remove("directory");
            Files.move(temporary.toPath(), archive(c, candidate).toPath(),
                    StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE);
            return candidate;
        } finally { Files.deleteIfExists(temporary.toPath()); }
    }

    static File archive(Context c, JSONObject metadata) throws IOException {
        String digest = metadata.optString("digest", "");
        if (!digest.matches("[0-9a-f]{64}")) throw new IOException("Invalid localization package digest");
        return new File(packages(c), digest + ".zip");
    }
    static String prepare(Context c, Selection selection) throws IOException {
        if (!selection.enabled) return "";
        JSONObject run = LocalizationBridge.prepare(archive(c, selection.pack), cache(c), runs(c));
        String directory = run.optString("directory", "");
        if (directory.isEmpty()) throw new IOException("Localization run directory is missing");
        return directory;
    }
    /** Only called after the previous engine has exited. Keep the newly published run. */
    static void pruneRuns(Context c, String keep) {
        File[] directories = runs(c).listFiles();
        if (directories == null) return;
        for (File directory : directories) {
            if (!directory.getName().startsWith("run-") || directory.getAbsolutePath().equals(keep)) continue;
            try (java.util.stream.Stream<Path> paths = Files.walk(directory.toPath())) {
                paths.sorted(Comparator.reverseOrder()).forEach(path -> {
                    try { Files.deleteIfExists(path); } catch (IOException ignored) { /* Retry on a later launch. */ }
                });
            } catch (IOException ignored) { /* Cache cleanup must not change the selected package. */ }
        }
    }
}
