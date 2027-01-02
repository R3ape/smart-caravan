package de.smartcaravan.cockpit;

import android.content.Context;
import android.text.SpannableString;
import android.text.style.ForegroundColorSpan;
import android.app.Activity;
import android.view.Gravity;
import android.view.View;
import android.widget.Switch;
import android.widget.GridLayout;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONObject;

import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;
import java.util.function.Consumer;

/**
 * Die nativen Ansichten. Jede baut ihre Elemente einmal auf und bekommt danach nur
 * neue Werte, damit beim Nachladen nichts springt.
 */
final class Screens {
    static final int OVERVIEW = 0, LEVEL = 1, ENERGY = 2, HISTORY = 3, SETUP = 4;
    static final String[] TITLES = {"Mein Caravan", "Wasserwaage", "Energie", "Verlauf", "Setup"};
    static final String[] TABS = {"Übersicht", "Waage", "Energie", "Verlauf", "Setup"};
    static final String[] LAYOUTS = {"Kacheln", "Wohnwagen", "Wohnwagen und Kacheln"};

    /** Was die Ansichten von der Activity brauchen. */
    interface Host {
        void open(int tab);
        void settings(int topic);
        void saveCsv(int days, JSONObject data);
        String awningName();
        void zeroLevel();
        void trip(boolean start);
        void history(int days, Consumer<JSONObject> result, Consumer<String> failed);
        void login();
        boolean loggedIn();
        boolean savedPassword();
        void logout();
        boolean paired();
        boolean overBluetooth();
        void pairBluetooth();
        void unpairBluetooth();
        int layout();
        void layout(int value);
        void webInterface();
        void chooseWifi();
        void checkUpdates();
        String wifiName();
        boolean updateAvailable();
        boolean demo();
        void demo(boolean on);
        /** Ab Firmware mit api_level 2: Warnungen, Checkliste, Landstrom-Last, CO2. */
        int apiLevel();
        boolean hasCo2();
        JSONObject warnings();
        /** Uhrzeit des letzten Stands, wenn die Verbindung weg ist, sonst null. */
        String warningsStand();
        void acknowledge(String id);
        JSONObject checklist();
        void checklist(String command, JSONObject body);
        void confirm(String title, String text, String label, Runnable action);
        void page(int which);
        /** Ab api_level 3: Ladesteuerung und Klima, null solange unbekannt. */
        JSONObject charge();
        JSONObject climate();
        boolean online();
        void command(String method, String path, JSONObject body);
        void refresh();
        boolean background();
        void background(boolean on);
    }

    static final class Screen {
        final LinearLayout root;
        /** Telemetrie oder null, solange nichts empfangen wurde. */
        Consumer<JSONObject> update = t -> { };

        Screen(Activity activity) {
            root = Ui.column(activity);
            root.setPadding(Ui.dp(activity, 16), 0, Ui.dp(activity, 16), Ui.dp(activity, 24));
        }
    }

    private final Activity a;
    private final Host host;

    Screens(Activity activity, Host host) {
        this.a = activity;
        this.host = host;
    }

    Screen build(int tab) {
        Screen screen = new Screen(a);
        TextView title = Ui.text(a, L.t(TITLES[tab]), 28, R.color.text, true);
        title.setAccessibilityHeading(true);
        screen.root.addView(title, Ui.wide(a, 8));
        if (tab == OVERVIEW) overview(screen);
        else if (tab == LEVEL) level(screen);
        else if (tab == ENERGY) energy(screen);
        else if (tab == HISTORY) history(screen);
        else setup(screen);
        return screen;
    }

    // ------------------------------------------------------------- Werte lesen

    static double num(JSONObject t, String group, String key) {
        JSONObject g = t == null ? null : t.optJSONObject(group);
        return g == null || g.isNull(key) ? Double.NaN : g.optDouble(key);
    }

    /** null: Modul ausgeschaltet. false: eingeschaltet, aber ohne gueltigen Wert. */
    static Boolean valid(JSONObject t, String module) {
        JSONObject v = t == null ? null : t.optJSONObject("valid");
        if (v == null) return false;
        return v.has(module) ? v.optBoolean(module) : null;
    }

    private static double value(JSONObject t, String module, String group, String key) {
        return Boolean.TRUE.equals(valid(t, module)) ? num(t, group, key) : Double.NaN;
    }

    static String[] translated(String[] texts) {
        String[] result = new String[texts.length];
        for (int i = 0; i < texts.length; i++) result[i] = L.t(texts[i]);
        return result;
    }

    static String fmt(double v, int digits, String unit) {
        if (Double.isNaN(v) || Double.isInfinite(v)) return "–";
        return String.format(L.locale(), "%." + digits + "f", v) + (unit.isEmpty() ? "" : " " + unit);
    }

    private static String weather(JSONObject t) {
        switch ((int) num(t, "climate", "weather_trend")) {
            case 1: return L.t("wird schnell schlechter");
            case 2: return L.t("wird schlechter");
            case 3: return L.t("bleibt gleich");
            case 4: return L.t("wird besser");
            default: return "–";
        }
    }

