package org.mechcommander.redux;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import org.json.JSONException;
import org.json.JSONObject;

/** Package preparation is available in the settings process without loading SDL or the engine. */
final class LocalizationBridge {
    static { System.loadLibrary("mcg_localization_jni"); }
    private static native byte[] nativeImport(byte[] zip, byte[] cache) throws IOException;
    private static native byte[] nativePrepare(byte[] zip, byte[] cache, byte[] runs) throws IOException;

    private static byte[] path(File file) { return file.getAbsolutePath().getBytes(StandardCharsets.UTF_8); }
    private static JSONObject result(byte[] bytes) throws IOException {
        if (bytes == null) throw new IOException("Localization preparation returned no result");
        try { return new JSONObject(new String(bytes, StandardCharsets.UTF_8)); }
        catch (JSONException e) { throw new IOException("Invalid localization metadata", e); }
    }
    static JSONObject inspect(File zip, File cache) throws IOException {
        return result(nativeImport(path(zip), path(cache)));
    }
    static JSONObject prepare(File zip, File cache, File runs) throws IOException {
        return result(nativePrepare(path(zip), path(cache), path(runs)));
    }
}
