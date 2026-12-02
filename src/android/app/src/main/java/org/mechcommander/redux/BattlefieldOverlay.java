package org.mechcommander.redux;

import android.content.Context;
import android.graphics.Color;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.drawable.GradientDrawable;
import android.os.Build;
import android.view.DisplayCutout;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowInsets;
import android.widget.FrameLayout;
import org.json.JSONArray;
import org.json.JSONObject;
import java.util.HashMap;
import java.util.Map;
import android.widget.TextView;
import static org.mechcommander.redux.BattlefieldKey.Face;

/** Transparent sibling of the SDL surface. The first finger owns an entire Android event stream. */
final class BattlefieldOverlay extends FrameLayout {
    private final GameActivity game;
    private final TouchSurface surface;
    private final BattlefieldLayout config;
    private Context labelContext;
    private final Map<String, BattlefieldControls.Command> commands = new HashMap<>();
    private final RectF area = new RectF();
    private final int[] location = new int[2], scene = new int[7];
    private final Rect hitBounds = new Rect();
    private String presetName;
    private JSONObject preset, openMenu;
    private boolean collapsed, pointerHeld;
    private TextView notice;
    private final Runnable fadeNotice = () -> {
        if (notice != null) notice.animate().alpha(0).setDuration(320).withEndAction(this::clearNotice).start();
    };
    private float scale, base, hudRight, hudBottom;
    private boolean enabled, active, ownsGesture;
    private int owner = -1;
    private View armed;
    private BattlefieldControls.State state = BattlefieldControls.State.EMPTY;
    private final int gap, pad, radius;

    BattlefieldOverlay(GameActivity game, TouchSurface surface) {
        super(game);
        this.game = game;
        this.surface = surface;
        config = new BattlefieldLayout(game);
        gap = config.style.optInt("gap");
        pad = config.style.optInt("pad");
        radius = config.style.optInt("radius");
        setVisibility(GONE);
        setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
        setLayoutDirection(LAYOUT_DIRECTION_LTR);
    }

    void configure(boolean enabled, String name, float opacity, Context labelContext) {
        if (this.enabled && !enabled) game.battlefieldControls().cancel();
        this.enabled = enabled;
        this.labelContext = labelContext;
        setAlpha(Math.max(.2f, Math.min(1, opacity)));
        if (!name.equals(presetName)) {
            presetName = name;
            preset = config.preset(name);
            openMenu = null;
        }
        rebuild();
        BattlefieldControls.requestSnapshot();
    }

    void foreground(boolean foreground) {
        active = foreground;
        if (!active) openMenu = null;
        else BattlefieldControls.requestSnapshot();
        rebuild();
    }

    void scene(int[] next, BattlefieldControls.State state) {
        boolean geometry = false;
        for (int i = 0; i < 7; i++) if (scene[i] != next[i]) geometry = true;
        System.arraycopy(next, 0, scene, 0, scene.length);
        if (commands.isEmpty() && next[2] > next[0]) {
            for (BattlefieldControls.Command c : game.battlefieldControls().catalog()) commands.put(c.id, c);
        }
        this.state = state;
        if (geometry) rebuild();
        else updateSelection();
    }

    @Override protected void onSizeChanged(int w, int h, int oldW, int oldH) {
        super.onSizeChanged(w, h, oldW, oldH);
        post(this::rebuild);
    }

    @Override public WindowInsets onApplyWindowInsets(WindowInsets insets) {
        post(this::rebuild);
        return super.onApplyWindowInsets(insets);
    }