    /** Faerbt die Tendenz in {@code line}: besser gruen, schlechter orange, schnell schlechter rot. */
    private static CharSequence tinted(Context context, String line, JSONObject t) {
        int color;
        switch ((int) num(t, "climate", "weather_trend")) {
            case 1: color = R.color.weather_storm; break;
            case 2: color = R.color.weather_worse; break;
            case 4: color = R.color.good; break;
            default: return line;
        }
        SpannableString result = new SpannableString(line);
        int start = line.indexOf(weather(t));
        result.setSpan(new ForegroundColorSpan(context.getColor(color)), start, start + weather(t).length(), 0);
        return result;
    }

    /** Klartext zur Lage; die Vorzeichen entsprechen der Weboberflaeche (Toleranz 5 mm). */
    static String[] advice(JSONObject t) {
        double pitch = value(t, "level", "level", "pitch_mm");
        double roll = value(t, "level", "level", "roll_mm");
        if (Double.isNaN(pitch) || Double.isNaN(roll)) return new String[]{L.t("Keine Neigungsdaten"), "?"};
        boolean pitchOk = Math.abs(pitch) <= 5, rollOk = Math.abs(roll) <= 5;
        if (pitchOk && rollOk) return new String[]{L.t("Steht gerade"), "ok"};
        StringBuilder text = new StringBuilder();
        if (!rollOk) text.append(L.t(roll > 0 ? L.t("Links {0} unterlegen") : L.t("Rechts {0} unterlegen"), fmt(Math.abs(roll), 0, "mm")));
        if (!pitchOk) {
            if (text.length() > 0) text.append('\n');
            text.append(L.t(pitch > 0 ? L.t("Stützrad {0} absenken") : L.t("Stützrad {0} anheben"), fmt(Math.abs(pitch), 0, "mm")));
        }
        return new String[]{text.toString(), "tilt"};
    }

    // ----------------------------------------------------------------- Bausteine

    private LinearLayout card(LinearLayout into) {
        LinearLayout card = Ui.column(a);
        card.setBackground(Ui.round(a, a.getColor(R.color.surface), 18));
        card.setPadding(dp(16), dp(12), dp(16), dp(12));
        into.addView(card, Ui.wide(a, 12));
        return card;
    }

    private int dp(int v) {
        return Ui.dp(a, v);
    }

