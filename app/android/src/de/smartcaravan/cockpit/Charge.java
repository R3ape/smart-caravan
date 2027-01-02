package de.smartcaravan.cockpit;

import android.app.Activity;
import android.app.DatePickerDialog;
import android.app.TimePickerDialog;
import android.content.res.ColorStateList;
import android.text.format.DateFormat;
import android.view.Gravity;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.Switch;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.text.SimpleDateFormat;
import java.util.Calendar;
import java.util.Date;
import java.util.function.Consumer;

/**
 * Ladesteuerung und Klima-Automatik (ab api_level 3): zwei Karten der Uebersicht und ihre Seiten.
 * Die App stellt nur ein; geschaltet und geregelt wird am Display.
 */
final class Charge {
    static final int CHARGE = 2, CLIMATE = 3;

    private static final String[] PROFILES = {"Aus", "Standzeit", "Reisebereit", "Winter", "Eigenes"};
    private static final String[] ABOUT = {"Das Ladegerät bleibt immer an.", "Hält den Ladestand zwischen 40 und 70 %.",
            "Hält den Ladestand zwischen 70 und 100 %.", "Hält den Ladestand zwischen 40 und 60 %.",
            "Eigene Grenzen."};
    private static final String[] REASONS = {"Automatik aus", "Keine Werte vom BMS, zur Sicherheit wird geladen",
            "Notladung: Batterie fast leer", "Lädt voll auf Wunsch", "Regelmäßige Vollladung",
            "Lädt bis zum oberen Ziel", "Ladestand im Fenster", "Ziel erreicht", "Solar liefert, Netzladen wartet",
            "Batterie zu kalt zum Laden", "Bereit zur Abfahrt"};
    private static final String[] FINDINGS = {"", "", "Ladegerät arbeitet", "Verbrauch frisst den Ladestrom auf",
            "Batterie voll", "Ladegerät lädt nicht. Bitte prüfen."};
    private static final String[] COMMANDS = {"Aus", "Kühlen 1", "Kühlen 2", "Kühlen 3", "Heizen", "Kühlen 4", "Lüften"};
    private static final String[] STATES = {"Automatik aus",
            "Der IR-Anschluss steht nicht auf „Senden“. Das änderst du am Display.",
            "Noch nicht angelernt. Lerne am Display mindestens „Aus“ und eine Kühlstufe an.",
            "Wartet: kein Landstrom", "Wartet: keine Temperatur", "Automatik regelt", "Wartet: Landstrom zu knapp"};

    private final Activity a;
    private final Screens.Host host;

    Charge(Activity activity, Screens.Host host) {
        this.a = activity;
        this.host = host;
    }

    // ------------------------------------------------------------- Texte

    private static String name(String[] table, int i, String other) {
        return i >= 0 && i < table.length ? L.t(table[i]) : L.t(other);
    }

    /** Untere Grenze des Profils, ab der wieder geladen wird. */
    private static int lower(JSONObject c) {
        int p = c.optInt("profile");
        return p == 2 ? 70 : p == 4 ? c.optInt("min") : 40;
    }

    /** "heute 09:00", "morgen 09:00" oder "23.01. 03:45"; auf Wunsch auf Viertelstunden gerundet. */
    private static String when(long epoch, boolean rounded) {
        if (rounded) epoch = (epoch + 450) / 900 * 900;
        Calendar at = Calendar.getInstance(), day = Calendar.getInstance();
        at.setTimeInMillis(epoch * 1000);
        String time = new SimpleDateFormat("HH:mm", L.locale()).format(new Date(epoch * 1000));
        for (int i = 0; i < 2; i++) {
            if (at.get(Calendar.YEAR) == day.get(Calendar.YEAR) && at.get(Calendar.DAY_OF_YEAR) == day.get(Calendar.DAY_OF_YEAR)) {
                return L.t(i == 0 ? "heute {0}" : "morgen {0}", time);
            }
            day.add(Calendar.DATE, 1);
        }
        return new SimpleDateFormat(L.dayPattern(), L.locale()).format(new Date(epoch * 1000)) + " " + time;
    }

