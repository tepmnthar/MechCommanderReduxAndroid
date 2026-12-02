package org.mechcommander.redux;

import android.Manifest;
import android.app.Dialog;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.Settings;
import android.view.View;
import android.widget.TextView;
import android.widget.RadioGroup;

/** All settings entry points run here, even if the native engine is unresponsive. */
public final class PortSettingsActivity extends PortUiActivity {
    private static final int PICK_FOLDER = 1;
    private Dialog settings;
    private View filesPage;
    private boolean launching;
    private LocalizationPage localization;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        localization = new LocalizationPage(this);
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN |
                View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
        int section = getIntent().getBooleanExtra("gameFiles", false) ? R.string.game_files : R.string.overlay_gestures;
        if (getIntent().getBooleanExtra("localization", false)) section = R.string.localization;
        if (state != null) section = state.getInt("section", section);
        settings = PortSettings.show(this, section);
        settings.setOnDismissListener(d -> finish());
        if (state != null) {
            View rail = settings.findViewById(R.id.section_rail);
            rail.post(() -> rail.scrollTo(0, state.getInt("railScroll")));
        }
    }

    @Override protected void onSaveInstanceState(Bundle state) {
        super.onSaveInstanceState(state);
        state.putInt("railScroll", settings.findViewById(R.id.section_rail).getScrollY());
        android.widget.LinearLayout sections = settings.findViewById(R.id.sections);
        for (int i = 0; i < sections.getChildCount(); i++) {
            View link = sections.getChildAt(i);
            if (link.isSelected()) state.putInt("section", link.getId());
        }
    }

    void bindGameFiles(View page) {
        filesPage = page;
        page.findViewById(R.id.storage_access).setOnClickListener(v -> requestStorageAccess());
        page.findViewById(R.id.choose_folder).setOnClickListener(v ->
                startActivityForResult(new Intent(this, FolderPickerActivity.class), PICK_FOLDER));
        page.findViewById(R.id.start_game).setOnClickListener(v -> {
            if (launching) return;
            launching = true;
            v.setEnabled(false);
            PrepareActivity.startFromSettings(this);
        });
        refreshFiles();
    }

    void bindLocalization(View page) { localization.bind(page); }

    void bindLanguage(View page) {
        RadioGroup choices = page.findViewById(R.id.ui_languages);
        choices.check(UiLanguage.CHINESE.equals(UiLanguage.selected(this))
                ? R.id.ui_chinese : R.id.ui_english);
        choices.setOnCheckedChangeListener((group, id) -> {
            String next = id == R.id.ui_chinese ? UiLanguage.CHINESE : UiLanguage.ENGLISH;
            if (next.equals(UiLanguage.selected(this))) return;
            PortSettings.preferences(this).edit().putString(UiLanguage.PREFERENCE, next).apply();
            recreate();
        });
    }

    private boolean hasStorageAccess() {
        if (Build.VERSION.SDK_INT >= 30) return Environment.isExternalStorageManager();
        return checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED;
    }

    private void requestStorageAccess() {
        if (Build.VERSION.SDK_INT >= 30) {
            try {
                startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                        Uri.parse("package:" + getPackageName())));
            } catch (ActivityNotFoundException e) {
                startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
            }
        } else {
            requestPermissions(new String[]{Manifest.permission.READ_EXTERNAL_STORAGE,
                    Manifest.permission.WRITE_EXTERNAL_STORAGE}, 2);
        }
    }

    private void refreshFiles() {
        if (filesPage == null) return;
        String root = PortSettings.preferences(this).getString(PortSettings.GAME_ROOT, "");
        TextView current = filesPage.findViewById(R.id.current_folder);
        current.setText(root);
        current.setVisibility(root.isEmpty() ? View.GONE : View.VISIBLE);
        filesPage.findViewById(R.id.storage_access).setVisibility(hasStorageAccess() ? View.GONE : View.VISIBLE);
        filesPage.findViewById(R.id.start_game).setEnabled(!root.isEmpty() && !launching);
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request == LocalizationPage.PICK_ZIP) localization.result(result, data);
        if (request == PICK_FOLDER && result == RESULT_OK && data != null) {
            PortSettings.preferences(this).edit().putString(PortSettings.GAME_ROOT, data.getStringExtra("folder")).apply();
            refreshFiles();
        }
    }

    @Override protected void onResume() { super.onResume(); refreshFiles(); localization.resume(); }
    @Override protected void onPause() { localization.pause(); super.onPause(); }

    @Override protected void onDestroy() {
        settings.setOnDismissListener(null);
        settings.dismiss();
        super.onDestroy();
    }

    @Override public void onRequestPermissionsResult(int request, String[] names, int[] grants) {
        super.onRequestPermissionsResult(request, names, grants);
        refreshFiles();
    }
}
