package de.smartcaravan.cockpit;

import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.view.Gravity;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.TextView;

/** Bausteine der Oberflaeche. Farben stehen in res/values und res/values-night. */
final class Ui {
    private Ui() {
    }

    static int dp(Context context, int value) {
        return Math.round(value * context.getResources().getDisplayMetrics().density);
    }

    static int color(Context context, int id) {
        return context.getColor(id);
    }

    static GradientDrawable round(Context context, int fill, int radius) {
        GradientDrawable shape = new GradientDrawable();
        shape.setColor(fill);
        shape.setCornerRadius(dp(context, radius));
        return shape;
    }

    /** Flaeche mit Tipp-Rueckmeldung. */
    static RippleDrawable pressable(Context context, int fill, int radius) {
        return new RippleDrawable(ColorStateList.valueOf(color(context, R.color.line)),
                round(context, fill, radius), round(context, 0xFFFFFFFF, radius));
    }

    static TextView text(Context context, String value, int sp, int colorId, boolean strong) {
        TextView view = new TextView(context);
        view.setText(value);
        view.setTextSize(sp);
        view.setTextColor(color(context, colorId));
        view.setLineSpacing(0, 1.15f);
        if (strong) view.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL));
        return view;
    }

    /** Gefuellte Hauptaktion oder zurueckhaltende Textaktion, immer mindestens 52 dp hoch. */
    static TextView button(Context context, String label, boolean primary, View.OnClickListener action) {
        TextView button = text(context, label, 16, primary ? android.R.color.white : R.color.tint_text, true);
        button.setGravity(Gravity.CENTER);
        button.setMinHeight(dp(context, 52));
        button.setPadding(dp(context, 20), dp(context, 8), dp(context, 20), dp(context, 8));
        button.setBackground(pressable(context, primary ? color(context, R.color.tint) : 0, 16));
        button.setFocusable(true);
        button.setOnClickListener(action);
        return button;
    }

    static LinearLayout column(Context context) {
        LinearLayout box = new LinearLayout(context);
        box.setOrientation(LinearLayout.VERTICAL);
        return box;
    }

    static LinearLayout.LayoutParams wide(Context context, int topMargin) {
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        params.topMargin = dp(context, topMargin);
        return params;
    }
}
