package de.smartcaravan.cockpit;

import android.app.Activity;
import android.text.InputFilter;
import android.view.Gravity;
import android.widget.CheckBox;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.text.SimpleDateFormat;
import java.util.Date;

/** Warnliste und Abfahrts-Checkliste: die Karten der Uebersicht und ihre beiden Seiten. */
final class Safety {
    static final int WARNINGS = 0, CHECKLIST = 1;

    private final Activity a;
    private final Screens.Host host;
    private boolean editing;

    Safety(Activity activity, Screens.Host host) {
        this.a = activity;
        this.host = host;
    }

    private int dp(int v) {
        return Ui.dp(a, v);
    }

    private LinearLayout card(LinearLayout into) {
        LinearLayout card = Ui.column(a);
        card.setBackground(Ui.round(a, a.getColor(R.color.surface), 18));
        card.setPadding(dp(16), dp(12), dp(16), dp(12));
        into.addView(card, Ui.wide(a, 12));
        return card;
    }

    /** Karten ganz oben in der Uebersicht; nichts, wenn nichts ansteht. */
    void cards(LinearLayout into) {
        into.removeAllViews();
        JSONObject list = host.warnings();
        if (list == null) return;
        JSONArray warnings = list.optJSONArray("warnings");
        if (warnings == null) return;
        String stand = host.warningsStand();
        int quiet = 0;
        for (int i = 0; i < warnings.length(); i++) {
            JSONObject w = warnings.optJSONObject(i);
            if (w.optBoolean("acknowledged")) quiet++;
            else warning(into, w, false);
        }
        if (quiet > 0 || stand != null) {
            LinearLayout more = card(into);
            more.setBackground(Ui.pressable(a, a.getColor(R.color.surface), 18));
            String text = quiet > 0 ? L.t("Quittierte Meldungen: {0} ›", quiet) : L.t("Warnungen ›");
            if (stand != null) text += "\n" + L.t("Stand von {0}", stand);
            more.addView(Ui.text(a, text, 15, R.color.muted, false));
            more.setFocusable(true);
            more.setOnClickListener(v -> host.page(WARNINGS));
        }
    }

    private void warning(LinearLayout into, JSONObject w, boolean full) {
        LinearLayout card = card(into);
        int level = w.optInt("level", 2);
        int color = a.getColor(level >= 3 ? R.color.bad : R.color.warn);
        if (!full) {
            card.setBackground(Ui.pressable(a, a.getColor(R.color.surface), 18));
            card.setFocusable(true);
            card.setOnClickListener(v -> host.page(WARNINGS));
        }
        // Stufe immer auch als Wort, nicht nur als Farbe.
        TextView kind = Ui.text(a, "▲ " + L.t(level >= 3 ? "Alarm" : level == 2 ? "Warnung" : "Hinweis"), 13,
                R.color.muted, true);
        kind.setTextColor(color);
        card.addView(kind);
        card.addView(Ui.text(a, w.optString("title"), 18, R.color.text, true));
        card.addView(Ui.text(a, w.optString("action"), 15, R.color.text, false));
        if (full) {
            if (!w.optString("detail").isEmpty()) {
                card.addView(Ui.text(a, w.optString("detail"), 13, R.color.muted, false));
            }
            card.addView(Ui.text(a, since(w), 13, R.color.muted, false));
            if (w.optBoolean("no_data")) card.addView(Ui.text(a, L.t("Aktuell keine Messwerte"), 13, R.color.muted, false));
        }
        if (w.optBoolean("acknowledged")) {
            card.addView(Ui.text(a, "✓ " + L.t("Quittiert"), 13, R.color.muted, false));
        } else {
            card.addView(Ui.button(a, L.t("Quittieren"), false, v -> host.acknowledge(w.optString("id"))), Ui.wide(a, 4));
        }
    }

    private String since(JSONObject w) {
        long start = w.optLong("start_epoch");
        if (start > 1700000000L) {
            return L.t("Seit {0}", new SimpleDateFormat(L.timePattern(), L.locale()).format(new Date(start * 1000)));
        }
        long seconds = host.warnings().optLong("now_uptime_s") - w.optLong("start_uptime_s");
        return L.t("Seit {0} Minuten", Math.max(0, seconds / 60));
    }

    private static String source(String id) {
        switch (id) {
            case "frost": return L.t("Frost");
            case "landstrom_last": return L.t("Landstrom");
            case "co2": return "CO2";
            case "feuchte": return L.t("Feuchte");
            case "gas_niedrig": return L.t("Gas");
            case "gas_sensor_batterie": return L.t("Gassensor-Batterie");
            case "batterie_reserve": return L.t("Batterie");
            case "sensor_offline": return L.t("Sensor-Box");
            default: return id.replace("modul_", "");
        }
    }

    Screens.Screen build(int page) {
        Screens.Screen s = new Screens.Screen(a);
        TextView title = Ui.text(a, L.t(page == WARNINGS ? "Warnungen" : "Abfahrts-Check"), 28, R.color.text, true);
        title.setAccessibilityHeading(true);
        s.root.addView(title, Ui.wide(a, 8));
        LinearLayout content = Ui.column(a);
        s.root.addView(content);
        String[] shown = {null};
        s.update = t -> {
            JSONObject data = page == WARNINGS ? host.warnings() : host.checklist();
            String now = String.valueOf(data) + host.warningsStand() + editing + host.loggedIn();
            // Die Uhr des Displays laeuft in der Antwort mit; sie allein baut nichts neu auf.
            now = now.replaceAll("\"now_(epoch|uptime_s)\":\\d+", "");
            if (now.equals(shown[0])) return;
            shown[0] = now;
            content.removeAllViews();
            if (page == WARNINGS) warnings(content, data);
            else checklist(content, data, s);
        };
        return s;
    }

