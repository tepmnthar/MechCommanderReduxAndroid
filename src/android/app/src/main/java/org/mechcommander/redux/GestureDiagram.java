package org.mechcommander.redux;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.DashPathEffect;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.view.Gravity;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.TextView;

/** Lines and contacts use a shared coordinate system; captions wrap independently at the user's font size. */
final class GestureDiagram extends LinearLayout {
    private enum Step { HOLD, TAP, PAN }
    private static final int ACCENT = 0xff8cddce, SURFACE = 0xff18282d, BORDER = 0xff31474c;
    private static final Typeface MEDIUM = Typeface.create("sans-serif-medium", Typeface.NORMAL);

    GestureDiagram(Context context, boolean rightClick) {
        super(context);
        setOrientation(HORIZONTAL);
        setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_YES);
        setContentDescription(context.getText(rightClick ? R.string.guide_right_image : R.string.guide_pan_image));
        if (rightClick) {
            addCard(Step.HOLD, R.string.guide_hold_target);
            addCard(Step.TAP, R.string.guide_tap_elsewhere);
        } else {
            addCard(Step.PAN, 0);
        }
    }

    private int dp(int value) { return Math.round(getResources().getDisplayMetrics().density * value); }

    private void addCard(Step step, int label) {
        LinearLayout card = new LinearLayout(getContext());
        card.setOrientation(VERTICAL);
        card.setGravity(Gravity.CENTER);
        card.setPadding(dp(4), dp(4), dp(4), dp(5));
        card.setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS);
        GradientDrawable background = new GradientDrawable();
        background.setColor(SURFACE);
        background.setStroke(dp(1), BORDER);
        background.setCornerRadius(dp(4));
        card.setBackground(background);
        LayoutParams box = new LayoutParams(0, LayoutParams.MATCH_PARENT, 1);
        if (step == Step.TAP) box.setMarginStart(dp(6));
        addView(card, box);
        card.addView(new Contacts(getContext(), step), new LayoutParams(LayoutParams.MATCH_PARENT, dp(step == Step.PAN ? 76 : 50)));
        if (label != 0) {
            TextView caption = new TextView(getContext());
            caption.setGravity(Gravity.CENTER);
            caption.setTextColor(0xffcbdada);
            caption.setTextSize(14);
            caption.setTypeface(MEDIUM);
            caption.setText(label);
            card.addView(caption);
        }
    }

    private static final class Contacts extends View {
        private final Step step;
        private final Paint pen = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final DashPathEffect dashes = new DashPathEffect(new float[]{3, 3}, 0);

        Contacts(Context context, Step step) { super(context); this.step = step; }

        @Override protected void onDraw(Canvas c) {
            super.onDraw(c);
            float width = step == Step.PAN ? 206 : 122, height = step == Step.PAN ? 76 : 50;
            float scale = Math.min(getWidth() / width, getHeight() / height);
            c.save();
            c.translate((getWidth() - width * scale) / 2f, (getHeight() - height * scale) / 2f);
            c.scale(scale, scale);
            if (step == Step.PAN) {
                lane(c, 22, "1");
                lane(c, 54, "2");
            } else {
                float x = step == Step.HOLD ? 61 : 32, y = 25;
                line();
                for (int dx : new int[]{-1, 1}) for (int dy : new int[]{-1, 1}) {
                    float edgeX = x + dx * 18, edgeY = y + dy * 18;
                    c.drawLine(edgeX, edgeY, edgeX - dx * 6, edgeY, pen);
                    c.drawLine(edgeX, edgeY, edgeX, edgeY - dy * 6, pen);
                }
                contact(c, x, y, "1", true);
                if (step == Step.TAP) {
                    dashedCircle(c, 91, y, 19);
                    contact(c, 91, y, "2", false);
                }
            }
            c.restore();
        }

        private void line() {
            pen.setColor(ACCENT);
            pen.setStyle(Paint.Style.STROKE);
            pen.setStrokeWidth(1.6f);
            pen.setStrokeCap(Paint.Cap.ROUND);
        }

        private void dashedCircle(Canvas c, float x, float y, float radius) {
            line();
            pen.setPathEffect(dashes);
            c.drawCircle(x, y, radius, pen);
            pen.setPathEffect(null);
        }

        private void contact(Canvas c, float x, float y, String number, boolean solid) {
            line();
            if (solid) pen.setStyle(Paint.Style.FILL);
            c.drawCircle(x, y, 12, pen);
            pen.setStyle(Paint.Style.FILL);
            pen.setColor(solid ? 0xff103137 : ACCENT);
            pen.setTypeface(MEDIUM);
            pen.setTextSize(15);
            pen.setTextAlign(Paint.Align.CENTER);
            c.drawText(number, x, y - (pen.ascent() + pen.descent()) / 2, pen);
        }

        private void lane(Canvas c, float y, String number) {
            contact(c, 24, y, number, true);
            line();
            c.drawLine(45, y, 155, y, pen);
            c.drawLine(149, y - 5, 155, y, pen);
            c.drawLine(149, y + 5, 155, y, pen);
            dashedCircle(c, 182, y, 12);
        }
    }
}
