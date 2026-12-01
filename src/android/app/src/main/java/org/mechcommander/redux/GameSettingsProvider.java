package org.mechcommander.redux;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;

/** The main process owns preferences. The SDL process gets a fresh snapshot whenever it resumes. */
public final class GameSettingsProvider extends ContentProvider {
    static Bundle read(Context context) {
        Uri uri = Uri.parse("content://" + context.getPackageName() + ".gameSettings");
        return context.getContentResolver().call(uri, "settings", null, null);
    }

    @Override public boolean onCreate() { return true; }

    @Override public Bundle call(String method, String arg, Bundle extras) {
        if (!"settings".equals(method)) throw new IllegalArgumentException(method);
        Context context = getContext();
        Bundle result = new Bundle();
        result.putString(PrepareActivity.ROOT, PortSettings.preferences(context).getString(PrepareActivity.ROOT, ""));
        result.putBoolean(PortSettings.TOUCH_ENABLED, PortSettings.preferences(context).getBoolean(PortSettings.TOUCH_ENABLED, true));
        result.putBoolean(PortSettings.SHOW_BATTLEFIELD_BUTTONS,
                PortSettings.preferences(context).getBoolean(PortSettings.SHOW_BATTLEFIELD_BUTTONS, true));
        result.putString(PortSettings.BUTTON_LAYOUT, PortSettings.preferences(context)
                .getString(PortSettings.BUTTON_LAYOUT, PortSettings.DEFAULT_LAYOUT));
        result.putInt(PortSettings.OPACITY, PortSettings.preferences(context).getInt(PortSettings.OPACITY, 100));
        result.putInt("doubleTapInterval", PortSettings.doubleTapInterval(context));
        result.putInt("holdDelay", PortSettings.holdDelay(context));
        result.putBoolean(PortSettings.SHOW_FPS, PortSettings.preferences(context).getBoolean(PortSettings.SHOW_FPS, false));
        return result;
    }

    @Override public String getType(Uri uri) { return null; }
    @Override public Cursor query(Uri uri, String[] p, String s, String[] a, String order) { throw new UnsupportedOperationException(); }
    @Override public Uri insert(Uri uri, ContentValues v) { throw new UnsupportedOperationException(); }
    @Override public int delete(Uri uri, String s, String[] a) { throw new UnsupportedOperationException(); }
    @Override public int update(Uri uri, ContentValues v, String s, String[] a) { throw new UnsupportedOperationException(); }
}
