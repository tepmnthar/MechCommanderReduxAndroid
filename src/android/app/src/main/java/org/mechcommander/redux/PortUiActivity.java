package org.mechcommander.redux;

import android.app.Activity;
import android.content.Context;

/** Localizes the standalone port screens without changing the engine's configuration. */
abstract class PortUiActivity extends Activity {
    private String language;

    @Override protected void attachBaseContext(Context base) {
        language = UiLanguage.selected(base);
        super.attachBaseContext(UiLanguage.context(base, language));
    }

    @Override protected void onRestart() {
        super.onRestart();
        if (!language.equals(UiLanguage.selected(this))) recreate();
    }
}