    private void warnings(LinearLayout into, JSONObject list) {
        String stand = host.warningsStand();
        if (stand != null) card(into).addView(Ui.text(a, L.t("Keine Verbindung. Stand von {0}", stand), 15, R.color.text, true));
        if (list == null) {
            card(into).addView(Ui.text(a, L.t("Warte auf das Display …"), 15, R.color.muted, false));
            return;
        }
        JSONArray warnings = list.optJSONArray("warnings");
        if (warnings == null || warnings.length() == 0) {
            if (stand == null) card(into).addView(Ui.text(a, L.t("Zurzeit steht nichts an."), 16, R.color.text, false));
        } else {
            for (int i = 0; i < warnings.length(); i++) warning(into, warnings.optJSONObject(i), true);
        }
        JSONArray missing = list.optJSONArray("no_data");
        if (missing != null && missing.length() > 0) {
            StringBuilder names = new StringBuilder();
            for (int i = 0; i < missing.length(); i++) {
                if (i > 0) names.append(", ");
                names.append(source(missing.optString(i)));
            }
            card(into).addView(Ui.text(a, L.t("Keine Daten, deshalb nicht geprüft: {0}", names), 15, R.color.muted, false));
        }
    }

    private void checklist(LinearLayout into, JSONObject list, Screens.Screen s) {
        if (!host.loggedIn()) {
            card(into).addView(Ui.text(a, L.t("Für die Checkliste brauchst du das Einstellungs-Passwort."), 15, R.color.text, false));
            into.addView(Ui.button(a, L.t("Anmelden"), true, v -> host.login()), Ui.wide(a, 12));
            return;
        }
        if (list == null) {
            card(into).addView(Ui.text(a, L.t("Lade …"), 15, R.color.muted, false));
            return;
        }
        into.addView(Ui.text(a, L.t("{0} von {1} erledigt", list.optInt("done"), list.optInt("total")), 15,
                R.color.muted, false), Ui.wide(a, 8));
        LinearLayout card = card(into);
        JSONArray items = list.optJSONArray("items");
        for (int i = 0; items != null && i < items.length(); i++) {
            JSONObject item = items.optJSONObject(i);
            String id = item.optString("id"), name = item.optString("title");
            boolean hidden = item.optBoolean("hidden"), locked = item.optBoolean("locked");
            if (hidden && !editing) continue;
            LinearLayout row = new LinearLayout(a);
            row.setGravity(Gravity.CENTER_VERTICAL);
            row.setMinimumHeight(dp(52));
            CheckBox box = new CheckBox(a);
            box.setText(locked && !item.optString("hint").isEmpty() ? name + "\n" + item.optString("hint") : name);
            box.setTextSize(16);
            box.setTextColor(a.getColor(hidden || locked ? R.color.muted : R.color.text));
            box.setChecked(item.optBoolean("checked"));
            box.setEnabled(!locked && !editing);
            box.setOnCheckedChangeListener((v, on) -> host.checklist("item", json("id", id, "checked", on)));
            row.addView(box, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
            if (editing) {
                boolean custom = item.optBoolean("custom");
                row.addView(Ui.button(a, L.t(custom ? "Löschen" : hidden ? "Einblenden" : "Ausblenden"), false,
                        v -> host.checklist(custom ? "remove" : "item",
                                custom ? json("id", id) : json("id", id, "hidden", !hidden))));
            }
            card.addView(row);
        }
        if (editing) {
            into.addView(Ui.button(a, L.t("Eigenen Punkt hinzufügen"), false, v -> add()), Ui.wide(a, 8));
        }
        into.addView(Ui.button(a, L.t(editing ? "Fertig" : "Liste bearbeiten"), editing, v -> {
            editing = !editing;
            s.update.accept(null);
        }), Ui.wide(a, 8));
        if (!editing) {
            into.addView(Ui.button(a, L.t("Alle Haken lösen"), false, v -> host.confirm(L.t("Alle Haken lösen?"),
                    L.t("Die Liste beginnt von vorn."), L.t("Lösen"), () -> host.checklist("reset", new JSONObject()))),
                    Ui.wide(a, 4));
        }
    }

    private void add() {
        Sheet sheet = new Sheet(a, L.t("Eigener Punkt"), null);
        EditText name = sheet.field(L.t("Bezeichnung"), "", false);
        name.setFilters(new InputFilter[]{new InputFilter.LengthFilter(47)});
        sheet.primary(L.t("Hinzufügen"), () -> {
            String text = name.getText().toString().trim();
            if (text.isEmpty()) return;
            sheet.dismiss();
            host.checklist("add", json("title", text));
        }).cancel(L.t("Abbrechen")).show();
    }

    private static JSONObject json(Object... pairs) {
        JSONObject o = new JSONObject();
        try {
            for (int i = 0; i + 1 < pairs.length; i += 2) o.put((String) pairs[i], pairs[i + 1]);
        } catch (JSONException e) {
            throw new IllegalArgumentException(e);
        }
        return o;
    }

    /** Fuer die Karte "Abfahrt 3/14" in der Uebersicht. */
    static String progress(JSONObject list) {
        return list == null ? "" : list.optInt("done") + "/" + list.optInt("total");
    }
}