    /** "lädt", "pausiert, bis ca. morgen 09:00" oder warum nichts bekannt ist. */
    private static String state(JSONObject c) {
        if (!c.optBoolean("configured")) return L.t("Noch nicht eingerichtet");
        if (c.optBoolean("wrong_device")) return L.t("Unter der Adresse antwortet ein anderes Gerät");
        if (c.optBoolean("auth")) return L.t("Der Plug ist passwortgeschützt");
        if (!c.optBoolean("online")) return L.t("Plug nicht erreichbar");
        if (!c.optBoolean("confirmed")) return L.t("Schalttest fehlt noch");
        if (c.optBoolean("on")) return L.t("lädt");
        String text = L.t("pausiert");
        long expected = c.optLong("charge_expected");
        if (expected > 0) return text + ", " + L.t("bis ca. {0}", when(expected, true));
        if (c.optInt("profile") != 0 && c.optInt("reason") != 9) return text + ", " + L.t("bis unter {0} %", lower(c));
        return text;
    }

    private static boolean bad(JSONObject c) {
        return c.optBoolean("configured") && (!c.optBoolean("online") || c.optBoolean("wrong_device")
                || c.optBoolean("auth") || c.optInt("finding") == 5);
    }

    private static String degrees(JSONObject o, String key) {
        return o.isNull(key) ? "--" : String.format(L.locale(), "%.1f °C", o.optDouble(key));
    }

    // ------------------------------------------------------------- Karten

    /** Karte "Laden" weit unten in der Uebersicht; nichts bei aelterer Firmware. */
    void chargeCard(LinearLayout into) {
        into.removeAllViews();
        if (host.apiLevel() < 3) return;
        JSONObject c = host.charge();
        boolean online = host.online();
        String title = L.t("Laden");
        String line = !online ? L.t("Keine Verbindung") : !host.loggedIn() ? L.t("Zum Anzeigen anmelden")
                : c == null ? L.t("Lade …") : state(c);
        boolean alarm = false;
        if (online && c != null) {
            if (c.optBoolean("configured")) title = L.t("Laden: {0}", name(PROFILES, c.optInt("profile"), "Eigenes"));
            if (c.optInt("finding") == 5) line = L.t(FINDINGS[5]);
            alarm = bad(c);
        }
        open(into, title, line, alarm, CHARGE);
    }

    /** Karte "Klima" unter den Kacheln; nur, wenn die Steuerung am Display eingeschaltet ist. */
    void climateCard(LinearLayout into) {
        into.removeAllViews();
        JSONObject k = host.climate();
        if (host.apiLevel() < 3 || k == null || !k.optBoolean("used")) return;
        String detail = !host.online() ? L.t("Keine Verbindung")
                : name(STATES, k.optInt("state"), "Unbekannt") + "\n"
                + L.t("Innen {0}, Wunsch {1} °C", degrees(k, "inside"), k.optInt("target"));
        open(into, L.t("Klima"), detail, false, CLIMATE);
    }

    private void open(LinearLayout into, String title, String line, boolean alarm, int page) {
        LinearLayout card = card(into);
        card.setBackground(Ui.pressable(a, a.getColor(R.color.surface), 18));
        card.addView(Ui.text(a, title + " ›", 16, R.color.text, true));
        card.addView(Ui.text(a, (alarm ? "▲ " : "") + line, 15, alarm ? R.color.bad : R.color.muted, alarm));
        card.setFocusable(true);
        card.setOnClickListener(v -> host.page(page));
    }

    // ------------------------------------------------------------- Seiten

    Screens.Screen build(int page) {
        Screens.Screen s = new Screens.Screen(a);
        TextView title = Ui.text(a, L.t(page == CHARGE ? "Ladesteuerung" : "Klima"), 28, R.color.text, true);
        title.setAccessibilityHeading(true);
        s.root.addView(title, Ui.wide(a, 8));
        LinearLayout content = Ui.column(a);
        s.root.addView(content);
        String[] shown = {null};
        s.update = t -> {
            JSONObject data = page == CHARGE ? host.charge() : host.climate();
            String now = String.valueOf(data) + host.online() + host.loggedIn() + host.apiLevel();
            if (now.equals(shown[0])) return;
            shown[0] = now;
            content.removeAllViews();
            if (!host.online()) line(card(content), L.t("Keine Verbindung"), R.color.text);
            else if (!host.loggedIn()) {
                line(card(content), L.t("Dafür brauchst du das Einstellungs-Passwort."), R.color.text);
                content.addView(Ui.button(a, L.t("Anmelden"), true, v -> host.login()), Ui.wide(a, 12));
            } else if (data == null) line(card(content), L.t("Lade …"), R.color.muted);
            else if (page == CHARGE) charge(content, data);
            else climate(content, data);
        };
        return s;
    }