    /** Zeile "Name ... Wert", liefert das Wertfeld. */
    private TextView row(LinearLayout into, String name) {
        LinearLayout row = new LinearLayout(a);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setMinimumHeight(dp(40));
        row.addView(Ui.text(a, name, 16, R.color.text, false),
                new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        TextView value = Ui.text(a, "–", 16, R.color.muted, false);
        value.setGravity(Gravity.END);
        row.addView(value);
        into.addView(row);
        return value;
    }

    private View action(LinearLayout into, String name, String detail, Runnable run) {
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
        return row;
    }

    /** Solarwerte ohne gueltige Daten heissen laut Schnittstelle "--". */
    private static String solarFmt(JSONObject t, String key, int digits, String unit) {
        double v = value(t, "solar", "solar", key);
        return Double.isNaN(v) ? "--" : fmt(v, digits, unit);
    }

    private static final String[] PHASES = {"Aus", "Bulk", "Absorption", "Float", "Aktiv",
            "Lagerung", "Ausgleich", "Fehler", "Start"};

    /** Ladephase mit Punkt in der Farbe des Displays; der Name steht immer dabei. */
    private void phase(TextView into, JSONObject t) {
        JSONObject solar = t == null ? null : t.optJSONObject("solar");
        if (solar == null || !Boolean.TRUE.equals(valid(t, "solar"))) {
            into.setText("--");
            into.setContentDescription(L.t("Ladephase unbekannt"));
            return;
        }
        int id = solar.optInt("state_id", -1);
        String name;
        if (solar.has("state_id")) {
            name = PHASES[id >= 0 && id < PHASES.length ? id : 4];
        } else {
            // Aeltere Firmware nennt nur den Text.
            name = solar.optString("state", "--");
            if (name.equals("Offline")) name = L.t("Aus");
        }
        int color = id == 1 || id == 2 || id == 6 ? R.color.warn
                : id == 3 || id == 5 ? R.color.good : id == 7 ? R.color.bad : 0;
        if (color == 0) {
            into.setText(L.t(name));
        } else {
            SpannableString dotted = new SpannableString("● " + L.t(name));
            dotted.setSpan(new ForegroundColorSpan(a.getColor(color)), 0, 1, 0);
            into.setText(dotted);
        }
        into.setContentDescription(L.t("Ladephase {0}", L.t(name)));
    }

    private static final class Tile {
        LinearLayout box;
        TextView value, detail;
        ProgressBar bar;

        void set(Boolean on, String main, String sub, double percent) {
            box.setVisibility(on == null ? View.GONE : View.VISIBLE);
            value.setText(main);
            detail.setText(sub);
            if (bar != null) bar.setProgress(Double.isNaN(percent) ? 0 : (int) Math.round(percent));
        }
    }

    private Tile tile(String name, boolean withBar) {
        Tile tile = new Tile();
        tile.box = Ui.column(a);
        tile.box.setBackground(Ui.round(a, a.getColor(R.color.surface), 18));
        tile.box.setPadding(dp(14), dp(12), dp(14), dp(12));
        tile.box.addView(Ui.text(a, name, 13, R.color.muted, false));
        tile.value = Ui.text(a, "–", 26, R.color.text, true);
        tile.box.addView(tile.value);
        tile.detail = Ui.text(a, "–", 13, R.color.muted, false);
        tile.box.addView(tile.detail);
        if (withBar) {
            tile.bar = new ProgressBar(a, null, android.R.attr.progressBarStyleHorizontal);
            tile.bar.setProgressTintList(android.content.res.ColorStateList.valueOf(a.getColor(R.color.tint_text)));
            tile.box.addView(tile.bar, Ui.wide(a, 4));
        }
        return tile;
    }

    /** Zwei Spalten; bei grosser Schrift eine. Ausgeblendete Kacheln lassen keine Luecke. */
    private Runnable grid(LinearLayout into, Tile... tiles) {
        GridLayout grid = new GridLayout(a);
        int columns = a.getResources().getConfiguration().fontScale > 1.3f ? 1 : 2;
        grid.setColumnCount(columns);
        // Der Kachelabstand darf die Aussenkanten nicht gegen die Karten einruecken.
        LinearLayout.LayoutParams outer = Ui.wide(a, 7);
        outer.leftMargin = outer.rightMargin = -dp(5);
        into.addView(grid, outer);
        final String[] shown = {""};
        return () -> {
            StringBuilder now = new StringBuilder("|");
            for (Tile t : tiles) now.append(t.box.getVisibility() == View.VISIBLE ? '1' : '0');
            if (now.toString().equals(shown[0])) return;
            shown[0] = now.toString();
            grid.removeAllViews();
            for (Tile t : tiles) {
                if (t.box.getVisibility() != View.VISIBLE) continue;
                GridLayout.LayoutParams p = new GridLayout.LayoutParams(
                        GridLayout.spec(GridLayout.UNDEFINED, GridLayout.FILL),
                        GridLayout.spec(GridLayout.UNDEFINED, 1f));
                p.width = 0;
                p.setMargins(dp(5), dp(5), dp(5), dp(5));
                grid.addView(t.box, p);
            }
        };
    }

    // ----------------------------------------------------------------- Uebersicht

    private void overview(Screen s) {
        TextView test = Ui.text(a, L.t("TEST – die Werte sind simuliert"), 15, R.color.bad, true);
        test.setVisibility(View.GONE);
        s.root.addView(test, Ui.wide(a, 8));
        LinearLayout alerts = Ui.column(a);
        s.root.addView(alerts);
        Safety safety = new Safety(a, host);
        String[] alertsShown = {""};
        Charge charger = new Charge(a, host);
        String[] chargeShown = {""};
        int layout = host.layout();
        VanView van = layout == 0 ? null : new VanView(a, VanView.OVERVIEW);
        if (van != null) card(s.root).addView(van);

        LinearLayout banner = card(s.root);
        banner.setBackground(Ui.pressable(a, a.getColor(R.color.soft), 18));
        TextView advice = Ui.text(a, "–", 18, R.color.text, true);
        banner.addView(advice);
        banner.addView(Ui.text(a, L.t("Wasserwaage öffnen"), 13, R.color.muted, false));
        banner.setFocusable(true);
        banner.setOnClickListener(v -> host.open(LEVEL));

        Tile air = tile("CO2", false);
        Tile water = tile(L.t("Frischwasser"), true), gas = tile(L.t("Gas"), true), battery = tile(L.t("Batterie"), true),
                solar = tile(L.t("Solar"), false), inside = tile(L.t("Innen 1"), false), probe = tile(L.t("Display-Sensor"), false),
                outside = tile(L.t("Außen"), false);
        Runnable arrange = layout == 1 ? null : grid(s.root, water, gas, battery, solar, inside, probe, outside, air);
        LinearLayout cooling = Ui.column(a);
        s.root.addView(cooling);

        LinearLayout more = card(s.root);
        TextView volt = row(more, L.t("Batterie")), shore = row(more, L.t("Landstrom")), awning = row(more, host.awningName()),
                display = row(more, L.t("Display-Sensor")),
                humidity = row(more, L.t("Luftfeuchte innen")), pressure = row(more, L.t("Luftdruck")),
                forecast = row(more, L.t("Wetter")), door = row(more, L.t("Tür")), second = row(more, L.t("Zweiter Tank")),
                co2Row = row(more, "CO2");

        // Ganz unten: Laden und Abfahrts-Check.
        LinearLayout control = Ui.column(a);
        s.root.addView(control);
        LinearLayout depart = card(s.root);
        depart.setBackground(Ui.pressable(a, a.getColor(R.color.surface), 18));
        TextView departed = row(depart, L.t("Abfahrts-Check"));
        depart.setFocusable(true);
        depart.setOnClickListener(v -> host.page(Safety.CHECKLIST));

        s.update = t -> {
            test.setVisibility(t != null && t.optBoolean("test_mode") ? View.VISIBLE : View.GONE);
            JSONObject list = host.warnings();
            String now = String.valueOf(list == null ? null : list.optJSONArray("warnings")) + host.warningsStand();
            if (!now.equals(alertsShown[0])) {
                alertsShown[0] = now;
                safety.cards(alerts);
            }
            String loads = String.valueOf(host.charge()) + host.climate() + host.apiLevel() + host.online() + host.loggedIn();
            if (!loads.equals(chargeShown[0])) {
                chargeShown[0] = loads;
                charger.chargeCard(control);
                charger.climateCard(cooling);
            }
            depart.setVisibility(host.apiLevel() >= 2 ? View.VISIBLE : View.GONE);
            departed.setText((host.checklist() == null ? "" : Safety.progress(host.checklist()) + " ") + "›");
            JSONObject co = t == null ? null : t.optJSONObject("co2");
            boolean sensor = host.apiLevel() >= 2 && co != null && !"missing".equals(co.optString("state"));
            air.set(sensor ? Boolean.TRUE : null, co2Value(co), co2Note(co), Double.NaN);
            String note = co2Note(co);
            if (!note.isEmpty()) {   // der Punkt in der Farbe der Stufe
                String level = co.optString("level");
                SpannableString dotted = new SpannableString(note);
                dotted.setSpan(new ForegroundColorSpan(a.getColor(level.equals("green") ? R.color.good
                        : level.equals("red") ? R.color.bad : R.color.warn)), 0, 1, 0);
                air.detail.setText(dotted);
            }
            co2Row.setText(co2Value(co) + " · " + co2Note(co));
            hide(co2Row, !sensor || arrange != null);
            advice.setText(advice(t)[0]);
            double wp = value(t, "water", "water", "fresh_percent");
            double gp = value(t, "gas", "gas", "percent");
            double soc = value(t, "battery", "battery", "soc");
            double in = value(t, "inside", "climate", "inside");
            double out = value(t, "outside", "climate", "outside");
            if (van != null) {
                van.values(valid(t, "solar") == null ? null : solarFmt(t, "power", 0, "W"),
                        valid(t, "water") == null ? null : fmt(wp, 0, "%"), wp,
                        valid(t, "gas") == null ? null : fmt(gp, 0, "%"), gp,
                        valid(t, "inside") == null ? null : fmt(in, 1, "°C"),
                        valid(t, "outside") == null ? null : fmt(out, 1, "°C"),
                        valid(t, "battery") == null ? null : fmt(soc, 0, "%"));
            }
            water.set(valid(t, "water"), fmt(wp, 0, "%"), fmt(value(t, "water", "water", "fresh_liters"), 0, "l"), wp);
            gas.set(valid(t, "gas"), fmt(gp, 0, "%"), fmt(value(t, "gas", "gas", "kg"), 1, L.t("kg Rest")), gp);
            battery.set(valid(t, "battery"), fmt(soc, 0, "%"), fmt(value(t, "battery", "battery", "voltage"), 1, "V"), soc);
            solar.set(valid(t, "solar"), solarFmt(t, "power", 0, "W"), "", Double.NaN);
            phase(solar.detail, t);
            inside.set(valid(t, "inside"), fmt(in, 1, "°C"), fmt(num(t, "climate", "humidity"), 0, L.t("% Feuchte")), Double.NaN);
            // Den Fuehler am Display nennt die Telemetrie nur, wenn er fuer Innen 1 eingeschaltet ist.
            JSONObject climate = t == null ? null : t.optJSONObject("climate");
            boolean used = climate != null && climate.optInt("inside_mode") != 0;
            boolean found = used && climate.optBoolean("display_ok");
            String own = fmt(found ? num(t, "climate", "inside_display") : Double.NaN, 1, "°C");
            String extra = !used ? "" : !found ? L.t("Kein Fühler gefunden")
                    : climate.has("display_humidity") ? fmt(num(t, "climate", "display_humidity"), 0, L.t("% Feuchte"))
                    : fmt(num(t, "climate", "display_pressure"), 0, "hPa");
            probe.set(used ? Boolean.TRUE : null, own, extra, Double.NaN);
            display.setText(own);
            // In der reinen Wohnwagen-Ansicht gibt es keine Kacheln, dort steht er als Zeile.
            hide(display, !used || arrange != null);
            outside.set(valid(t, "outside"), fmt(out, 1, "°C"), L.t("Wetter {0}", weather(t)), Double.NaN);
            outside.detail.setText(tinted(a, L.t("Wetter {0}", weather(t)), t));
            if (arrange != null) arrange.run();

            volt.setText(fmt(value(t, "battery", "battery", "voltage"), 1, "V") + " · "
                    + fmt(value(t, "battery", "battery", "current"), 1, "A"));
            hide(volt, valid(t, "battery") == null);
            shore.setText(fmt(value(t, "shore", "shore", "power"), 0, "W"));
            hide(shore, valid(t, "shore") == null);
            awning.setText(fmt(value(t, "awning", "climate", "awning"), 1, "°C"));
            hide(awning, valid(t, "awning") == null);
            humidity.setText(fmt(num(t, "climate", "humidity"), 0, "%"));
            double sea = num(t, "climate", "pressure_sealevel");
            pressure.setText(fmt(Double.isNaN(sea) ? num(t, "climate", "pressure") : sea, 0, "hPa"));
            forecast.setText(tinted(a, weather(t), t));
            JSONObject d = t == null ? null : t.optJSONObject("door");
            hide(door, d == null || !d.optBoolean("known"));
            door.setText(d != null && d.optBoolean("open") ? L.t("offen") : L.t("zu"));
            JSONObject f = t == null ? null : t.optJSONObject("fill2");
            hide(second, f == null || !f.optBoolean("known"));
            second.setText(fmt(num(t, "fill2", "percent"), 0, "%"));
        };
    }

    private static String co2Value(JSONObject co2) {
        if (co2 == null) return "--";
        String state = co2.optString("state");
        if (state.equals("off")) return L.t("Aus");
        if (state.equals("starting")) return L.t("startet");
        if (state.equals("error")) return L.t("Fehler");
        return co2.isNull("ppm") ? "--" : co2.optInt("ppm") + " ppm";
    }

    /** Die Stufe kommt vom Display und steht immer auch als Wort da. */
    private static String co2Note(JSONObject co2) {
        String level = co2 == null || co2.isNull("level") ? "" : co2.optString("level");
        return level.equals("green") ? L.t("● Gute Luft") : level.equals("orange") ? L.t("● Lüften empfohlen")
                : level.equals("red") ? L.t("● Jetzt lüften") : "";
    }

    private static void hide(TextView value, boolean hidden) {
        ((View) value.getParent()).setVisibility(hidden ? View.GONE : View.VISIBLE);
    }

    // --------------------------------------------------------------------- Waage

    private void level(Screen s) {
        LinearLayout banner = card(s.root);
        banner.setBackground(Ui.round(a, a.getColor(R.color.soft), 18));
        TextView advice = Ui.text(a, "–", 20, R.color.text, true);
        advice.setGravity(Gravity.CENTER);
        advice.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        banner.addView(advice);

        VanView rear = new VanView(a, VanView.REAR), side = new VanView(a, VanView.SIDE);
        TextView[] mm = new TextView[2];
        String[] names = {L.t("Quer (Räder), Blick von hinten"), L.t("Längs (Stützrad)")};
        VanView[] views = {rear, side};
        for (int i = 0; i < 2; i++) {
            LinearLayout card = card(s.root);
            card.addView(Ui.text(a, names[i], 13, R.color.muted, false));
            card.addView(views[i]);
            mm[i] = Ui.text(a, "–", 26, R.color.text, true);
            mm[i].setGravity(Gravity.CENTER);
            card.addView(mm[i]);
        }
        s.root.addView(Ui.button(a, L.t("Nullpunkt setzen"), true, v -> host.zeroLevel()), Ui.wide(a, 16));

        s.update = t -> {
            String text = advice(t)[0];
            if (!text.contentEquals(advice.getText())) advice.setText(text);
            double roll = value(t, "level", "level", "roll_mm");
            double pitch = value(t, "level", "level", "pitch_mm");
            mm[0].setText(fmt(roll, 0, "mm"));
            mm[1].setText(fmt(pitch, 0, "mm"));
            rear.tiltTo(Double.isNaN(roll) ? 0 : (float) (-roll / 4));
            side.tiltTo(Double.isNaN(pitch) ? 0 : (float) (-pitch / 4));
        };
    }

    // ------------------------------------------------------------------- Energie

    private void energy(Screen s) {
        LinearLayout trip = card(s.root);
        TextView since = Ui.text(a, L.t("Urlaub"), 13, R.color.muted, false);
        trip.addView(since);
        TextView cost = Ui.text(a, "–", 30, R.color.text, true);
        trip.addView(cost);
        trip.addView(Ui.text(a, L.t("Landstromkosten im Urlaub"), 13, R.color.muted, false));
        TextView kwh = row(trip, L.t("Strom")), water = row(trip, L.t("Wasser")), gas = row(trip, L.t("Gas")),
                daily = row(trip, L.t("Pro Tag"));
        boolean[] running = {false};
        TextView toggle = Ui.button(a, L.t("Urlaub starten"), false, v -> host.trip(!running[0]));
        trip.addView(toggle, Ui.wide(a, 4));

        LinearLayout battery = card(s.root);
        battery.addView(Ui.text(a, L.t("Batterie"), 13, R.color.muted, false));
        TextView soc = Ui.text(a, "–", 30, R.color.text, true);
        battery.addView(soc);
        TextView ah = row(battery, L.t("Restkapazität")), volt = row(battery, L.t("Spannung")), amp = row(battery, L.language().equals("en") ? "Current" : L.t("Strom")),
                temp = row(battery, L.t("Temperatur")), cells = row(battery, L.t("Zellunterschied"));

        LinearLayout other = card(s.root);
        TextView solar = row(other, L.t("Solar")), stage = row(other, L.t("Ladephase")), current = row(other, L.t("Ladestrom")),
                regulator = row(other, L.t("Spannung am Regler")), pv = row(other, L.t("PV-Spannung")), shore = row(other, L.t("Landstrom")),
                today = row(other, L.t("Landstrom heute")),
                load = row(other, L.t("Strom am Anschluss")), free = row(other, L.t("Noch frei"));

        s.update = t -> {
            JSONObject tr = t == null ? null : t.optJSONObject("trip");
            running[0] = tr != null && tr.optBoolean("active");
            long start = tr == null ? 0 : tr.optLong("start_epoch");
            long stop = tr == null ? 0 : tr.optLong("stop_epoch");
            since.setText(start <= 0 ? L.t("Urlaub") : L.t(running[0] ? L.t("Urlaub läuft seit {0}") : L.t("Letzter Urlaub ab {0}"),
                    new SimpleDateFormat(L.dayPattern(), L.locale()).format(new Date(start * 1000))));
            toggle.setText(running[0] ? L.t("Urlaub beenden") : L.t("Urlaub starten"));
            toggle.setEnabled(t != null);
            double used = num(t, "shore", "energy_kwh_trip");
            double price = t == null ? Double.NaN : t.optDouble("energy_price");
            double l = num(t, "trip", "water_l"), kg = num(t, "trip", "gas_kg");
            cost.setText(fmt(used * price, 2, "€"));
            kwh.setText(fmt(used, 2, "kWh"));
            water.setText(fmt(l, 0, "l"));
            gas.setText(fmt(kg, 1, "kg"));
            double days = start <= 0 ? Double.NaN
                    : Math.max(1, ((running[0] || stop <= 0 ? System.currentTimeMillis() / 1000 : stop) - start) / 86400.0);
            daily.setText(fmt(used / days, 1, "kWh") + " · " + fmt(l / days, 0, "l") + " · " + fmt(kg / days, 1, "kg"));

            battery.setVisibility(valid(t, "battery") == null ? View.GONE : View.VISIBLE);
            soc.setText(fmt(value(t, "battery", "battery", "soc"), 0, "%"));
            ah.setText(L.t("{0} von {1}", fmt(value(t, "battery", "battery", "remain_ah"), 0, ""),
                    fmt(value(t, "battery", "battery", "full_ah"), 0, "Ah")));
            volt.setText(fmt(value(t, "battery", "battery", "voltage"), 2, "V"));
            amp.setText(fmt(value(t, "battery", "battery", "current"), 1, "A"));
            temp.setText(fmt(value(t, "battery", "battery", "temp"), 0, "°C"));
            cells.setText(fmt(value(t, "battery", "battery", "cell_diff") * 1000, 0, "mV"));
            solar.setText(solarFmt(t, "power", 0, "W"));
            phase(stage, t);
            current.setText(solarFmt(t, "current", 1, "A"));
            regulator.setText(solarFmt(t, "battery_voltage", 2, "V"));
            // Erreichbar, aber ohne Spannung: dann laeuft der Regler ueber Bluetooth.
            pv.setText(Boolean.TRUE.equals(valid(t, "solar")) && Double.isNaN(num(t, "solar", "pv_voltage"))
                    ? L.t("nur mit VE.Direct-Kabel") : solarFmt(t, "pv_voltage", 1, "V"));
            for (TextView line : new TextView[]{solar, stage, current, regulator, pv}) {
                hide(line, valid(t, "solar") == null);
            }
            shore.setText(fmt(value(t, "shore", "shore", "power"), 0, "W"));
            today.setText(fmt(num(t, "shore", "energy_kwh_today"), 2, "kWh"));
            hide(shore, valid(t, "shore") == null);
            hide(today, valid(t, "shore") == null);
            double fuse = num(t, "shore", "fuse_a");
            load.setText(L.t("{0} von {1}", fmt(num(t, "shore", "load_a"), 1, "A"), fmt(fuse, 0, "A")).replace("–", "--"));
            free.setText(fmt(num(t, "shore", "free_w"), 0, "W").replace("–", "--"));
            hide(load, valid(t, "shore") == null || Double.isNaN(fuse));
            hide(free, valid(t, "shore") == null || Double.isNaN(fuse));
        };
    }

    // ------------------------------------------------------------------- Verlauf

    private static final String[] SERIES = {"Luftdruck", "Temperatur", "Batterie", "Solar", "Wasser", "CO2"};
    private static final String[] KEYS = {"pressure", "inside", "battery", "solar", "water", "co2"};
    private static final String[] UNITS = {"hPa", "°C", "%", "W", "l", "ppm"};

    private static double[] numbers(JSONObject data, String key) {
        JSONArray array = data.optJSONArray(key);
        if (array == null) return new double[0];
        double[] out = new double[array.length()];
        for (int i = 0; i < out.length; i++) out[i] = array.isNull(i) ? Double.NaN : array.optDouble(i);
        return out;
    }

    private void history(Screen s) {
        int[] days = {1}, chosen = {0};
        JSONObject[] data = {null};
        LinearLayout range = segments(s.root), pick = segments(null);
        HorizontalScrollView scroll = new HorizontalScrollView(a);
        scroll.setHorizontalScrollBarEnabled(false);
        scroll.addView(pick);
        s.root.addView(scroll, Ui.wide(a, 8));

        LinearLayout card = card(s.root);
        TextView name = Ui.text(a, "", 13, R.color.muted, false);
        card.addView(name);
        TextView now = Ui.text(a, "–", 30, R.color.text, true);
        card.addView(now);
        TextView note = Ui.text(a, "", 13, R.color.muted, false);
        note.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        card.addView(note);
        ChartView chart = new ChartView(a);
        card.addView(chart, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(180)));
        TextView axis = Ui.text(a, "", 12, R.color.muted, false);
        card.addView(axis);
        TextView csv = Ui.button(a, L.t("Als CSV speichern"), false, v -> host.saveCsv(days[0], data[0]));
        s.root.addView(csv, Ui.wide(a, 4));
        TextView login = Ui.button(a, L.t("Anmelden"), true, v -> host.login());
        s.root.addView(login, Ui.wide(a, 12));

        Runnable draw = () -> {
            int i = chosen[0];
            name.setText(L.t(SERIES[i]) + (i == 0 && data[0] != null && data[0].optBoolean("pressure_sealevel")
                    ? " " + L.t("(Meereshöhe)") : i == 1 ? " " + L.t("(Innen 1, orange {0})", host.awningName()) : ""));
            double[] first = data[0] == null ? new double[0] : numbers(data[0], KEYS[i]);
            double[] second = data[0] == null || i != 1 ? new double[0] : numbers(data[0], "awning");
            double last = Double.NaN, low = Double.NaN, high = Double.NaN;
            for (double v : first) {
                if (Double.isNaN(v)) continue;
                last = v;
                low = Double.isNaN(low) ? v : Math.min(low, v);
                high = Double.isNaN(high) ? v : Math.max(high, v);
            }
            int digits = i == 1 ? 1 : 0;
            now.setText(fmt(last, digits, UNITS[i]));
            if (data[0] != null) {
                note.setText(Double.isNaN(last) ? L.t("Für diesen Wert liegt nichts im Protokoll.")
                        : L.t("Von {0} bis {1}", fmt(low, digits, ""), fmt(high, digits, UNITS[i])));
            }
            chart.setVisibility(data[0] == null ? View.GONE : View.VISIBLE);
            csv.setVisibility(chart.getVisibility());
            axis.setVisibility(chart.getVisibility());
            if (data[0] != null) {
                chart.time(data[0].optLong("chart_start"), data[0].optLong("window_end"), days[0] == 7);
            }
            chart.show(L.t(SERIES[i]) + ", " + note.getText(), first, second);
            axis.setText(data[0] == null ? "" : days[0] == 1 ? L.t("Letzte 24 Stunden") : L.t("Letzte 7 Tage"));
        };

        int[] request = {0};
        Runnable load = () -> {
            boolean in = host.loggedIn();
            login.setVisibility(in ? View.GONE : View.VISIBLE);
            data[0] = null;
            note.setText(in ? L.t("Lade …") : L.t("Für den Verlauf brauchst du das Einstellungs-Passwort."));
            draw.run();
            if (!in) return;
            int mine = ++request[0];
            Runnable[] ask = new Runnable[1];
            int[] tries = {0};
            ask[0] = () -> host.history(days[0], result -> {
                if (mine != request[0]) return;
                if (result.optBoolean("available")) {
                    data[0] = result;
                    draw.run();
                } else if (result.optBoolean("loading") && tries[0]++ < 10) {
                    s.root.postDelayed(ask[0], 2000);   // das Display rechnet noch
                } else {
                    note.setText(L.t("Das Display hat noch keinen Verlauf."));
                }
            }, problem -> {
                if (mine != request[0]) return;
                note.setText(problem);
                login.setVisibility(host.loggedIn() ? View.GONE : View.VISIBLE);
            });
            ask[0].run();
        };

        choices(range, new String[]{L.t("24 Stunden"), L.t("7 Tage")}, true, i -> {
            days[0] = i == 0 ? 1 : 7;
            load.run();
        });
        String[] labels = translated(SERIES);
        if (!L.language().equals("de")) labels[0] = L.t("Druck");
        if (!host.hasCo2()) labels = java.util.Arrays.copyOf(labels, labels.length - 1);
        choices(pick, labels, false, i -> {
            chosen[0] = i;
            draw.run();
        });
        // Beim Aufbau und jedem erneuten Oeffnen der Ansicht laden.
        s.update = new Consumer<JSONObject>() {
            private boolean connected;

            @Override
            public void accept(JSONObject t) {
                if (t != null && !connected) load.run();
                connected = t != null;
            }
        };
        draw.run();
        note.setText(L.t("Warte auf das Display …"));
    }