    private void rebuild() {
        disarm();
        clearNotice();
        removeAllViews();
        if (!active || !enabled || preset == null || scene[2] <= scene[0] || scene[3] <= scene[1]) {
            openMenu = null;
            setVisibility(GONE);
            return;
        }
        setVisibility(VISIBLE);
        if (getWidth() == 0 || getHeight() == 0) return;
        // SDL publishes window coordinates relative to its surface. Intersect them with the visible,
        // cutout-safe part of the overlay before applying short-edge units.
        surface.getLocationOnScreen(location);
        int sx = location[0], sy = location[1];
        getLocationOnScreen(location);
        int dx = sx - location[0], dy = sy - location[1];
        area.set(scene[0] + dx, scene[1] + dy, scene[2] + dx, scene[3] + dy);
        Rect safe = new Rect(0, 0, getWidth(), getHeight());
        if (Build.VERSION.SDK_INT >= 28 && getRootWindowInsets() != null) {
            DisplayCutout cut = getRootWindowInsets().getDisplayCutout();
            if (cut != null) {
                View root = getRootView();
                root.getLocationOnScreen(location);
                int rx = location[0], ry = location[1];
                getLocationOnScreen(location);
                if (!safe.intersect(rx - location[0] + cut.getSafeInsetLeft(), ry - location[1] + cut.getSafeInsetTop(),
                        rx - location[0] + root.getWidth() - cut.getSafeInsetRight(),
                        ry - location[1] + root.getHeight() - cut.getSafeInsetBottom())) return;
            }
        }
        if (!area.intersect(safe.left, safe.top, safe.right, safe.bottom)) return;
        JSONArray rows = preset.optJSONArray("groups"), menus = preset.optJSONArray("menus");
        hudRight = Math.max(area.left, Math.min(area.right, scene[5] + dx));
        hudBottom = scene[6] + dy;
        int gutter = config.style.optInt("gutter");
        float roster = Math.min(area.bottom, scene[4] + dy);
        // Fit the widest open menu to the right of the MFD, even at a 640x480 game resolution.
        float rightWidth = config.drawer.optInt("offset") + config.drawer.optInt("w");
        float minBottom = Float.MAX_VALUE;
        for (int i = 0; i < rows.length(); i++) {
            JSONObject row = rows.optJSONObject(i);
            minBottom = Math.min(minBottom, row.optInt("fromBottom"));
            if ("right".equals(row.optString("edge")))
                rightWidth = Math.max(rightWidth, rowWidth(row, menus.length()) + row.optInt("offset"));
        }
        scale = Math.min(Math.min(area.width(), area.height()) / config.reference,
                (area.right - hudRight) / (rightWidth + gutter));
        int maxDrawerHeight = 0;
        for (int i = 0; i < menus.length(); i++)
            maxDrawerHeight = Math.max(maxDrawerHeight, drawerHeight(menus.optJSONObject(i)));
        if (maxDrawerHeight > 0) {
            float tallest = config.drawer.optInt("fromBottom") + maxDrawerHeight + gutter;
            scale = Math.min(scale, (roster - area.top) / (tallest - minBottom + gutter));
        }
        if (scale <= 0) return;
        base = Math.min(area.bottom, roster + (minBottom - gutter) * scale);
        for (int i = 0; i < rows.length(); i++) {
            JSONObject row = rows.optJSONObject(i);
            if (!collapsed || row.optBoolean("persistent")) addRow(row, menus);
        }
        if (openMenu != null) addDrawer();
        updateSelection();
    }

    private int rowWidth(JSONObject row, int count) {
        return row.has("cell") ? count * row.optInt("cell") + (count - 1) * gap : row.optInt("w");
    }

    private static int gridRows(JSONObject page) {
        int cols = page.optInt("columns");
        return (page.optJSONArray("commands").length() + cols - 1) / cols;
    }

    private int drawerHeight(JSONObject menu) {
        JSONArray sections = menu.optJSONArray("pages");
        int gap = config.drawer.optInt("gap"), h = 2 * pad + config.style.optInt("drawerHeader") + this.gap;
        for (int i = 0; i < sections.length(); i++) {
            if (sections.length() > 1) h += config.drawer.optInt("sectionHeight");
            h += gridRows(sections.optJSONObject(i)) * (config.drawer.optInt("rowHeight") + gap);
        }
        return h - gap;
    }