    private void charge(LinearLayout into, JSONObject c) {
        boolean configured = c.optBoolean("configured"), confirmed = c.optBoolean("confirmed");
        LinearLayout status = card(into);
        if (configured) {
            TextView head = Ui.text(a, capital(state(c)), 18, R.color.text, true);
            status.addView(head);
            if (c.optBoolean("online") && !c.optBoolean("wrong_device") && !c.isNull("power")) {
                line(status, L.t(c.optBoolean("on") ? "Ladegerät ein, {0} W" : "Ladegerät aus, {0} W",
                        Math.round(c.optDouble("power"))), R.color.text);
            }
            if (c.optBoolean("auth")) line(status, L.t("Entferne das Passwort am Shelly."), R.color.muted);
            if (c.optBoolean("wrong_device")) line(status, L.t("Prüfe die feste IP-Adresse des Shelly."), R.color.muted);
            int finding = c.optInt("finding");
            if (finding == 5) status.addView(Ui.text(a, "▲ " + L.t(FINDINGS[5]), 16, R.color.bad, true));
            else if (finding > 1 && finding < 5) line(status, L.t(FINDINGS[finding]), R.color.muted);
            if (confirmed) {
                line(status, name(REASONS, c.optInt("reason"), "Unbekannt"), R.color.muted);
                line(status, c.isNull("soc") ? L.t("Ladestand unbekannt")
                        : L.t("Ladestand {0} %", Math.round(c.optDouble("soc"))), R.color.muted);
            }
        } else {
            line(status, L.t("Noch kein Plug eingerichtet"), R.color.text);
            line(status, L.t("Bring den Shelly-Plug am Ladegerät in das WLAN des Displays und suche ihn. Beide Shellys brauchen dort eine feste IP-Adresse."), R.color.muted);
        }
        if (configured && !confirmed) test(into, c);
        if (configured && confirmed) {
            profiles(into, c);
            if (c.optInt("profile") != 0) departure(into, c);
        }
        shellys(into, c);
    }

    private void test(LinearLayout into, JSONObject c) {
        LinearLayout card = section(into, L.t("Schalttest"));
        line(card, L.t("Das Ladegerät geht 8 Sekunden aus und wieder an. Erst danach kannst du ein Profil wählen."), R.color.muted);
        if (c.optBoolean("testing")) {
            line(card, L.t("Test läuft …"), R.color.text);
            return;
        }
        card.addView(Ui.button(a, L.t("Schalttest starten"), !c.optBoolean("test_done"), v -> host.confirm(
                L.t("Schalttest starten?"), L.t("Das Ladegerät geht 8 Sekunden aus und wieder an."), L.t("Starten"),
                () -> action("test"))), Ui.wide(a, 8));
        if (c.optBoolean("test_done")) {
            line(card, L.t("Hat das Ladegerät aus- und wieder eingeschaltet?"), R.color.text);
            card.addView(Ui.button(a, L.t("Ja, es hat reagiert"), true, v -> action("confirm")), Ui.wide(a, 8));
        }
    }

