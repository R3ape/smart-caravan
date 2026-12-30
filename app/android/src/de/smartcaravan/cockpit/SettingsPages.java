package de.smartcaravan.cockpit;

import android.app.Activity;
import android.content.res.ColorStateList;
import android.text.InputType;
import android.view.Gravity;
import android.view.View;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.Switch;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.util.Locale;
import java.util.function.Consumer;
import java.util.function.IntConsumer;

/**
 * Die Einstellungen des Displays, nach Themen. Jede Seite holt erst die aktuellen
 * Werte und baut sich dann auf; nach dem Speichern wird neu geladen. Routen und
 * Wertebereiche stehen in docs/HANDY-PROTOKOLL.md, Abschnitt 8.1.
 */
final class SettingsPages {
    static final String[] TOPICS = {"Anzeige", "Sensoren", "Gas", "Wasser und Waage",
            "Batterie und Strom", "Verbindungen", "System"};

    /** Was die Seiten von der Activity brauchen. */
    interface Host {
        /** Anfrage an das Display; Fehler zeigt die Activity selbst an, wenn failed null ist. */
        void api(String method, String path, JSONObject body, Consumer<JSONObject> done, Consumer<String> failed);
        void confirm(String title, String text, String label, Runnable action);
        void toast(String text);
        void saveFile(String name, String type, String content);
        String awningName();
        void awningName(int value);
    }

    private static final int[] MODULE_BITS = {1, 2, 4, 8, 16, 32, 64, 128, 256};
    private static final String[] PLACES = {"Norddeutschland", "Mitteldeutschland", "Süddeutschland", "Österreich",
            "Schweiz", "Niederlande / Belgien", "Dänemark", "Südschweden", "Südnorwegen", "Nordfrankreich",
            "Südfrankreich", "Nordspanien", "Südspanien", "Norditalien", "Süditalien", "Kroatien", "Slowenien",
            "Tschechien", "Polen", "Ungarn"};

    private final Activity a;
    private final Host host;
    private LinearLayout root;
    private Screens.Screen screen;
    /** Zaehlt jeden Seitenaufbau; verspaetete Antworten einer alten Seite verfallen. */
    private int generation;

    SettingsPages(Activity activity, Host host) {
        this.a = activity;
        this.host = host;
    }

    Screens.Screen build(int topic) {
        generation++;
        screen = new Screens.Screen(a);
        TextView title = Ui.text(a, TOPICS[topic], 28, R.color.text, true);
        title.setAccessibilityHeading(true);
        screen.root.addView(title, Ui.wide(a, 8));
        root = Ui.column(a);
        screen.root.addView(root);
        if (topic == 0) display();
        else if (topic == 1) sensors();
        else if (topic == 2) gas();
        else if (topic == 3) water();
        else if (topic == 4) power();
        else if (topic == 5) links();
        else system();
        return screen;
    }

    // ------------------------------------------------------------- Bausteine

    private int dp(int v) {
        return Ui.dp(a, v);
    }

    private LinearLayout section(LinearLayout into, String title) {
        if (title != null) into.addView(Ui.text(a, title, 13, R.color.muted, true), Ui.wide(a, 16));
        LinearLayout card = Ui.column(a);
        card.setBackground(Ui.round(a, a.getColor(R.color.surface), 18));
        card.setPadding(dp(16), dp(8), dp(16), dp(8));
        into.addView(card, Ui.wide(a, 8));
        return card;
    }

    private TextView note(LinearLayout into, String text) {
        TextView view = Ui.text(a, text, 13, R.color.muted, false);
        into.addView(view, Ui.wide(a, 6));
        return view;
    }