    private LinearLayout segments(LinearLayout into) {
        LinearLayout box = new LinearLayout(a);
        box.setBackground(Ui.round(a, a.getColor(R.color.line), 12));
        box.setPadding(dp(2), dp(2), dp(2), dp(2));
        if (into != null) into.addView(box, Ui.wide(a, 12));
        return box;
    }

    private void choices(LinearLayout into, String[] names, boolean equal, Consumer<Integer> chosen) {
        TextView[] items = new TextView[names.length];
        Consumer<Integer> mark = index -> {
            for (int i = 0; i < items.length; i++) {
                items[i].setSelected(i == index);
                items[i].setBackground(Ui.pressable(a, i == index ? a.getColor(R.color.surface) : 0, 10));
            }
        };
        for (int i = 0; i < names.length; i++) {
            final int index = i;
            TextView item = Ui.text(a, names[i], 14, R.color.text, false);
            item.setGravity(Gravity.CENTER);
            item.setMinHeight(dp(44));
            item.setPadding(dp(14), 0, dp(14), 0);
            item.setFocusable(true);
            item.setOnClickListener(v -> {
                mark.accept(index);
                chosen.accept(index);
            });
            items[i] = item;
            into.addView(item, new LinearLayout.LayoutParams(equal ? 0 : LinearLayout.LayoutParams.WRAP_CONTENT,
                    LinearLayout.LayoutParams.WRAP_CONTENT, equal ? 1 : 0));
        }
        mark.accept(0);
    }