    private void profiles(LinearLayout into, JSONObject c) {
        int profile = c.optInt("profile");
        LinearLayout card = section(into, L.t("Profil"));
        for (int i = 0; i < PROFILES.length; i++) {
            final int value = i;
            LinearLayout row = Ui.column(a);
            row.setMinimumHeight(dp(52));
            row.setPadding(0, dp(8), 0, dp(8));
            row.setBackground(Ui.pressable(a, 0, 12));
            row.addView(Ui.text(a, (i == profile ? "✓ " : "") + L.t(PROFILES[i]), 16,
                    i == profile ? R.color.tint_text : R.color.text, i == profile));
            row.addView(Ui.text(a, L.t(ABOUT[i]), 13, R.color.muted, false));
            row.setSelected(i == profile);
            row.setFocusable(true);
            row.setOnClickListener(v -> put("profile", value));
            card.addView(row);
        }
        if (profile == 4) {
            int min = c.optInt("min"), max = c.optInt("max");
            stepper(card, L.t("Laden unter"), min + " %", min > 10, min < Math.min(90, max - 10),
                    step -> put("min", min + 5 * step));
            stepper(card, L.t("Abschalten bei"), max + " %", max > min + 10, max < 100,
                    step -> put("max", max + 5 * step));
        }
        LinearLayout full = section(into, L.t("Vollladung"));
        if (profile != 3) toggle(full, L.t("Alle 3 Wochen voll laden"), c.optBoolean("full_auto"), on -> put("full_auto", on));
        toggle(full, L.t("Jetzt voll laden"), c.optBoolean("full_now"), on -> put("full_now", on));
        line(full, L.t("Letzte Vollladung vor {0} Tagen", c.optInt("days_since_full")), R.color.muted);
    }

    private void departure(LinearLayout into, JSONObject c) {
        long at = c.optLong("departure");
        int target = c.optInt("departure_target", 90);
        LinearLayout card = section(into, L.t("Abfahrt planen"));
        if (at == 0) {
            line(card, L.t("Bis zur Abfahrt ist die Batterie dann auf dem gewünschten Stand."), R.color.muted);
            card.addView(Ui.button(a, L.t("Abfahrt festlegen"), true, v -> pick(at)), Ui.wide(a, 8));
            return;
        }
        card.addView(Ui.text(a, capital(when(at, false)), 18, R.color.text, true));
        stepper(card, L.t("Mindestens"), target + " %", target > 50, target < 100,
                step -> put("departure_target", target + 5 * step));
        card.addView(Ui.button(a, L.t("Zeitpunkt ändern"), false, v -> pick(at)), Ui.wide(a, 4));
        card.addView(Ui.button(a, L.t("Abfahrt löschen"), false, v -> put("departure", 0)), Ui.wide(a, 4));
    }

    private void pick(long current) {
        Calendar c = Calendar.getInstance();
        if (current > 0) c.setTimeInMillis(current * 1000);
        else {
            c.add(Calendar.DATE, 1);
            c.set(Calendar.HOUR_OF_DAY, 9);
            c.set(Calendar.MINUTE, 0);
        }
        DatePickerDialog date = new DatePickerDialog(a, (view, year, month, day) ->
                new TimePickerDialog(a, (clock, hour, minute) -> {
                    c.set(year, month, day, hour, minute, 0);
                    put("departure", c.getTimeInMillis() / 1000);
                }, c.get(Calendar.HOUR_OF_DAY), c.get(Calendar.MINUTE), DateFormat.is24HourFormat(a)).show(),
                c.get(Calendar.YEAR), c.get(Calendar.MONTH), c.get(Calendar.DATE));
        date.getDatePicker().setMinDate(System.currentTimeMillis() - 1000);
        date.show();
    }

    /** Die Shelly-Auswahl fuer die Einstellungen; neu gebaut nur, wenn sich etwas geaendert hat. */
    void shellyCard(LinearLayout into) {
        JSONObject c = host.charge();
        String state = !host.online() ? L.t("Keine Verbindung") : !host.loggedIn() ? L.t("Zum Anzeigen anmelden")
                : c == null ? L.t("Lade …") : c.toString();
        if (state.equals(into.getTag())) return;
        into.setTag(state);
        into.removeAllViews();
        if (c != null && host.online() && host.loggedIn()) shellys(into, c);
        else line(card(into), state, R.color.muted);
    }

