package org.mechcommander.redux;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;

/** The main process owns preferences. The SDL process gets a fresh snapshot whenever it resumes. */
public final class GameSettingsProvider extends ContentProvider {
    static PortSettingsSnapshot read(Context context) {
        Uri uri = Uri.parse("content://" + context.getPackageName() + ".gameSettings");
        return PortSettingsSnapshot.fromBundle(context.getContentResolver().call(uri, "settings", null, null));
    }

    @Override public boolean onCreate() { return true; }

    @Override public Bundle call(String method, String arg, Bundle extras) {
        if ("claimLaunch".equals(method)) return GameLauncher.claim(getContext(), arg);
        if (!"settings".equals(method)) throw new IllegalArgumentException(method);
        return PortSettingsSnapshot.read(getContext()).toBundle();
    }

    @Override public String getType(Uri uri) { return null; }
    @Override public Cursor query(Uri uri, String[] p, String s, String[] a, String order) { throw new UnsupportedOperationException(); }
    @Override public Uri insert(Uri uri, ContentValues v) { throw new UnsupportedOperationException(); }
    @Override public int delete(Uri uri, String s, String[] a) { throw new UnsupportedOperationException(); }
    @Override public int update(Uri uri, ContentValues v, String s, String[] a) { throw new UnsupportedOperationException(); }
}
