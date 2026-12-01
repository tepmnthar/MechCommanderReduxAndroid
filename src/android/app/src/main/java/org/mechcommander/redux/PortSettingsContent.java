package org.mechcommander.redux;

import android.app.AlertDialog;
import android.content.Context;
import android.text.method.LinkMovementMethod;
import android.view.LayoutInflater;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;
import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;

final class PortSettingsContent {
    private static TextView text(LinearLayout page, int layout, CharSequence words) {
        TextView row = (TextView) LayoutInflater.from(page.getContext()).inflate(layout, page, false);
        row.setText(words);
        page.addView(row);
        return row;
    }

    private static void title(LinearLayout page, int name) {
        text(page, R.layout.settings_heading, page.getResources().getText(name));
    }

    private static void gesture(LinearLayout page, int heading, CharSequence instructions) {
        text(page, R.layout.settings_subheading, page.getResources().getText(heading));
        text(page, R.layout.settings_copy, instructions);
    }

    private static void illustratedGesture(LinearLayout page, int heading, int instructions, boolean rightClick) {
        text(page, R.layout.settings_subheading, page.getResources().getText(heading));
        page.addView(new GestureDiagram(page.getContext(), rightClick));
        text(page, R.layout.settings_copy, page.getResources().getText(instructions));
    }

    static void tutorial(View view) {
        LinearLayout page = (LinearLayout) view;
        Context c = page.getContext();
        title(page, R.string.tutorial);
        gesture(page, R.string.guide_tap, c.getText(R.string.guide_tap_body));
        int delay = PortSettings.holdDelay(c);
        gesture(page, R.string.guide_drag, delay == 0 ? c.getText(R.string.guide_drag_move) : c.getString(R.string.guide_drag_hold, delay));
        gesture(page, R.string.guide_run, c.getText(R.string.guide_run_body));
        illustratedGesture(page, R.string.guide_right, R.string.guide_right_body, true);
        illustratedGesture(page, R.string.guide_pan, R.string.guide_pan_body, false);
        gesture(page, R.string.overlay_settings, c.getText(R.string.guide_overlay_body));
        gesture(page, R.string.guide_back, c.getText(R.string.guide_back_body));
    }

    static void credits(View view) {
        LinearLayout page = (LinearLayout) view;
        title(page, R.string.credits);
        credit(page, R.string.redux_link, R.string.redux_role, R.raw.redux_notice);
        credit(page, R.string.gold_name, R.string.gold_role, 0);
        credit(page, R.string.sdl_link, R.string.sdl_role, R.raw.sdl_license);
        credit(page, R.string.localization_json_link, R.string.localization_json_role, R.raw.json_license);
        credit(page, R.string.localization_sha_link, R.string.localization_sha_role, R.raw.picosha2_license);
        credit(page, R.string.localization_zip_link, R.string.localization_zip_role, R.raw.miniz_license);
        credit(page, R.string.overlay_bootstrap_name, R.string.overlay_bootstrap_role, R.raw.bootstrap_icons_license);
        credit(page, R.string.overlay_lucide_link, R.string.overlay_lucide_role, R.raw.lucide_notice);
        credit(page, R.string.llvm_link, R.string.llvm_role, R.raw.llvm_license);
        credit(page, R.string.hid_link, R.string.hid_role, R.raw.hidapi_license);
        credit(page, R.string.yuv_link, R.string.yuv_role, R.raw.yuv_license);
        credit(page, R.string.sdl_parts_link, R.string.sdl_parts_role, R.raw.sdl_component_notices);
    }

    private static void credit(LinearLayout page, int name, int role, int notice) {
        Context c = page.getContext();
        TextView link = text(page, R.layout.settings_subheading, c.getText(name));
        link.setMovementMethod(LinkMovementMethod.getInstance());
        text(page, R.layout.settings_copy, c.getText(role));
        if (notice == 0) return;
        Button read = (Button) LayoutInflater.from(c).inflate(R.layout.notice_button, page, false);
        read.setContentDescription(c.getString(R.string.notice_for, c.getText(name)));
        read.setOnClickListener(v -> {
            StringBuilder body = new StringBuilder();
            try (BufferedReader reader = new BufferedReader(new InputStreamReader(
                    c.getResources().openRawResource(notice), StandardCharsets.UTF_8))) {
                String line;
                while ((line = reader.readLine()) != null) body.append(line).append('\n');
            } catch (IOException e) {
                body.setLength(0);
                body.append(c.getText(R.string.notice_error));
            }
            AlertDialog dialog = new AlertDialog.Builder(c).setTitle(c.getString(name)).setMessage(body.toString())
                    .setPositiveButton(R.string.done, null).show();
            TextView legalText = dialog.findViewById(android.R.id.message);
            if (legalText != null) {
                legalText.setTextAppearance(R.style.SettingsCopy);
                android.text.util.Linkify.addLinks(legalText, android.text.util.Linkify.WEB_URLS);
            }
            TextView title = dialog.findViewById(c.getResources().getIdentifier("alertTitle", "id", "android"));
            if (title != null) title.setTextAppearance(R.style.SettingsHeading);
            dialog.getButton(AlertDialog.BUTTON_POSITIVE).setTextAppearance(R.style.SettingsOption);
        });
        page.addView(read);
    }
}