    private TextView value(LinearLayout into, String name, String text) {
        LinearLayout row = new LinearLayout(a);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setMinimumHeight(dp(40));
        row.addView(Ui.text(a, name, 16, R.color.text, false),
                new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        TextView view = Ui.text(a, text, 16, R.color.muted, false);
        view.setGravity(Gravity.END);
        row.addView(view);
        into.addView(row);
        return view;
    }

    private Switch toggle(LinearLayout into, String name, boolean on, Consumer<Boolean> changed) {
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
        return s;
    }

    /** Zeile mit aktuellem Wert; Antippen zeigt die Auswahl. */
    private void choice(LinearLayout into, String name, String[] options, int current, IntConsumer chosen) {
        String now = current >= 0 && current < options.length ? options[current] : "–";
        link(into, name, now, () -> {
            Sheet sheet = new Sheet(a, name, null);
            for (int i = 0; i < options.length; i++) {
                final int index = i;
                sheet.row(sheet.body, options[i], i == current ? "Ausgewählt" : null, null, () -> {
                    sheet.dismiss();
                    if (index != current) chosen.accept(index);
                });
            }
            sheet.cancel("Abbrechen").show();
        });
    }

    private void link(LinearLayout into, String name, String detail, Runnable run) {
        LinearLayout row = new LinearLayout(a);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setMinimumHeight(dp(56));
        row.setBackground(Ui.pressable(a, 0, 12));
        LinearLayout words = Ui.column(a);
        words.addView(Ui.text(a, name, 16, R.color.text, false));
        if (detail != null) words.addView(Ui.text(a, detail, 13, R.color.muted, false));
        row.addView(words, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        row.addView(Ui.text(a, "›", 22, R.color.muted, false));
        row.setFocusable(true);
        row.setOnClickListener(v -> run.run());
        into.addView(row);
    }

    private EditText field(LinearLayout into, String label, String value, int type) {
        into.addView(Ui.text(a, label, 13, R.color.muted, true), Ui.wide(a, 10));
        EditText input = new EditText(a);
        input.setContentDescription(label);
        input.setSingleLine(true);
        input.setInputType(type);
        input.setText(value);
        input.setTextSize(17);
        input.setTextColor(a.getColor(R.color.text));
        input.setBackground(Ui.round(a, a.getColor(R.color.field), 14));
        input.setPadding(dp(16), dp(12), dp(16), dp(12));
        into.addView(input, Ui.wide(a, 4));
        return input;
    }

    private EditText number(LinearLayout into, String label, String value) {
        return field(into, label, value, InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_FLAG_DECIMAL
                | InputType.TYPE_NUMBER_FLAG_SIGNED);
    }

    private void button(LinearLayout into, String label, boolean primary, Runnable run) {
        into.addView(Ui.button(a, label, primary, v -> run.run()), Ui.wide(a, 8));
    }

    /** Zahl aus einem Feld; Komma ist erlaubt. NaN mit Hinweis am Feld, wenn ausserhalb. */
    private static double read(EditText input, double min, double max) {
        double v;
        try {
            v = Double.parseDouble(input.getText().toString().trim().replace(',', '.'));
        } catch (NumberFormatException e) {
            v = Double.NaN;
        }
        if (Double.isNaN(v) || v < min || v > max) {
            input.setError(plain(min) + " bis " + plain(max));
            return Double.NaN;
        }
        return v;
    }

    private static String plain(double v) {
        if (Double.isNaN(v)) return "";
        if (v == Math.rint(v)) return String.valueOf((long) v);
        return String.format(Locale.GERMANY, "%.2f", v);
    }

    private static JSONObject json(Object... pairs) {
        JSONObject o = new JSONObject();
        try {
            for (int i = 0; i + 1 < pairs.length; i += 2) {
                o.put((String) pairs[i], pairs[i + 1] == null ? JSONObject.NULL : pairs[i + 1]);
            }
        } catch (JSONException e) {
            throw new IllegalArgumentException(e);
        }
        return o;
    }

    // ------------------------------------------------------- Laden und Speichern

    /** Holt nacheinander alle Pfade und baut dann die Seite. */
    private void load(Consumer<JSONObject[]> render, String... paths) {
        root.removeAllViews();
        note(root, "Lade …");
        fetch(generation, paths, new JSONObject[paths.length], 0, render);
    }

    private void fetch(int mine, String[] paths, JSONObject[] into, int i, Consumer<JSONObject[]> render) {
        if (i == paths.length) {
            root.removeAllViews();
            render.accept(into);
            return;
        }
        host.api("GET", paths[i], null, answer -> {
            if (mine != generation) return;
            into[i] = answer;
            fetch(mine, paths, into, i + 1, render);
        }, problem -> {
            if (mine != generation) return;
            root.removeAllViews();
            note(root, problem);
            button(root, "Erneut versuchen", true, () -> load(render, paths));
        });
    }

    private void put(String path, JSONObject body, String done, Runnable after) {
        send("PUT", path, body, done, after);
    }

    private void send(String method, String path, JSONObject body, String done, Runnable after) {
        int mine = generation;
        host.api(method, path, body, answer -> {
            if (done != null) host.toast(done);
            if (mine == generation && after != null) after.run();
        }, null);
    }

    /** Wiederholt eine Abfrage, bis die Suche am Display fertig ist. */
    private void await(String path, int tries, Consumer<JSONObject> done) {
        int mine = generation;
        root.postDelayed(() -> {
            if (mine != generation) return;
            host.api("GET", path, null, answer -> {
                if (mine != generation) return;
                if (answer.optBoolean("scanning") && tries < 15) await(path, tries + 1, done);
                else done.accept(answer);
            }, problem -> {
                if (mine == generation) host.toast(problem);
            });
        }, 1400);
    }

    // ----------------------------------------------------------------- Anzeige

    private void display() {
        load(r -> {
            JSONObject config = r[0], dim = r[1];
            Runnable again = () -> build2(this::display);
            LinearLayout light = section(root, "Helligkeit");
            int brightness = dim.optInt("brightness", config.optInt("brightness", 80));
            TextView shown = value(light, "Tag", brightness + " %");
            SeekBar slider = new SeekBar(a);
            slider.setMin(6);
            slider.setMax(100);
            slider.setProgress(brightness);
            slider.setContentDescription("Helligkeit");
            slider.setMinimumHeight(dp(44));
            slider.setProgressTintList(ColorStateList.valueOf(a.getColor(R.color.tint_text)));
            slider.setThumbTintList(ColorStateList.valueOf(a.getColor(R.color.tint_text)));
            slider.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                public void onProgressChanged(SeekBar bar, int progress, boolean user) {
                    shown.setText(progress + " %");
                }

                public void onStartTrackingTouch(SeekBar bar) {
                }

                public void onStopTrackingTouch(SeekBar bar) {
                    put("/api/config/brightness", json("value", bar.getProgress()), null, null);
                }
            });
            light.addView(slider, Ui.wide(a, 0));

            LinearLayout night = section(root, "Automatisch abdunkeln");
            toggle(night, "Nachts abdunkeln", dim.optBoolean("auto"),
                    on -> put("/api/config/dimming", json("auto", on), "Gespeichert", again));
            if (dim.optBoolean("auto")) {
                String[] levels = {"10 %", "20 %", "30 %", "40 %", "50 %", "60 %"};
                choice(night, "Helligkeit nachts", levels, dim.optInt("night_pct", 20) / 10 - 1,
                        i -> put("/api/config/dimming", json("night_pct", (i + 1) * 10), "Gespeichert", again));
                toggle(night, "Nach Sonnenstand", dim.optBoolean("sun"),
                        on -> put("/api/config/dimming", json("sun", on), "Gespeichert", again));
                if (dim.optBoolean("sun")) {
                    choice(night, "Gegend", PLACES, dim.optInt("place", 1),
                            i -> put("/api/config/dimming", json("place", i), "Gespeichert", again));
                    String[] offsets = {"0 min", "15 min", "30 min", "45 min", "60 min"};
                    choice(night, "Versatz zur Dämmerung", offsets, dim.optInt("offset_min") / 15,
                            i -> put("/api/config/dimming", json("offset_min", i * 15), "Gespeichert", again));
                } else {
                    String[] times = new String[48];
                    for (int i = 0; i < 48; i++) {
                        times[i] = String.format(Locale.GERMANY, "%02d:%02d Uhr", i / 2, i % 2 * 30);
                    }
                    choice(night, "Beginn", times, dim.optInt("start_min") / 30,
                            i -> put("/api/config/dimming", json("start_min", i * 30), "Gespeichert", again));
                    choice(night, "Ende", times, dim.optInt("end_min") / 30,
                            i -> put("/api/config/dimming", json("end_min", i * 30), "Gespeichert", again));
                }
            }

            LinearLayout names = section(root, "Sprache und Namen");
            choice(names, "Sprache am Display", new String[]{"Deutsch", "English", "Nederlands"},
                    config.optInt("lang"), i -> restart("/api/config/language", i, () -> { }));
            choice(names, "Zweiter Temperaturfühler heißt", new String[]{"Innen 2", "Vorzelt"},
                    config.optInt("awning_label"),
                    i -> restart("/api/config/awning_label", i, () -> host.awningName(i)));
            note(names, "Beides startet das Display neu.");
        }, "/api/config", "/api/config/dimming");
    }