    private BattlefieldKey key(String label, int image, Face face, int size, int height) {
        return new BattlefieldKey(labelContext, config, scale, label, image, face, size, height);
    }

    private BattlefieldKey text(int label, Face face) { return key(labelContext.getString(label), 0, face, 0, 0); }

    private void addRow(JSONObject row, JSONArray menus) {
        String kind = row.optString("kind");
        float w = rowWidth(row, menus.length()), h = row.optInt("h");
        boolean left = "left".equals(row.optString("edge"));
        float x = left ? area.left + row.optInt("offset") * scale : area.right - (row.optInt("offset") + w) * scale;
        float y = base - (row.optInt("fromBottom") + h) * scale;
        if (left && y < hudBottom && x < hudRight) x = hudRight + gap * scale;
        JSONArray ids = row.optJSONArray("commands");
        if ("numbers".equals(kind)) {
            float label = row.optInt("labelWidth"), cell = (w - label - (ids.length() - 1) * gap) / ids.length();
            put(text(config.label(row), Face.CAPTION), x, y, label - gap, h);
            for (int i = 0; i < ids.length(); i++) {
                BattlefieldKey key = command(ids.optString(i), Face.NUMBER, Integer.toString(i + 1), row.optBoolean("leaderHint"));
                put(key, x + (label + i * (cell + gap)) * scale, y, cell, h);
            }
        } else if ("menus".equals(kind)) {
            for (int i = 0; i < menus.length(); i++) {
                JSONObject menu = menus.optJSONObject(i);
                BattlefieldKey key = text(config.label(menu), Face.BUTTON);
                JSONArray sections = menu.optJSONArray("pages");
                for (int j = 0; j < sections.length(); j++) {
                    JSONArray linked = sections.optJSONObject(j).optJSONArray("commands");
                    for (int n = 0; n < linked.length(); n++) key.members.add(linked.optString(n));
                }
                key.open = menu == openMenu;
                key.action(() -> { openMenu = openMenu == menu ? null : menu; rebuild(); });
                int cell = row.optInt("cell");
                put(key, x + i * (cell + gap) * scale, y, cell, h);
            }
        } else {
            float cell = (w - (ids.length() - 1) * gap) / ids.length();
            Face face = "symbol".equals(row.optString("shape")) ? Face.SYMBOL : Face.BUTTON;
            for (int i = 0; i < ids.length(); i++) {
                String id = ids.optString(i);
                if (collapsed && id.equals("overlay_hide")) id = "overlay_show";
                put(command(id, face, null, false), x + i * (cell + gap) * scale, y, cell, h);
            }
        }
    }

