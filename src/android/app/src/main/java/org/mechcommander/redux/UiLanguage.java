package org.mechcommander.redux;

import android.content.Context;
import android.content.res.Configuration;
import java.util.Locale;

/** The language of Android controls. Game-content localization has its own selection. */
final class UiLanguage {
    static final String ENGLISH = "en";
    static final String CHINESE = "zh-Hans";
    static final String PREFERENCE = "ui.language";

    static String selected(Context context) {
        String language = PortSettings.preferences(context).getString(PREFERENCE, ENGLISH);
        return CHINESE.equals(language) ? CHINESE : ENGLISH;
    }

    static Context context(Context base, String language) {
        Configuration override = new Configuration();
        override.setLocale(CHINESE.equals(language) ? Locale.forLanguageTag(CHINESE) : Locale.ENGLISH);
        return base.createConfigurationContext(override);
    }
}