    private void restart(String path, int value, Runnable after) {
        host.confirm("Display neu starten", "Das Display übernimmt die Änderung und startet neu. "
                        + "Die App verbindet sich danach von selbst wieder.", "Ändern und neu starten",
                () -> put(path, json("value", value), "Das Display startet neu", after));
    }

    /** Baut dieselbe Seite neu auf, damit sie die gespeicherten Werte zeigt. */
    private void build2(Runnable page) {
        generation++;
        page.run();
    }

    // ---------------------------------------------------------------- Sensoren

    private void sensors() {
        load(r -> {
            JSONObject config = r[0], altitude = r[1];
            Runnable again = () -> build2(this::sensors);

            LinearLayout inner = section(root, "Innen 1 mit dem Fühler am Display");
            int mode = config.optInt("inside_mode");
            choice(inner, "Quelle für Innen 1", new String[]{"Nur Sensor-Box", "Mittelwert beider",
                    "Nur Display-Fühler"}, mode, i -> put("/api/config/inside", json("mode", i), "Gespeichert", again));
            TextView state = note(inner, "");
            screen.update = t -> {
                JSONObject c = t == null ? null : t.optJSONObject("climate");
                if (mode == 0) state.setText("Der Fühler am Display wird nicht gelesen.");
                else if (c == null) state.setText("Warte auf das Display …");
                else if (!c.optBoolean("display_ok")) {
                    state.setText("Kein Fühler am Display gefunden: Kabel, Anschluss und Adresse 0x76 oder 0x77 prüfen.");
                } else {
                    state.setText((c.optInt("display_type") == 2 ? "BME280" : "BMP280 ohne Luftfeuchte") + " · "
                            + Screens.fmt(c.optDouble("inside_display"), 1, "°C"));
                }
            };

            LinearLayout modules = section(root, "Module");
            String second = host.awningName();
            String[] labels = {"Innen 1", "Außentemperatur", second, "Frischwassertank", "Wasserwaage",
                    "JBD-BMS", "Victron", "Landstrom", "Gaswaage"};
            int[] mask = {config.optInt("modules_mask", 511)};
            for (int i = 0; i < labels.length; i++) {
                final int bit = MODULE_BITS[i];
                toggle(modules, labels[i], (mask[0] & bit) != 0, on -> {
                    mask[0] = on ? mask[0] | bit : mask[0] & ~bit;
                    put("/api/config/modules", json("mask", mask[0]), null, null);
                });
            }

            LinearLayout height = section(root, "Höhe über dem Meer");
            EditText meters = number(height, "Meter",
                    altitude.isNull("meters") ? "" : String.valueOf(altitude.optInt("meters")));
            note(height, "Damit rechnet das Display den Luftdruck auf Meereshöhe um. Leer löscht die Höhe.");
            button(height, "Höhe speichern", true, () -> {
                if (meters.getText().toString().trim().isEmpty()) {
                    put("/api/config/altitude", json("meters", null), "Höhe gelöscht", again);
                    return;
                }
                double v = read(meters, -400, 5000);
                if (!Double.isNaN(v)) put("/api/config/altitude", json("meters", (int) Math.round(v)), "Gespeichert", again);
            });

            LinearLayout demo = section(root, "Test");
            toggle(demo, "Demo-Daten", config.optBoolean("demo"),
                    on -> put("/api/config/demo", json("enabled", on), "Gespeichert", null));
            note(demo, "Testwerte statt Messwerten; das BMS bleibt echt.");
        }, "/api/config", "/api/config/altitude");
    }

