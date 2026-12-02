package org.mechcommander.redux;

import android.content.Context;
import android.util.AttributeSet;
import android.view.View.MeasureSpec;
import android.widget.Button;

/** A wrap-content setting action keeps the size of its original English label. */
public final class SettingsActionButton extends Button {
    private final int labelId;

    public SettingsActionButton(Context context, AttributeSet attrs) {
        super(context, attrs);
        labelId = attrs.getAttributeResourceValue("http://schemas.android.com/apk/res/android", "text", 0);
    }

    @Override protected void onAttachedToWindow() {
        super.onAttachedToWindow();
        // TextView can request layout when restoring the label after measurement.
        keepEnglishSize(this, labelId);
    }

    static void keepEnglishSize(Button button, int labelId) {
        if (UiLanguage.ENGLISH.equals(button.getResources().getConfiguration().getLocales().get(0).getLanguage())) return;
        CharSequence label = button.getText();
        Context english = UiLanguage.context(button.getContext(), UiLanguage.ENGLISH);
        button.setText(english.getText(labelId));
        int unspecified = MeasureSpec.makeMeasureSpec(0, MeasureSpec.UNSPECIFIED);
        button.measure(unspecified, unspecified);
        button.setWidth(button.getMeasuredWidth());
        button.setHeight(button.getMeasuredHeight());
        button.setText(label);
    }
}
