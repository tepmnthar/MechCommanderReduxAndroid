package org.mechcommander.redux;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.view.View;
import java.util.HashSet;
import java.util.Set;

final class BattlefieldKey extends View {
    enum Face { BUTTON, SYMBOL, HAND, NUMBER, CAPTION, ITEM, TITLE, SECTION }
    final Face face;
    final Set<String> members = new HashSet<>();
    boolean open;
    private final BattlefieldLayout config;
    private final String label;
    private final Drawable icon;
    private final float scale, iconWidth, iconHeight;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF rect = new RectF();

    BattlefieldKey(Context context, BattlefieldLayout config, float scale, String label, int image,
                   Face face, int iconWidth, int iconHeight) {
        super(context);
        this.config = config;
        this.scale = scale;
        this.label = label;
        this.face = face;
        this.iconWidth = iconWidth * scale;
        this.iconHeight = iconHeight * scale;
        icon = image == 0 ? null : context.getDrawable(image).mutate();
        setContentDescription(label);
        setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
        setSoundEffectsEnabled(false);
        paint.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL));
        paint.setTextLocales(context.getResources().getConfiguration().getLocales());
    }

    void action(Runnable run) {
        setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_YES);
        setOnClickListener(v -> run.run());
        setFocusable(false);
    }

    @Override public CharSequence getAccessibilityClassName() {
        return isClickable() ? "android.widget.Button" : super.getAccessibilityClassName();
    }

    @Override protected void drawableStateChanged() { super.drawableStateChanged(); invalidate(); }

    @Override protected void onDraw(Canvas canvas) {
        float w = getWidth(), h = getHeight();
        boolean plain = face == Face.TITLE || face == Face.CAPTION || face == Face.SECTION;
        boolean hand = face == Face.HAND;
        boolean lit = !plain && (hand ? isPressed() : isSelected());
        float line = Math.max(1, scale);
        if (!plain) {
            float radius = hand ? h / 2 : config.style.optInt("radius") * scale;
            rect.set(line / 2, line / 2, w - line / 2, h - line / 2);
            paint.setColor(lit ? (hand ? 0xd6273930 : config.highlight) : config.fill);
            canvas.drawRoundRect(rect, radius, radius, paint);
            paint.setColor(isPressed() ? Color.WHITE : config.stroke);
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(isPressed() ? line * 1.5f : line);
            canvas.drawRoundRect(rect, radius, radius, paint);
            paint.setStyle(Paint.Style.FILL);
        }

        int ink = lit && !hand ? 0xff182920 : Color.WHITE;
        float type = (face == Face.TITLE ? 19 : face == Face.NUMBER ? config.style.optInt("numberText")
                : config.style.optInt("type")) * scale;
        paint.setTextSize(type);
        float textCenter = h * .5f;
        if (icon != null) {
            float factor = Math.min(iconWidth / icon.getIntrinsicWidth(), iconHeight / icon.getIntrinsicHeight());
            int iw = Math.round(icon.getIntrinsicWidth() * factor), ih = Math.round(icon.getIntrinsicHeight() * factor);
            boolean stacked = !label.isEmpty() && face == Face.BUTTON;
            float cy = stacked ? (h - type - 4 * scale) / 2 : h / 2;
            int x = Math.round((w - iw) / 2), y = Math.round(cy - ih / 2f);
            icon.setBounds(x, y, x + iw, y + ih);
            icon.setState(lit && !hand ? new int[]{android.R.attr.state_selected} : new int[0]);
            icon.draw(canvas);
            if (stacked) textCenter += (ih + 4 * scale) / 2;
        }
        if (label.isEmpty() || face == Face.SYMBOL || hand) return;
        paint.setColor(face == Face.SECTION ? 0xffc2d5cb : ink);
        paint.setTextAlign(face == Face.TITLE || face == Face.SECTION ? Paint.Align.LEFT :
                face == Face.CAPTION ? Paint.Align.RIGHT : Paint.Align.CENTER);
        float x = paint.getTextAlign() == Paint.Align.LEFT ? 0 : paint.getTextAlign() == Paint.Align.RIGHT ? w : w / 2;
        canvas.drawText(label, x, textCenter - (paint.ascent() + paint.descent()) / 2, paint);
    }
}
