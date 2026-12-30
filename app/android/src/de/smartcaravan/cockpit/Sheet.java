package de.smartcaravan.cockpit;

import android.app.Activity;
import android.app.Dialog;
import android.content.res.ColorStateList;
import android.graphics.drawable.ColorDrawable;
import android.text.InputType;
import android.util.DisplayMetrics;
import android.view.Gravity;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;

/** Abgerundete Karte am unteren Rand: ersetzt die System-Dialoge. */
final class Sheet {
    private final Activity activity;
    final Dialog dialog;
    /** Inhalt ueber den Knoepfen; laengere Listen werden gescrollt. */
    final LinearLayout body;
    private final LinearLayout actions;

    Sheet(Activity activity, String title, String message) {
        this.activity = activity;
        dialog = new Dialog(activity);
        dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);

        LinearLayout card = Ui.column(activity);
        card.setBackground(Ui.round(activity, Ui.color(activity, R.color.surface), 28));
        card.setPadding(dp(24), dp(24), dp(24), dp(12));

        TextView heading = Ui.text(activity, title, 22, R.color.text, true);
        heading.setAccessibilityHeading(true);
        card.addView(heading);

        body = Ui.column(activity);
        if (message != null) body.addView(Ui.text(activity, message, 15, R.color.muted, false), Ui.wide(activity, 8));
        ScrollView scroll = new ScrollView(activity);
        scroll.addView(body);
        card.addView(scroll, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1));

        actions = Ui.column(activity);
        card.addView(actions, Ui.wide(activity, 16));
        dialog.setContentView(card);
    }

    private int dp(int value) {
        return Ui.dp(activity, value);
    }

    EditText field(String label, String value, boolean secret) {
        body.addView(Ui.text(activity, label, 13, R.color.muted, true), Ui.wide(activity, 16));
        EditText input = new EditText(activity);
        input.setContentDescription(label);
        input.setSingleLine(true);
        input.setInputType(type(secret));
        input.setText(value);
        input.setTextSize(17);
        input.setTextColor(Ui.color(activity, R.color.text));
        input.setBackground(Ui.round(activity, Ui.color(activity, R.color.field), 14));
        input.setPadding(dp(16), dp(14), dp(16), dp(14));
        body.addView(input, Ui.wide(activity, 6));
        return input;
    }

    private static int type(boolean secret) {
        return InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS
                | (secret ? InputType.TYPE_TEXT_VARIATION_PASSWORD : 0);
    }

    Switch toggle(String label) {
        Switch toggle = new Switch(activity);
        toggle.setText(label);
        toggle.setTextSize(15);
        toggle.setTextColor(Ui.color(activity, R.color.text));
        toggle.setMinHeight(dp(48));
        ColorStateList track = new ColorStateList(
                new int[][]{{android.R.attr.state_checked}, {}},
                new int[]{Ui.color(activity, R.color.tint_text), Ui.color(activity, R.color.muted)});
        toggle.setThumbTintList(track);
        toggle.setTrackTintList(track);
        body.addView(toggle, Ui.wide(activity, 8));
        return toggle;
    }

    void showPassword(EditText input) {
        toggle(L.t("Passwort anzeigen")).setOnCheckedChangeListener((v, on) -> {
            int cursor = input.getSelectionEnd();
            input.setInputType(type(!on));
            input.setSelection(Math.max(cursor, 0));
        });
    }

    /** Hauptaktion. Die Karte schliesst sich nicht von selbst, damit Eingaben geprueft werden koennen. */
    Sheet primary(String label, Runnable action) {
        actions.addView(Ui.button(activity, label, true, v -> action.run()), 0, Ui.wide(activity, 0));
        return this;
    }

    Sheet secondary(String label, Runnable action) {
        actions.addView(Ui.button(activity, label, false, v -> action.run()), Ui.wide(activity, 4));
        return this;
    }

    Sheet cancel(String label) {
        return secondary(label, dialog::cancel);
    }

    Sheet show() {
        dialog.show();
        Window window = dialog.getWindow();
        window.setBackgroundDrawable(new ColorDrawable(0));
        window.getDecorView().setPadding(dp(12), 0, dp(12), dp(12));
        DisplayMetrics screen = activity.getResources().getDisplayMetrics();
        window.setLayout(Math.min(screen.widthPixels, dp(520)), WindowManager.LayoutParams.WRAP_CONTENT);
        window.setGravity(Gravity.BOTTOM);
        window.setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE);
        return this;
    }

    void dismiss() {
        dialog.dismiss();
    }

    /** Eine antippbare Zeile in einer Liste, mit beliebigem Anhaengsel rechts. */
    View row(LinearLayout into, String title, String detail, View trailing, Runnable action) {
        LinearLayout row = new LinearLayout(activity);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setMinimumHeight(dp(60));
        row.setPadding(dp(16), dp(10), dp(16), dp(10));
        row.setBackground(Ui.pressable(activity, Ui.color(activity, R.color.field), 14));
        LinearLayout words = Ui.column(activity);
        words.addView(Ui.text(activity, title, 17, R.color.text, false));
        if (detail != null) words.addView(Ui.text(activity, detail, 13, R.color.tint_text, false));
        row.addView(words, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        if (trailing != null) row.addView(trailing);
        row.setFocusable(true);
        row.setOnClickListener(v -> action.run());
        into.addView(row, Ui.wide(activity, 8));
        return row;
    }
}