    private void shellys(LinearLayout into, JSONObject c) {
        LinearLayout card = section(into, L.t("Shellys"));
        if (c.optBoolean("configured")) line(card, L.t("Ladegerät: {0}", c.optString("model") + ", " + c.optString("host")), R.color.text);
        if (c.optBoolean("searching")) line(card, L.t("Suche läuft …"), R.color.text);
        else card.addView(Ui.button(a, L.t("Shellys suchen"), !c.optBoolean("configured"), v -> action("search")), Ui.wide(a, 4));
        JSONArray found = c.optJSONArray("found");
        boolean meter = false;
        for (int i = 0; found != null && i < found.length(); i++) {
            JSONObject f = found.optJSONObject(i);
            String ip = f.optString("host");
            boolean shore = f.optBoolean("shore");
            boolean charger = c.optBoolean("configured") && f.optString("id").equals(c.optString("id"));
            meter |= shore;
            String use = charger ? L.t("Schaltet das Ladegerät") : shore ? L.t("Landstromzähler")
                    : f.optBoolean("switchable") ? L.t("Noch nicht zugeordnet") : L.t("Kann nicht schalten");
            card.addView(Ui.text(a, f.optString("model") + ", " + ip, 16, R.color.text, true), Ui.wide(a, 10));
            line(card, use, R.color.muted);
            if (!charger && f.optBoolean("switchable")) {
                card.addView(Ui.button(a, L.t("Als Ladegerät verwenden"), false, v -> host.confirm(
                        L.t("Als Ladegerät verwenden?"), L.t(shore
                                ? "Dieser Shelly ist als Landstromzähler eingetragen. Er ist es dann nicht mehr und wird geschaltet."
                                : "Das Display schaltet diesen Shelly künftig ein und aus."), L.t("Verwenden"),
                        () -> action("assign", "host", ip, "from_shore", shore))), Ui.wide(a, 2));
            }
            if (!shore) {
                card.addView(Ui.button(a, L.t("Als Landstromzähler verwenden"), false, v -> host.confirm(
                        L.t("Als Landstromzähler verwenden?"), L.t(charger
                                ? "Dieser Shelly schaltet dann nicht mehr das Ladegerät."
                                : "Er misst dann den Gesamtverbrauch und wird nie geschaltet."), L.t("Verwenden"),
                        () -> action("shore", "host", ip))), Ui.wide(a, 2));
            }
        }
        if (meter) {
            card.addView(Ui.button(a, L.t("Landstromzähler entfernen"), false, v -> host.confirm(
                    L.t("Landstromzähler entfernen?"), L.t("Der Verbrauch wird dann nicht mehr gemessen."),
                    L.t("Entfernen"), () -> action("shore", "host", ""))), Ui.wide(a, 8));
        }
        if (c.optBoolean("configured")) {
            card.addView(Ui.button(a, L.t("Ladegerät-Plug entfernen"), false, v -> host.confirm(
                    L.t("Ladegerät-Plug entfernen?"), L.t("Der Plug wird vorher eingeschaltet. Die Ladesteuerung ist dann aus."),
                    L.t("Entfernen"), () -> action("remove"))), Ui.wide(a, 4));
        }
    }

    private void climate(LinearLayout into, JSONObject k) {
        if (!k.optBoolean("used")) {
            line(card(into), L.t("Die Klimasteuerung ist am Display nicht eingeschaltet."), R.color.text);
            return;
        }
        LinearLayout status = card(into);
        status.addView(Ui.text(a, name(STATES, k.optInt("state"), "Unbekannt"), 18, R.color.text, true));
        int last = k.optInt("last_command", -1);
        line(status, last < 0 ? L.t("Noch nichts gesendet") : L.t("Zuletzt gesendet: {0}", name(COMMANDS, last, "Unbekannt")), R.color.text);
        line(status, L.t("Innen {0}, außen {1}", degrees(k, "inside"), degrees(k, "outside"))
                + (k.optBoolean("night") ? ", " + L.t("Nachtruhe") : ""), R.color.muted);
        line(status, L.t("Die Anlage meldet nichts zurück. Ob sie läuft, siehst du nur an ihr selbst."), R.color.muted);

        LinearLayout main = section(into, null);
        boolean on = k.optBoolean("on");
        toggle(main, L.t("Automatik"), on, now -> {
            if (!now) {
                climate("on", false);
                return;
            }
            // Bis zur Antwort des Displays bleibt der Schalter aus.
            host.confirm(L.t("Klima-Automatik einschalten?"),
                    L.t("Die Klimaanlage kann dann starten, auch wenn niemand im Wagen ist."), L.t("Einschalten"),
                    () -> climate("on", true));
            host.refresh();
        });
        int target = k.optInt("target");
        stepper(main, L.t("Wunschtemperatur"), target + " °C", target > 19, target < 28,
                step -> climate("target", target + step));
        int recommended = k.optInt("recommended");
        if (recommended > 0) line(main, L.t("Bei der Hitze sind {0} °C empfohlen.", recommended), R.color.warn);

        LinearLayout night = section(into, L.t("Nachtruhe und Lüfter"));
        hour(night, L.t("Nacht von"), k.optInt("night_from"), "night_from");
        hour(night, L.t("Nacht bis"), k.optInt("night_to"), "night_to");
        int quiet = k.optInt("night_level"), day = k.optInt("day_level");
        stepper(night, L.t("Höchste Stufe nachts"), String.valueOf(quiet), quiet > 1, quiet < 4,
                step -> climate("night_level", quiet + step));
        stepper(night, L.t("Höchste Stufe tags"), String.valueOf(day), day > 1, day < 4,
                step -> climate("day_level", day + step));
        toggle(night, L.t("Anlage hat eine Heizung"), k.optBoolean("heating"), now -> climate("heating", now));
    }

