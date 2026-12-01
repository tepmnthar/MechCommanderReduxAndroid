package org.mechcommander.redux;

import android.content.Context;
import android.graphics.Color;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;
import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.LinkedHashMap;
import java.util.Map;

/** The serialized layout never contains Android resource numbers, keyboard bindings or screen pixels. */
final class BattlefieldLayout {
    final JSONObject style, drawer, buttons;
    final int reference, fill, stroke, highlight, drawerFill;
    private final JSONObject definition;
    private final Context context;

    BattlefieldLayout(Context context) {
        this.context = context;
        try (BufferedReader in = new BufferedReader(new InputStreamReader(
                context.getResources().openRawResource(R.raw.battlefield_layouts), StandardCharsets.UTF_8))) {
            StringBuilder json = new StringBuilder();
            for (String line; (line = in.readLine()) != null;) json.append(line);
            definition = new JSONObject(json.toString());
            reference = definition.getInt("referenceShortEdge");
            style = definition.getJSONObject("style");
            drawer = definition.getJSONObject("drawer");
            buttons = definition.getJSONObject("buttons");
            fill = color("fill");
            stroke = color("stroke");
            highlight = color("highlight");
            drawerFill = color("drawerFill");
        } catch (IOException | JSONException ex) {
            throw new IllegalStateException("Invalid battlefield layout", ex);
        }
    }

    // A self-contained preset can also be serialized by a future export action.
    JSONObject preset(String name) {
        try {
            JSONObject presets = definition.getJSONObject("presets");
            JSONObject selection = presets.getJSONObject(presets.has(name) ? name : PortSettings.DEFAULT_LAYOUT);
            JSONArray rows = new JSONArray(), menus = new JSONArray();
            Map<String, JSONObject> used = new LinkedHashMap<>();
            JSONArray groupNames = selection.getJSONArray("groups");
            for (int i = 0; i < groupNames.length(); i++) {
                JSONObject row = definition.getJSONObject("groups").getJSONObject(groupNames.getString(i));
                rows.put(row);
                collect(used, row.optJSONArray("commands"));
            }
            if (used.containsKey("overlay_hide")) used.put("overlay_show", buttons.getJSONObject("overlay_show"));
            JSONArray choices = selection.getJSONArray("menus");
            for (int i = 0; i < choices.length(); i++) {
                JSONObject choice = choices.getJSONObject(i);
                String id = choice.getString("id");
                JSONObject menu = definition.getJSONObject("menus").getJSONObject(id);
                JSONArray pages = new JSONArray(), all = menu.getJSONArray("pages"), ids = choice.getJSONArray("pages");
                for (int j = 0; j < ids.length(); j++) {
                    for (int k = 0; k < all.length(); k++) {
                        JSONObject page = all.getJSONObject(k);
                        if (ids.getString(j).equals(page.getString("id"))) {
                            pages.put(page);
                            collect(used, page.getJSONArray("commands"));
                            break;
                        }
                    }
                }
                menus.put(new JSONObject().put("id", id).put("label", menu.getString("label"))
                        .put("pages", pages));
            }
            return new JSONObject().put("version", definition.getInt("version")).put("referenceShortEdge", reference)
                    .put("style", style).put("drawer", drawer).put("groups", rows).put("menus", menus)
                    .put("buttons", new JSONObject(used));
        } catch (JSONException ex) {
            throw new IllegalStateException("Invalid battlefield preset " + name, ex);
        }
    }

    private void collect(Map<String, JSONObject> used, JSONArray ids) throws JSONException {
        if (ids == null) return;
        for (int i = 0; i < ids.length(); i++) {
            String id = ids.getString(i);
            used.put(id, buttons.getJSONObject(id));
        }
    }

    private int color(String name) throws JSONException { return Color.parseColor(style.getString(name)); }

    String label(JSONObject spec) {
        return label(spec, "label");
    }

    String label(JSONObject spec, String key) {
        return context.getString(resource(spec.optString(key, spec.optString("label")), "string"));
    }

    int icon(JSONObject spec) {
        return spec.has("icon") ? resource(spec.optString("icon"), "drawable") : 0;
    }

    private int resource(String name, String type) {
        int id = context.getResources().getIdentifier(name, type, context.getPackageName());
        if (id == 0) throw new IllegalStateException("Missing overlay " + type + " " + name);
        return id;
    }
}
