package org.mechcommander.redux;

import android.content.Context;
import android.net.Uri;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import org.json.JSONException;
import org.json.JSONObject;

/** Main-process package storage. Import and prepare must be called on a worker thread. */
final class LocalizationStore {
    static final String ACTIVE = "localization.active";
    static final String RUN_DIRECTORY = "localization.runDirectory";
    private static final long MAX_ZIP = 1024L * 1024 * 1024;

    static File packages(Context c) { return new File(c.getFilesDir(), "localization/packages"); }
    static File cache(Context c) { return new File(c.getCacheDir(), "localization/packages"); }
    static File runs(Context c) { return new File(c.getCacheDir(), "localization/runs"); }

    static JSONObject selected(Context c) throws IOException {
        String json = PortSettings.preferences(c).getString(ACTIVE, "");
        if (json.isEmpty()) return null;
        try { return new JSONObject(json); }
        catch (JSONException e) { throw new IOException("Saved localization selection is invalid", e); }
    }

    static JSONObject importZip(Context c, Uri uri) throws IOException {
        Files.createDirectories(packages(c).toPath());
        File temporary = File.createTempFile("import-", ".zip", packages(c));
        try {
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
            JSONObject candidate = LocalizationBridge.inspect(temporary, cache(c));
            File destination = archive(c, candidate);
            Files.move(temporary.toPath(), destination.toPath(), StandardCopyOption.REPLACE_EXISTING);
            return candidate; // Deliberately does not apply the selection or touch a live run.
        } finally {
            Files.deleteIfExists(temporary.toPath());
        }
    }

    static File archive(Context c, JSONObject metadata) throws IOException {
        String digest = metadata.optString("digest", "");
        if (!digest.matches("[0-9a-f]{64}")) throw new IOException("Invalid localization package digest");
        return new File(packages(c), digest + ".zip");
    }

    static String prepare(Context c, JSONObject selection) throws IOException {
        if (selection == null) return "";
        JSONObject run = LocalizationBridge.prepare(archive(c, selection), cache(c), runs(c));
        String directory = run.optString("directory", "");
        if (directory.isEmpty()) throw new IOException("Localization run directory is missing");
        return directory;
    }

    static void apply(Context c, JSONObject selection) throws IOException {
        if (!PortSettings.preferences(c).edit().putString(ACTIVE, selection == null ? "" : selection.toString()).commit())
            throw new IOException("Cannot save localization selection");
    }
}