    // --------------------------------------------------------------------- Setup

    private void setup(Screen s) {
        s.root.addView(Ui.text(a, L.t("Ansicht der Übersicht"), 13, R.color.muted, true), Ui.wide(a, 16));
        LinearLayout views = card(s.root);
        TextView[] marks = new TextView[LAYOUTS.length];
        for (int i = 0; i < LAYOUTS.length; i++) {
            final int index = i;
            LinearLayout row = new LinearLayout(a);
            row.setGravity(Gravity.CENTER_VERTICAL);
            row.setMinimumHeight(dp(52));
            row.setBackground(Ui.pressable(a, 0, 12));
            row.addView(Ui.text(a, L.t(LAYOUTS[i]), 16, R.color.text, false),
                    new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
            marks[i] = Ui.text(a, "✓", 18, R.color.tint_text, true);
            marks[i].setVisibility(i == host.layout() ? View.VISIBLE : View.INVISIBLE);
            row.addView(marks[i]);
            row.setFocusable(true);
            row.setContentDescription(L.t(LAYOUTS[i]) + (i == host.layout() ? L.t(", ausgewählt") : ""));
            row.setOnClickListener(v -> {
                host.layout(index);
                for (int k = 0; k < marks.length; k++) {
                    marks[k].setVisibility(k == index ? View.VISIBLE : View.INVISIBLE);
                    ((View) marks[k].getParent()).setContentDescription(L.t(LAYOUTS[k]) + (k == index ? L.t(", ausgewählt") : ""));
                }
            });
            views.addView(row);
        }

        s.root.addView(Ui.text(a, L.t("Einstellungen des Displays"), 13, R.color.muted, true), Ui.wide(a, 16));
        LinearLayout topics = card(s.root);
        for (int i = 0; i < SettingsPages.TOPICS.length; i++) {
            final int topic = i;
            if (i == SettingsPages.WARNINGS && host.apiLevel() < 2) continue;
            action(topics, L.t(SettingsPages.TOPICS[i]), null, () -> host.settings(topic));
        }
        action(topics, L.t("Funkupdate"), L.t("Öffnet die Weboberfläche über das WLAN"), host::webInterface);

        s.root.addView(Ui.text(a, L.t("Verbindung dieses Handys"), 13, R.color.muted, true), Ui.wide(a, 16));
        LinearLayout display = card(s.root);
        if (host.paired()) {
            action(display, L.t("Bluetooth-Kopplung entfernen"),
                    host.overBluetooth() ? L.t("Verbunden über Bluetooth") : L.t("Gekoppelt"), host::unpairBluetooth);
        } else {
            action(display, L.t("Mit Bluetooth koppeln"), L.t("Ab Cockpit 2.2.0, ohne WLAN-Wechsel"), host::pairBluetooth);
        }
        action(display, L.t("Caravan-WLAN"), host.wifiName(), host::chooseWifi);
        View forget = action(display, L.t("Abmelden"), L.t("Gespeichertes Passwort löschen"), host::logout);
        forget.setVisibility(host.savedPassword() ? View.VISIBLE : View.GONE);

        s.root.addView(Ui.text(a, L.t("App"), 13, R.color.muted, true), Ui.wide(a, 16));
        LinearLayout app = card(s.root);
        Switch demo = new Switch(a);
        demo.setText(L.t("Demo-Modus"));
        demo.setTextSize(16);
        demo.setTextColor(a.getColor(R.color.text));
        demo.setMinimumHeight(dp(52));
        demo.setChecked(host.demo());
        demo.setOnCheckedChangeListener((button, on) -> host.demo(on));
        app.addView(demo);
        app.addView(Ui.text(a, L.t("Erfundene Werte zum Ansehen, ohne Display"), 13, R.color.muted, false));
        Switch watch = new Switch(a);
        watch.setText(L.t("Warnungen im Hintergrund"));
        watch.setTextSize(16);
        watch.setTextColor(a.getColor(R.color.text));
        watch.setMinimumHeight(dp(52));
        watch.setChecked(host.background());
        watch.setOnCheckedChangeListener((button, on) -> host.background(on));
        app.addView(watch);
        app.addView(Ui.text(a, L.t("Nur mit Bluetooth-Kopplung und in Reichweite. Braucht etwas Akku und zeigt dauerhaft ein Symbol."),
                13, R.color.muted, false));
        Switch early = new Switch(a);
        early.setText(L.t("Vorabversionen der Firmware"));
        early.setTextSize(16);
        early.setTextColor(a.getColor(R.color.text));
        early.setMinimumHeight(dp(52));
        early.setChecked(Updates.preview(a));
        early.setOnCheckedChangeListener((button, on) -> Updates.preview(a, on));
        app.addView(early);
        app.addView(Ui.text(a, L.t("Beim Suchen stehen Stabil und Vorabversion zur Wahl"), 13, R.color.muted, false));
        action(app, L.t("Nach Updates suchen"), (host.updateAvailable() ? L.t("Neue Version verfügbar · {0}", "") : "")
                + L.t("App {0}", Updates.appVersion(a)), host::checkUpdates);
    }
}
