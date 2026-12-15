package org.mechcommander.redux;

import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.net.Uri;
import android.view.View;
import android.widget.Switch;
import android.widget.TextView;
import android.widget.Toast;
import java.io.IOException;

/** UI reads persisted draft/active selections; importing never applies one. */
final class LocalizationPage {
    static final int PICK_ZIP = 3;
    private final PortSettingsActivity activity;
    private View page;
    private boolean updating;
    private final Runnable observer = this::refresh;
    LocalizationPage(PortSettingsActivity activity) { this.activity = activity; }
    void resume() { LocalizationImport.observe(observer); }
    void pause() { LocalizationImport.forget(observer); }
    void bind(View view) {
        page = view;
        page.findViewById(R.id.localization_example).setOnClickListener(v -> openExample());
        page.findViewById(R.id.localization_import).setOnClickListener(v -> {
            Intent pick = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                    .setType("application/zip").putExtra(Intent.EXTRA_MIME_TYPES,
                            new String[]{"application/zip", "application/x-zip-compressed", "application/octet-stream"});
            activity.startActivityForResult(pick, PICK_ZIP);
        });
        ((Switch) page.findViewById(R.id.localization_enabled)).setOnCheckedChangeListener((button, enabled) -> {
            if (updating) return;
            try {
                LocalizationStore.Selection draft = LocalizationStore.draft(activity);
                LocalizationStore.saveDraft(activity, new LocalizationStore.Selection(draft.pack, enabled));
                LocalizationImport.error = null;
            } catch (IOException e) { LocalizationImport.error = e; }
            refresh();
        });
        page.findViewById(R.id.localization_apply).setOnClickListener(v -> {
            AlertDialog confirm = new AlertDialog.Builder(activity, R.style.PortDialog)
                    .setTitle(R.string.localization_restart_title).setMessage(R.string.localization_restart_confirm)
                    .setNegativeButton(R.string.localization_cancel, null)
                    .setPositiveButton(R.string.localization_restart, (dialog, which) -> PrepareActivity.startFromSettings(activity, true)).show();
            TextView message = confirm.findViewById(android.R.id.message);
            if (message != null) message.setTextAppearance(R.style.SettingsCopy);
            int titleId = activity.getResources().getIdentifier("alertTitle", "id", "android");
            TextView title = confirm.findViewById(titleId);
            if (title != null) title.setTextAppearance(R.style.SettingsHeading);
            confirm.getButton(AlertDialog.BUTTON_NEGATIVE).setTextAppearance(R.style.SettingsOption);
            confirm.getButton(AlertDialog.BUTTON_POSITIVE).setTextAppearance(R.style.SettingsOption);
            confirm.getButton(AlertDialog.BUTTON_NEGATIVE).setAllCaps(false);
            confirm.getButton(AlertDialog.BUTTON_POSITIVE).setAllCaps(false);
        });
        refresh();
    }
    private void openExample() {
        Uri url = Uri.parse("https://github.com/tepmnthar/MCG-Darkest-Hours-zh-CN");
        Intent open = new Intent(Intent.ACTION_VIEW, url);
        // Resolve a generic HTTPS browser so a GitHub app link cannot take over.
        open.setSelector(new Intent(Intent.ACTION_VIEW, Uri.parse("https://"))
                .addCategory(Intent.CATEGORY_BROWSABLE));
        try {
            activity.startActivity(open);
        } catch (ActivityNotFoundException e) {
            Toast.makeText(activity, R.string.localization_no_browser, Toast.LENGTH_SHORT).show();
        }
    }

    void refresh() {
        if (page == null || activity.isDestroyed()) return;
        updating = true;
        try {
            LocalizationStore.Selection draft = LocalizationStore.draft(activity), active = LocalizationStore.active(activity);
            boolean hasPackage = draft.pack != null, pending = !draft.identity().equals(active.identity());
            ((TextView) page.findViewById(R.id.localization_package)).setText(hasPackage ?
                    draft.pack.optString("title") : activity.getString(R.string.localization_none));
            TextView language = page.findViewById(R.id.localization_language);
            language.setVisibility(hasPackage ? View.VISIBLE : View.GONE);
            if (hasPackage) language.setText(activity.getString(R.string.localization_language, draft.pack.optString("locale")));
            Switch enabled = page.findViewById(R.id.localization_enabled);
            enabled.setChecked(draft.enabled); enabled.setEnabled(hasPackage && !LocalizationImport.busy);
            page.findViewById(R.id.localization_import).setEnabled(!LocalizationImport.busy);
            page.findViewById(R.id.localization_apply).setEnabled(pending && !LocalizationImport.busy);
            page.findViewById(R.id.localization_progress).setVisibility(LocalizationImport.busy ? View.VISIBLE : View.GONE);
            TextView status = page.findViewById(R.id.localization_status);
            status.setTextAppearance(R.style.SettingsCopy);
            if (LocalizationImport.busy) status.setText(LocalizationImport.stage);
            else if (LocalizationImport.error != null) {
                status.setText(activity.getString(R.string.localization_import_failed, UiFailure.describe(activity, LocalizationImport.error)));
                status.setTextColor(0xffffb4a9);
            } else status.setText(!hasPackage ? R.string.localization_import_hint : pending ?
                    (draft.enabled ? R.string.localization_ready : R.string.localization_ready_disable) :
                    (draft.enabled ? R.string.localization_active : R.string.localization_disabled));
        } catch (IOException e) {
            ((TextView) page.findViewById(R.id.localization_status)).setText(UiFailure.describe(activity, e));
        } finally { updating = false; }
    }
    void result(int result, Intent data) {
        if (result == android.app.Activity.RESULT_OK && data != null && data.getData() != null)
            LocalizationImport.start(activity, data.getData());
    }
}