    // --------------------------------------------------------------------- Gas

    private static final String[] SOURCES = {"off", "hx711", "mopeka", "senso4s"};

    private void gas() {
        load(r -> {
            JSONObject config = r[0], t = r[1];
            JSONObject g = t.optJSONObject("gas");
            if (g == null) g = new JSONObject();
            Runnable again = () -> build2(this::gas);
            String source = g.optString("source", config.optString("gas_source", "off"));

            LinearLayout pick = section(root, "Messung");
            int current = 0;
            for (int i = 0; i < SOURCES.length; i++) if (SOURCES[i].equals(source)) current = i;
            choice(pick, "Quelle", new String[]{"Aus", "Waage", "Mopeka (Funk)", "Senso4s (Funk)"}, current,
                    i -> host.api("PUT", "/api/gas/source", json("source", SOURCES[i]),
                            ok -> again.run(), problem -> {
                                host.toast("Gespeichert, die Sensor-Box übernimmt es beim Verbinden.");
                                again.run();
                            }));
            if (source.equals("mopeka") || source.equals("senso4s")) {
                choice(pick, "Gelesen von", new String[]{"Sensor-Box", "Display"},
                        "display".equals(g.optString("reader")) ? 1 : 0,
                        i -> put("/api/gas/reader", json("reader", i == 1 ? "display" : "sensorbox"),
                                "Gespeichert", again));
            }
            TextView now = value(pick, "Aktuell", "–");
            if (source.equals("hx711")) scale(again);
            else if (source.equals("mopeka")) mopeka(g.optJSONObject("mopeka"), now, again);
            else if (source.equals("senso4s")) senso(g.optJSONObject("senso4s"), now);
            else screen.update = x -> now.setText("aus");
            if (source.equals("hx711")) screen.update = x -> now.setText(gasNow(x));
        }, "/api/config", "/api/telemetry");
    }

    private static String gasNow(JSONObject t) {
        JSONObject g = t == null ? null : t.optJSONObject("gas");
        if (g == null || !g.optBoolean("kg_known")) return "kein Messwert";
        return Screens.fmt(g.optDouble("kg"), 1, "kg") + " · " + Screens.fmt(g.optDouble("percent"), 0, "%");
    }

    private void scale(Runnable again) {
        LinearLayout card = section(root, "Waage");
        button(card, "Waage leeren (Tara)", false, () -> host.confirm("Tara setzen",
                "Die Flasche muss von der Waage genommen sein.", "Tara setzen",
                () -> send("POST", "/api/gas/tare", null, "Tara gesetzt", null)));
        EditText tare = number(card, "Leergewicht der Flasche (kg)", "");
        int[] size = {11};
        TextView[] picked = new TextView[1];
        picked[0] = Ui.button(a, "Flaschengröße: 11 kg", false, v -> {
            size[0] = size[0] == 11 ? 5 : 11;
            picked[0].setText("Flaschengröße: " + size[0] + " kg");
        });
        card.addView(picked[0], Ui.wide(a, 4));
        button(card, "Gasflasche speichern", true, () -> {
            double kg = read(tare, 0.1, 60);
            if (!Double.isNaN(kg)) {
                put("/api/gas/bottle", json("tare_kg", kg, "capacity_kg", size[0]), "Gespeichert", again);
            }
        });
    }

    private void mopeka(JSONObject m, TextView now, Runnable again) {
        LinearLayout card = section(root, "Mopeka");
        TextView height = value(card, "Füllhöhe", "–"), temp = value(card, "Temperatur", "–"),
                battery = value(card, "Sensorbatterie", "–"), quality = value(card, "Qualität", "–");
        screen.update = t -> {
            now.setText(gasNow(t));
            JSONObject g = t == null ? null : t.optJSONObject("gas");
            JSONObject x = g == null ? null : g.optJSONObject("mopeka");
            if (x == null) return;
            boolean seen = x.optBoolean("seen");
            height.setText(x.optBoolean("valid") ? Screens.fmt(x.optDouble("height_mm"), 0, "mm")
                    : !x.optBoolean("paired") ? "kein Sensor gewählt" : seen ? "keine gültige Messung" : "noch kein Paket");
            temp.setText(seen ? x.optInt("temp_c") + " °C" : "–");
            battery.setText(seen ? Screens.fmt(x.optDouble("battery_v"), 2, "V") : "–");
            quality.setText(seen ? x.optInt("quality") + " von 3" : "–");
        };
        if (m == null) {
            note(card, "Die Werte erscheinen, sobald Sensor-Box oder Display einen Bericht geliefert haben. "
                    + "Den Sensor wählst du unter Verbindungen.");
            return;
        }
        EditText fill = number(card, "Füllgewicht (kg)", m.optDouble("fill_kg") > 0 ? plain(m.optDouble("fill_kg")) : "");
        EditText empty = number(card, "Höhe leer (mm)", plain((double) Math.round(m.optDouble("empty_mm", 0))));
        EditText full = number(card, "Höhe voll (mm)", plain((double) Math.round(m.optDouble("full_mm", 0))));
        JSONArray profiles = m.optJSONArray("profiles");
        for (int kg : new int[]{5, 11}) {
            button(card, "Werte für " + kg + "-kg-Flasche eintragen", false, () -> {
                fill.setText(String.valueOf(kg));
                for (int i = 0; profiles != null && i < profiles.length(); i++) {
                    JSONObject p = profiles.optJSONObject(i);
                    if (p == null || p.optInt("kg") != kg) continue;
                    empty.setText(String.valueOf(Math.round(p.optDouble("empty_mm"))));
                    full.setText(String.valueOf(Math.round(p.optDouble("full_mm"))));
                    host.toast(p.optBoolean("learned") ? "Gemerkte Werte, mit Speichern übernehmen"
                            : "Grobe Startwerte, mit Leer und Voll nachstellen");
                }
            });
        }
        button(card, "Jetzt als LEER merken", false, () -> mark("empty", again));
        button(card, "Jetzt als VOLL merken", false, () -> mark("full", again));
        button(card, "Speichern", true, () -> {
            double f = read(fill, 0.5, 60), e = read(empty, 0, 2000), v = read(full, 0, 2000);
            if (Double.isNaN(f) || Double.isNaN(e) || Double.isNaN(v)) return;
            if (!(e == 0 && v == 0) && v <= e + 1) {
                full.setError("Voll muss höher als leer liegen");
                return;
            }
            put("/api/gas/mopeka", json("fill_kg", f, "empty_mm", e, "full_mm", v), "Gespeichert", again);
        });
    }