    private BattlefieldKey command(String id, Face face, String label, boolean leaderHint) {
        if (id.equals("overlay_pointer")) face = Face.HAND;
        JSONObject spec = config.buttons.optJSONObject(id);
        int size = spec.optInt("iconSize", config.style.optInt("icon"));
        if (label == null) label = labelContext.getString(config.label(spec, face == Face.ITEM ? "drawerLabel" : "label"));
        int icon = face == Face.ITEM || face == Face.NUMBER ? 0 : config.icon(spec);
        BattlefieldKey key = key(label, icon, face, size, spec.optInt("iconHeight", size));
        if (face == Face.HAND) {
            key.setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_YES);
        } else if (id.equals("overlay_hide") || id.equals("overlay_show")) {
            key.action(() -> {
                if (!collapsed) game.battlefieldControls().cancel();
                collapsed = !collapsed;
                if (!collapsed) BattlefieldControls.requestSnapshot();
                openMenu = null;
                rebuild();
            });
        } else {
            BattlefieldControls.Command cmd = commands.get(id);
            key.setContentDescription(labelContext.getText(cmd.label));
            key.members.add(id);
            key.action(() -> {
                game.battlefieldControls().trigger(cmd);
                if (openMenu != null) { openMenu = null; rebuild(); }
                if (leaderHint) showLeaderHint();
            });
        }
        return key;
    }

    private void addDrawer() {
        JSONObject drawer = config.drawer;
        JSONArray sections = openMenu.optJSONArray("pages");
        int w = drawer.optInt("w"), h = drawerHeight(openMenu), header = config.style.optInt("drawerHeader");
        float x = area.right - (drawer.optInt("offset") + w) * scale;
        float y = base - (drawer.optInt("fromBottom") + h) * scale;
        backdrop(x, y, w, h, true);
        int closeSize = config.style.optInt("drawerClose");
        float innerX = x + pad * scale, innerY = y + pad * scale;
        put(text(config.label(openMenu), Face.TITLE), innerX, innerY, w - 2 * pad - closeSize, header);
        BattlefieldKey close = key("", R.drawable.hud_close, Face.BUTTON, 16, 16);
        close.setContentDescription(labelContext.getText(R.string.overlay_close));
        close.action(() -> { openMenu = null; rebuild(); });
        put(close, x + (w - pad - closeSize) * scale, innerY, closeSize, closeSize);
        int cellH = drawer.optInt("rowHeight"), gap = drawer.optInt("gap");
        float top = pad + header + this.gap;
        for (int j = 0; j < sections.length(); j++) {
            JSONObject section = sections.optJSONObject(j);
            if (sections.length() > 1) {
                put(text(config.label(section), Face.SECTION), innerX, y + top * scale, w - 2 * pad, drawer.optInt("sectionHeight"));
                top += drawer.optInt("sectionHeight");
            }
            JSONArray ids = section.optJSONArray("commands");
            int cols = section.optInt("columns");
            float cellW = (w - 2f * pad - (cols - 1) * gap) / cols;
            for (int i = 0; i < ids.length(); i++) put(command(ids.optString(i), Face.ITEM, null, false),
                    innerX + (i % cols) * (cellW + gap) * scale,
                    y + (top + (i / cols) * (cellH + gap)) * scale, cellW, cellH);
            top += gridRows(section) * (cellH + gap);
        }
    }

    private void clearNotice() {
        removeCallbacks(fadeNotice);
        if (notice == null) return;
        notice.animate().cancel();
        removeView(notice);
        notice = null;
    }

    private void showLeaderHint() {
        removeCallbacks(fadeNotice);
        if (notice == null) {
            notice = new TextView(labelContext);
            notice.setText(R.string.overlay_choose_leader);
            notice.setAccessibilityLiveRegion(ACCESSIBILITY_LIVE_REGION_POLITE);
            notice.setTextColor(Color.WHITE);
            notice.setGravity(Gravity.CENTER);
            notice.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, 17 * scale);
            GradientDrawable bg = new GradientDrawable();
            bg.setCornerRadius(21 * scale);
            bg.setColor(0xeb14241e);
            notice.setBackground(bg);
            put(notice, area.centerX() - 196 * scale, area.top + 64 * scale, 392, 42);
        }
        notice.animate().cancel();
        notice.setAlpha(1);
        postDelayed(fadeNotice, 1400);
    }

    private void backdrop(float x, float y, float width, float height, boolean drawer) {
        View back = new View(getContext());
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(drawer ? config.drawerFill : config.fill);
        bg.setStroke(Math.max(1, Math.round(scale)), config.stroke);
        bg.setCornerRadius(radius * scale);
        back.setBackground(bg);
        back.setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
        put(back, x, y, width, height);
    }

    private void put(View v, float x, float y, float w, float h) {
        int l = Math.round(x), t = Math.round(y);
        LayoutParams p = new LayoutParams(Math.round(x + w * scale) - l, Math.round(y + h * scale) - t,
                Gravity.TOP | Gravity.LEFT);
        p.leftMargin = l; p.topMargin = t;
        addView(v, p);
    }

    private void updateSelection() {
        for (int i = 0; i < getChildCount(); i++) {
            View child = getChildAt(i);
            if (child instanceof BattlefieldKey) {
                BattlefieldKey key = (BattlefieldKey)child;
                boolean selected = key.open;
                for (String id : key.members) selected |= state.selected.contains(id);
                if (key.isSelected() != selected) key.setSelected(selected);
            }
        }
    }

    void disarm() {
        if (pointerHeld) { surface.endPointer(); pointerHeld = false; }
        if (armed != null) armed.setPressed(false);
        armed = null;
        owner = -1;
    }

    private View hit(float x, float y) {
        for (int i = getChildCount() - 1; i >= 0; i--) {
            View child = getChildAt(i);
            if (child == notice) continue;
            child.getHitRect(hitBounds);
            if (hitBounds.contains((int)Math.floor(x), (int)Math.floor(y))) return child;
        }
        return null;
    }

    // Activity dispatch calls this before ViewGroup can split pointers across the SDL surface and overlay.
    boolean route(MotionEvent event) {
        int action = event.getActionMasked();
        if (action == MotionEvent.ACTION_DOWN) {
            disarm();
            ownsGesture = false;
        }
        if (action == MotionEvent.ACTION_CANCEL && ownsGesture) {
            disarm();
            ownsGesture = false;
            surface.cancelGesture();
            return true;
        }
        if (event.getToolType(0) != MotionEvent.TOOL_TYPE_FINGER ||
                (!ownsGesture && (action != MotionEvent.ACTION_DOWN || !isShown() || !hasWindowFocus()))) return false;
        getLocationOnScreen(location);
        float dx = event.getRawX() - event.getX() - location[0], dy = event.getRawY() - event.getY() - location[1];
        if (action == MotionEvent.ACTION_DOWN) {
            armed = hit(event.getX() + dx, event.getY() + dy);
            ownsGesture = armed != null || openMenu != null;
            if (!ownsGesture) return false;
            surface.clearTapHistory();
            owner = event.getPointerId(0);
            if (armed instanceof BattlefieldKey && ((BattlefieldKey)armed).face == Face.HAND && surface.acceptOverlayInput()) {
                pointerHeld = true;
                pointer(true, event.getX() + dx, event.getY() + dy);
            }
        }
        if (!ownsGesture) return false;
        if (action == MotionEvent.ACTION_POINTER_DOWN && openMenu != null) {
            openMenu = null;
            rebuild(); // Drain both fingers, including the eventual one-finger UP.
            return true;
        }
        int idx = event.findPointerIndex(owner);
        if (idx >= 0) {
            float x = event.getX(idx) + dx, y = event.getY(idx) + dy;
            boolean inside = armed != null && armed == hit(x, y);
            if (armed != null && (armed.isClickable() || pointerHeld)) armed.setPressed(inside || pointerHeld);
            if (pointerHeld && action == MotionEvent.ACTION_MOVE) pointer(false, x, y);
            if ((action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP) && idx == event.getActionIndex()) {
                View released = armed;
                disarm();
                if (inside && released.isClickable()) released.performClick();
                else if (released == null && openMenu != null) { openMenu = null; rebuild(); }
            }
        }
        if (action == MotionEvent.ACTION_UP) { disarm(); ownsGesture = false; }
        return true;
    }

    private void pointer(boolean begin, float x, float y) {
        float offset = config.style.optInt("pointerOffset") * scale;
        getLocationOnScreen(location);
        x += location[0]; y += location[1];
        surface.getLocationOnScreen(location);
        surface.pointerPosition(begin, x - location[0] - offset, y - location[1] - offset);
    }

    // Mouse, stylus and a second finger joining a game-owned gesture always pass through to SDL.
    @Override public boolean dispatchTouchEvent(MotionEvent event) { return false; }
    @Override public boolean dispatchGenericMotionEvent(MotionEvent event) { return false; }

}