    private void hour(LinearLayout into, String label, int value, String key) {
        stepper(into, label, L.t("{0} Uhr", value), true, true, step -> climate(key, (value + step + 24) % 24));
    }

    // ------------------------------------------------------------- Bausteine

    private void put(String key, Object value) {
        host.command("PUT", "/api/charge", json(key, value));
    }

    private void climate(String key, Object value) {
        host.command("PUT", "/api/climate", json(key, value));
    }

    private void action(String action, Object... more) {
        Object[] pairs = new Object[more.length + 2];
        pairs[0] = "action";
        pairs[1] = action;
        System.arraycopy(more, 0, pairs, 2, more.length);
        host.command("POST", "/api/charge/action", json(pairs));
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

    private static String capital(String text) {
        return text.isEmpty() ? text : text.substring(0, 1).toUpperCase(L.locale()) + text.substring(1);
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

    private LinearLayout section(LinearLayout into, String title) {
        if (title != null) into.addView(Ui.text(a, title, 13, R.color.muted, true), Ui.wide(a, 16));
        return card(into);
    }

    private void line(LinearLayout into, String text, int color) {
        into.addView(Ui.text(a, text, 15, color, false), Ui.wide(a, 2));
    }

    private void toggle(LinearLayout into, String name, boolean on, Consumer<Boolean> changed) {
        Switch s = new Switch(a);
        s.setText(name);
        s.setTextSize(16);
        s.setTextColor(a.getColor(R.color.text));
        s.setMinHeight(dp(52));
        ColorStateList track = new ColorStateList(new int[][]{{android.R.attr.state_checked}, {}},
                new int[]{a.getColor(R.color.tint_text), a.getColor(R.color.muted)});
        s.setThumbTintList(track);
        s.setTrackTintList(track);
        s.setChecked(on);
        s.setOnCheckedChangeListener((v, now) -> changed.accept(now));
        into.addView(s, Ui.wide(a, 0));
    }

    /** Beschriftung, darunter Minus, Wert, Plus; auch bei grosser Schrift ohne Gedraenge. */
    private void stepper(LinearLayout into, String name, String value, boolean less, boolean more,
                         Consumer<Integer> step) {
        into.addView(Ui.text(a, name, 16, R.color.text, false), Ui.wide(a, 10));
        LinearLayout row = new LinearLayout(a);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.addView(round("−", L.t("{0} verringern", name), less, () -> step.accept(-1)),
                new LinearLayout.LayoutParams(dp(64), LinearLayout.LayoutParams.WRAP_CONTENT));
        TextView now = Ui.text(a, value, 20, R.color.text, true);
        now.setGravity(Gravity.CENTER);
        row.addView(now, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        row.addView(round("+", L.t("{0} erhöhen", name), more, () -> step.accept(1)),
                new LinearLayout.LayoutParams(dp(64), LinearLayout.LayoutParams.WRAP_CONTENT));
        into.addView(row, Ui.wide(a, 0));
    }

    private View round(String sign, String spoken, boolean enabled, Runnable run) {
        TextView button = Ui.button(a, sign, false, v -> run.run());
        button.setTextSize(24);
        button.setContentDescription(spoken);
        button.setEnabled(enabled);
        button.setAlpha(enabled ? 1f : 0.3f);
        return button;
    }
}