    private void mark(String point, Runnable again) {
        host.confirm(point.equals("empty") ? "Als leer merken" : "Als voll merken",
                "Die aktuelle Füllhöhe wird übernommen.", "Merken",
                () -> send("POST", "/api/gas/mark", json("point", point), "Höhe gespeichert", again));
    }

    private static String sensorState(String status) {
        switch (status) {
            case "ok": return "in Ordnung";
            case "not_ready": return "Nullabgleich fehlt";
            case "battery_empty": return "Batterie leer";
            case "setup_error": return "Einrichtungsfehler";
            case "startup": return "startet";
            default: return "unbekannt";
        }
    }

    private static final String[] RESULTS = {"", "Fertig", "Sensor nicht gehört: näher heran oder warten",
            "Kein freier Funkplatz: gleich noch einmal", "Verbindung fehlgeschlagen: ist die Hersteller-App noch verbunden?",
            "Sensor antwortet nicht wie ein Senso4s", "Sensor hat die Änderung abgelehnt",
            "Keine Antwort vom Nullabgleich", "Nullabgleich nicht erfolgreich (Flasche noch auf der Waage?)",
            "Fehlgeschlagen"};

    private void senso(JSONObject s, TextView now) {
        LinearLayout card = section(root, "Senso4s");
        TextView level = value(card, "Füllstand", "–"), battery = value(card, "Sensorbatterie", "–"),
                state = value(card, "Zustand", "–"), warn = value(card, "Warnung", "–");
        TextView result = note(card, "");
        int[] seen = {-1};
        screen.update = t -> {
            now.setText(gasNow(t));
            JSONObject g = t == null ? null : t.optJSONObject("gas");
            JSONObject x = g == null ? null : g.optJSONObject("senso4s");
            if (x == null) return;
            boolean heard = x.optBoolean("seen");
            level.setText(x.optBoolean("valid") ? Screens.fmt(g.optDouble("percent"), 0, "%")
                    : !x.optBoolean("paired") ? "kein Sensor gewählt" : heard ? "keine gültige Messung" : "noch nicht abgefragt");
            int pct = x.optInt("battery_pct", -1);
            battery.setText(heard && pct >= 0 ? pct + " %" : "–");
            state.setText(heard ? sensorState(x.optString("status")) : "–");
            int w = x.optInt("warn");
            String text = ((w & 1) != 0 ? "Temperatur " : "") + ((w & 2) != 0 ? "Neigung " : "")
                    + ((w & 4) != 0 ? "Bewegung" : "");
            warn.setText(!heard ? "–" : text.isEmpty() ? "keine" : text.trim());
            JSONObject op = x.optJSONObject("op");
            if (op != null) {
                if (seen[0] >= 0 && op.optInt("seq") != seen[0] && !op.optBoolean("busy")) {
                    int code = op.optInt("code");
                    result.setText(code > 0 && code < RESULTS.length ? RESULTS[code] : "");
                }
                seen[0] = op.optInt("seq");
            }
        };
        boolean known = s != null && s.optBoolean("config_known");
        EditText empty = number(card, "Leergewicht der Flasche (kg)", known ? plain(s.optDouble("empty_kg")) : "");
        EditText capacity = number(card, "Gasmenge (kg)", known ? plain(s.optDouble("capacity_kg")) : "");
        String[] uses = {"BBQ", "Camping", "Caravanning", "Heizung", "Haushalt"};
        int[] usage = {s == null || s.optInt("usage") < 1 ? 2 : s.optInt("usage")};
        TextView[] picked = new TextView[1];
        picked[0] = Ui.button(a, "Nutzung: " + uses[Math.min(usage[0], 5) - 1], false, v -> {
            usage[0] = usage[0] % 5 + 1;
            // Caravanning kann nur der Senso4s Plus.
            if (usage[0] == 3 && s != null && s.optBoolean("seen") && !s.optBoolean("plus")) usage[0] = 4;
            picked[0].setText("Nutzung: " + uses[usage[0] - 1]);
        });
        card.addView(picked[0], Ui.wide(a, 4));
        button(card, "Vom Sensor lesen", false, () -> action(json("action", "read")));
        button(card, "Auf Sensor schreiben", true, () -> {
            double e = read(empty, 3, 45), c = read(capacity, 0.5, 30);
            if (Double.isNaN(e) || Double.isNaN(c)) return;
            action(json("action", "write", "empty_kg", e, "capacity_kg", c, "usage", usage[0]));
        });
        button(card, "Nullabgleich", false, () -> host.confirm("Nullabgleich",
                "Ist die Flasche von der Waage genommen?", "Abgleichen", () -> action(json("action", "zero"))));
    }

    private void action(JSONObject body) {
        put("/api/gas/senso4s", body, "Wird an den Sensor gesendet …", null);
    }

    // ---------------------------------------------------------- Wasser und Waage

    private void water() {
        load(r -> {
            JSONObject c = r[0];
            Runnable again = () -> build2(this::water);
            LinearLayout tank = section(root, "Frischwassertank");
            TextView distance = value(tank, "Gemessener Abstand", "–");
            double[] last = {Double.NaN};
            screen.update = t -> {
                last[0] = Screens.num(t, "water", "distance_mm");
                distance.setText(last[0] > 0 ? Screens.fmt(last[0], 0, "mm") : "–");
            };
            EditText empty = number(tank, "Abstand bei leerem Tank (mm)",
                    String.valueOf(Math.round(c.optDouble("tank_empty_mm", 0))));
            button(tank, "Aktuellen Abstand als leer eintragen", false, () -> take(empty, last[0]));
            EditText full = number(tank, "Abstand bei vollem Tank (mm)",
                    String.valueOf(Math.round(c.optDouble("tank_full_mm", 0))));
            button(tank, "Aktuellen Abstand als voll eintragen", false, () -> take(full, last[0]));
            EditText capacity = number(tank, "Tankvolumen (Liter)",
                    String.valueOf(Math.round(c.optDouble("tank_capacity_l", 120))));
            button(tank, "Tank speichern", true, () -> {
                double e = read(empty, 1, 5000), f = read(full, 1, 5000), l = read(capacity, 5, 1000);
                if (Double.isNaN(e) || Double.isNaN(f) || Double.isNaN(l)) return;
                put("/api/config/calibration", json("tank", json("emptyMm", e, "fullMm", f, "capacityL", l)),
                        "Gespeichert", again);
            });

            LinearLayout level = section(root, "Fahrzeugmaße für die Wasserwaage");
            EditText width = number(level, "Spurweite (mm)",
                    String.valueOf(Math.round(c.optDouble("vehicle_width_mm", 2300))));
            EditText length = number(level, "Achse bis Stützrad (mm)",
                    String.valueOf(Math.round(c.optDouble("vehicle_length_mm", 7600))));
            button(level, "Maße speichern", true, () -> {
                double w = read(width, 1000, 4000), l = read(length, 1000, 20000);
                if (Double.isNaN(w) || Double.isNaN(l)) return;
                put("/api/config/calibration", json("level", json("widthMm", w, "lengthMm", l)), "Gespeichert", again);
            });
            button(level, "Aktuelle Position als Nullpunkt", false, () -> host.confirm("Nullpunkt setzen",
                    "Die aktuelle Lage des Wagens wird als waagerecht gespeichert.", "Speichern",
                    () -> send("POST", "/api/level/zero", null, "Nullpunkt gespeichert", null)));
        }, "/api/config");
    }

    private void take(EditText into, double distance) {
        if (distance > 0) into.setText(String.valueOf(Math.round(distance)));
        else host.toast("Kein Abstand gemessen");
    }

    // ------------------------------------------------------- Batterie und Strom

    private void power() {
        load(r -> {
            JSONObject c = r[0];
            Runnable again = () -> build2(this::power);
            LinearLayout battery = section(root, "Batterie");
            EditText ah = number(battery, "Nennkapazität (Ah), falls das BMS keine liefert",
                    String.valueOf(Math.round(c.optDouble("battery_capacity_ah", 100))));
            EditText reserve = number(battery, "Reserve (%), bei der die Restlaufzeit endet",
                    String.valueOf(c.optInt("battery_reserve_pct", 20)));
            button(battery, "Speichern", true, () -> {
                double x = read(ah, 1, 2000), y = read(reserve, 0, 80);
                if (Double.isNaN(x) || Double.isNaN(y)) return;
                put("/api/config/battery", json("capacity_ah", x, "reserve_pct", (int) y), "Gespeichert", again);
            });

            LinearLayout price = section(root, "Strompreis");
            EditText euro = number(price, "Euro je kWh", plain(c.optDouble("energy_price", 0)));
            button(price, "Speichern", true, () -> {
                double x = read(euro, 0, 10);
                if (!Double.isNaN(x)) put("/api/config/energy", json("price", x), "Gespeichert", again);
            });

            LinearLayout shelly = section(root, "Landstrom (Shelly)");
            TextView status = value(shelly, "Status", "–");
            screen.update = t -> {
                JSONObject s = t == null ? null : t.optJSONObject("shore");
                if (s == null) return;
                status.setText(s.optBoolean("online") ? Screens.fmt(s.optDouble("power"), 0, "W")
                        : s.optBoolean("configured") ? "nicht erreichbar" : "kein Gerät");
            };
            EditText address = field(shelly, "Adresse des Shelly", c.optString("shelly_host"),
                    InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
            button(shelly, "Automatisch suchen", false, () -> {
                host.toast("Suche läuft …");
                send("POST", "/api/shelly/detect", null, null, () -> await("/api/shelly/detect", 0, found -> {
                    host.toast(found.optBoolean("found") ? "Gefunden: " + found.optString("host") : "Kein Shelly gefunden");
                    if (found.optBoolean("found")) again.run();
                }));
            });
            button(shelly, "Adresse speichern", true, () -> put("/api/config/shelly",
                    json("host", address.getText().toString().trim()), "Gespeichert", again));
        }, "/api/config");
    }

    // ------------------------------------------------------------ Verbindungen

    private static final String[] ROLE_NAMES = {"Batterie (BMS)", "Victron Solar", "Mopeka", "Senso4s"};
    private static final int[] ROLES = {0, 1, 3, 4};
    private static final String[] SELECTED = {"selected_bms", "selected_victron", "selected_mopeka", "selected_senso4s"};

    private void links() {
        load(r -> {
            JSONObject config = r[0], network = r[1], found = r[2], ap = r[3];
            Runnable again = () -> build2(this::links);

            LinearLayout box = section(root, "Sensor-Box");
            value(box, "Gewählt", config.optString("sensor_mac").isEmpty() ? "keine" : config.optString("sensor_mac"));
            LinearLayout boxes = Ui.column(a);
            button(box, "Sensor-Box suchen", false, () -> {
                list(boxes, "Suche läuft …");
                send("POST", "/api/ble/scan", null, null, () -> await("/api/ble/scan", 0, answer -> {
                    boxes.removeAllViews();
                    JSONArray devices = answer.optJSONArray("devices");
                    for (int i = 0; devices != null && i < devices.length(); i++) {
                        JSONObject d = devices.optJSONObject(i);
                        String mac = d.optString("mac");
                        link(boxes, name(d), mac + (d.optBoolean("active") ? " · gekoppelt" : ""),
                                () -> put("/api/ble/select", json("mac", mac), "Gekoppelt", again));
                    }
                    if (boxes.getChildCount() == 0) list(boxes, "Keine Sensor-Box gefunden.");
                }));
            });
            box.addView(boxes);

            LinearLayout gear = section(root, "Zubehör");
            for (int i = 0; i < ROLES.length; i++) {
                final int role = ROLES[i];
                String selected = found.optString(SELECTED[i]);
                LinearLayout results = Ui.column(a);
                link(gear, ROLE_NAMES[i], selected.isEmpty() ? "Nicht gewählt, antippen zum Suchen" : selected, () -> {
                    list(results, "Suche läuft …");
                    send("POST", "/api/device/scan", json("role", role), null,
                            () -> await("/api/device/scan", 0, answer -> devices(results, answer, role, again)));
                });
                gear.addView(results);
                if (!selected.isEmpty()) {
                    button(gear, ROLE_NAMES[i] + " entfernen", false, () -> host.confirm("Zuordnung entfernen",
                            ROLE_NAMES[selectedIndex(role)] + " wird nicht mehr abgefragt.", "Entfernen",
                            () -> put("/api/device/clear", json("role", role), "Entfernt", again)));
                }
            }

            LinearLayout victron = section(root, "Victron");
            choice(victron, "Datenquelle", new String[]{"Auto", "VE.Direct", "Bluetooth"}, config.optInt("victron_prio"),
                    i -> put("/api/config/victron_prio", json("prio", i), "Gespeichert", again));
            EditText key = field(victron, "Schlüssel (32 Zeichen)", "", InputType.TYPE_CLASS_TEXT
                    | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS | InputType.TYPE_TEXT_VARIATION_PASSWORD);
            button(victron, "Schlüssel speichern", true, () -> {
                String hex = key.getText().toString().trim();
                if (!hex.matches("[0-9a-fA-F]{32}")) {
                    key.setError("32 Zeichen, nur 0-9 und a-f");
                    return;
                }
                put("/api/victron", json("key", hex), "Schlüssel gespeichert", again);
            });

            LinearLayout home = section(root, "Heim-WLAN des Displays");
            boolean online = network.optBoolean("sta_connected");
            value(home, "Status", online ? network.optString("sta_ssid", "verbunden") : "nicht verbunden");
            LinearLayout nets = Ui.column(a);
            button(home, "WLAN suchen", false, () -> {
                list(nets, "Suche läuft …");
                host.api("GET", "/api/wifi/scan", null, first -> {
                    if (first.optBoolean("scanning")) await("/api/wifi/scan", 0, x -> networks(nets, x, again));
                    else networks(nets, first, again);
                }, problem -> list(nets, problem));
            });
            home.addView(nets);
            if (online) {
                button(home, "Heim-WLAN trennen", false, () -> host.confirm("Heim-WLAN entfernen",
                        "Das eigene WLAN des Displays bleibt aktiv.", "Entfernen",
                        () -> put("/api/wifi/disconnect", new JSONObject(), "Entfernt", again)));
            }

            LinearLayout own = section(root, "Eigenes WLAN des Displays");
            EditText ssid = field(own, "Name", ap.optString("ssid"),
                    InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
            EditText pass = field(own, "Neues Passwort (leer lässt es unverändert)", "", InputType.TYPE_CLASS_TEXT
                    | InputType.TYPE_TEXT_VARIATION_PASSWORD);
            note(own, "Danach musst du in der App das Caravan-WLAN neu wählen. Bluetooth bleibt verbunden.");
            button(own, "WLAN ändern", true, () -> {
                String name = ssid.getText().toString().trim(), secret = pass.getText().toString();
                if (name.isEmpty() || name.length() > 32) {
                    ssid.setError("1 bis 32 Zeichen");
                    return;
                }
                if (!secret.isEmpty() && (secret.length() < 8 || secret.length() > 63)) {
                    pass.setError("8 bis 63 Zeichen");
                    return;
                }
                JSONObject body = secret.isEmpty() ? json("ssid", name) : json("ssid", name, "password", secret);
                host.confirm("WLAN des Displays ändern", "Alle Geräte im WLAN werden kurz getrennt.", "Ändern",
                        () -> put("/api/config/ap", body, "Gespeichert", again));
            });
        }, "/api/config", "/api/network", "/api/device/scan", "/api/config/ap");
    }

    private static int selectedIndex(int role) {
        for (int i = 0; i < ROLES.length; i++) if (ROLES[i] == role) return i;
        return 0;
    }

    private static String name(JSONObject device) {
        String name = device.optString("name");
        return name.isEmpty() ? "(ohne Name)" : name;
    }

    private void list(LinearLayout into, String text) {
        into.removeAllViews();
        note(into, text);
    }

    private void devices(LinearLayout into, JSONObject answer, int role, Runnable again) {
        into.removeAllViews();
        JSONArray devices = answer.optJSONArray("devices");
        for (int i = 0; devices != null && i < devices.length(); i++) {
            JSONObject d = devices.optJSONObject(i);
            if (d.optInt("role") != role) continue;
            String mac = d.optString("mac");
            link(into, name(d), mac + " · " + d.optInt("rssi") + " dBm",
                    () -> put("/api/device/select", json("role", role, "mac", mac), "Gekoppelt", again));
        }
        if (into.getChildCount() == 0) list(into, "Nichts gefunden.");
    }

    private void networks(LinearLayout into, JSONObject answer, Runnable again) {
        into.removeAllViews();
        JSONArray networks = answer.optJSONArray("networks");
        for (int i = 0; networks != null && i < networks.length(); i++) {
            JSONObject n = networks.optJSONObject(i);
            String ssid = n.optString("ssid");
            boolean open = n.optBoolean("open");
            link(into, ssid, n.optInt("rssi") + " dBm" + (open ? " · offen" : ""), () -> {
                Sheet sheet = new Sheet(a, ssid, "Das Display verbindet sich mit diesem WLAN.");
                EditText pass = open ? null : sheet.field("Passwort", "", true);
                if (pass != null) sheet.showPassword(pass);
                sheet.primary("Verbinden", () -> {
                    sheet.dismiss();
                    put("/api/wifi/connect", json("ssid", ssid, "password", pass == null ? "" : pass.getText().toString()),
                            "Display verbindet sich …", () -> root.postDelayed(again, 4000));
                }).cancel("Abbrechen").show();
            });
        }
        if (into.getChildCount() == 0) list(into, "Keine Netze gefunden.");
    }

    // ------------------------------------------------------------------ System

    private void system() {
        load(r -> {
            JSONObject s = r[0], status = r[1], logging = r[2];
            LinearLayout info = section(root, "Display");
            value(info, "Firmware Display", s.optString("firmware", "–"));
            value(info, "Firmware Sensor-Box", s.optString("sensor_firmware").isEmpty() ? "–" : s.optString("sensor_firmware"));
            value(info, "Läuft seit", s.optLong("uptime_ms") / 60000 + " min");
            value(info, "Freier Speicher", s.optLong("heap_free") / 1024 + " KB");

            LinearLayout modules = section(root, "Modulstatus");
            JSONArray list = status.optJSONArray("modules");
            for (int i = 0; list != null && i < list.length(); i++) {
                JSONObject m = list.optJSONObject(i);
                boolean enabled = m.optBoolean("enabled", true);
                // Die Firmware nennt den zweiten Fuehler hier immer "Vorzelt".
                String name = m.optString("name");
                value(modules, name.equals("Vorzelttemperatur") ? host.awningName() : name, enabled ? m.optString("state") : "deaktiviert");
                String message = m.optString("message");
                if (enabled && !message.equals(m.optString("state")) && !message.equals("OK")) note(modules, message);
            }

            LinearLayout tools = section(root, "Werkzeuge");
            button(tools, "Uhrzeit vom Handy übernehmen", false, () -> put("/api/time",
                    json("epoch", System.currentTimeMillis() / 1000), "Uhr gestellt", null));
            toggle(tools, "Messwerte auf SD-Karte protokollieren", logging.optBoolean("enabled"),
                    on -> put("/api/logging", json("enabled", on), "Gespeichert", null));
            button(tools, "Sicherung der Einstellungen speichern", true,
                    () -> host.api("GET", "/api/backup", null,
                            backup -> host.saveFile("caravan-einstellungen.json", "application/json", backup.toString()),
                            null));
            note(tools, "Das Passwort der Weboberfläche setzt du nur am Display.");
        }, "/api/system", "/api/status", "/api/logging");
    }
}
