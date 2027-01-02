package de.smartcaravan.cockpit;

import android.text.method.DigitsKeyListener;
import android.text.InputType;
import android.app.Activity;
import java.util.Locale;
import java.util.Date;
import java.text.SimpleDateFormat;
import java.nio.charset.StandardCharsets;
import java.io.OutputStream;
import java.io.IOException;
import android.provider.MediaStore;
import android.os.Environment;
import android.content.ContentValues;
import android.Manifest;
import android.bluetooth.BluetoothAdapter;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.graphics.Insets;
import android.location.LocationManager;
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.net.NetworkRequest;
import android.net.Uri;
import android.net.wifi.ScanResult;
import android.net.wifi.WifiManager;
import android.net.wifi.WifiNetworkSpecifier;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.provider.Settings;
import android.view.Gravity;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.webkit.HttpAuthHandler;
import android.webkit.JsPromptResult;
import android.webkit.JsResult;
import android.webkit.ValueCallback;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceError;
import android.webkit.WebResourceRequest;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.webkit.WebViewDatabase;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.net.HttpURLConnection;
import java.net.URL;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.function.Consumer;

/**
 * Verbindet mit dem Display, zuerst ueber Bluetooth, sonst ueber dessen WLAN, und zeigt die Werte.
 * Einstellungen und Funkupdate laufen ueber die Weboberflaeche und brauchen das WLAN.
 */
public class MainActivity extends Activity implements Screens.Host, SettingsPages.Host {
    private static final String HOST = Api.HOST;
    private static final String START = "http://" + HOST + "/";
    private static final String DEFAULT_SSID = "CaravanCockpit";
    private static final int PICK_FILE = 1;
    private static final int ASK_LOCATION = 2;
    private static final int ASK_NOTIFY = 3;
    private static final int ASK_BLUETOOTH = 4;

    private final Handler ui = new Handler(Looper.getMainLooper());
    private final Runnable retry = this::connect;

    private ConnectivityManager cm;
    private SharedPreferences prefs;
    private ConnectivityManager.NetworkCallback callback;
    private ValueCallback<Uri[]> fileCallback;
    private Network bound;        // Caravan-WLAN, nur dort laeuft die Weboberflaeche
    private Api.Link link;        // Weg fuer die Werte: Bluetooth oder WLAN
    private PhoneBle ble;
    private boolean droppedForPause;
    private Runnable afterPermission;
    private TextView pairButton;
    private TextView backButton;
    private int attempt;          // verwirft Antworten ueberholter Verbindungsversuche
    private boolean pageLoaded;
    private Sheet picker;

    private WebView web;
    private LinearLayout overlay;
    private TextView statusTitle;
    private TextView status;
    private ProgressBar busy;
    private TextView retryButton;
    private TextView chooseButton;
    private TextView demoButton;
    private LinearLayout bar;
    private LinearLayout webPane;
    private ScrollView scroll;
    private TextView offline;
    private final ExecutorService io = Executors.newSingleThreadExecutor();
    private final Runnable poll = this::poll;
    private final TextView[] tabLabels = new TextView[Screens.TABS.length];
    private final ImageView[] tabIcons = new ImageView[Screens.TABS.length];
    private Screens screens;
    private Api.Link wifiLink;
    private SettingsPages settings;
    /** Offene Einstellungsseite im Setup, -1 fuer die Uebersicht. */
    private int topic = -1;
    private Screens.Screen screen;
    private SharedPreferences view;
    private JSONObject telemetry;
    private int tab;
    private int failures;
    private boolean polling;
    private boolean resumed;
    private boolean webOpen;
    /** Am Display ausgeschaltete Module; ihre Anzeigen verschwinden statt "–" zu zeigen. */
    private Set<String> disabled = new HashSet<>();
    /** Demo-Modus: erfundene Werte statt eines Displays. */
    private boolean demo;
    private int demoAwning;
    private View demoBanner;
    /** Zustand des Victron-Reglers aus /api/status, null solange unbekannt. */
    private String victron;
    private int polls;
    private View updateDot;
    private Safety safety;
    private Charge charger;
    /** Ladesteuerung und Klima, null solange unbekannt. */
    private JSONObject charge;
    private JSONObject climate;
    private long chargeAt;
    private JSONObject warnings;
    private JSONObject checklist;
    private long warningsAt;
    private int apiLevel;
    private boolean co2Seen;
    /** Offene Unterseite der Uebersicht (Safety.WARNINGS oder CHECKLIST), -1 fuer keine. */
    private int page = -1;
    /** Quittieren aus einer Mitteilung, sobald die Verbindung steht. */
    private String pendingAck;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        cm = getSystemService(ConnectivityManager.class);
        prefs = getSharedPreferences("wlan", MODE_PRIVATE);
        view = getSharedPreferences("app", MODE_PRIVATE);
        demo = view.getBoolean("demo", false);
        demoAwning = 1;
        screens = new Screens(this, this);
        safety = new Safety(this, this);
        charger = new Charge(this, this);
        pendingAck = getIntent().getStringExtra(Alerts.EXTRA_ACK);
        getIntent().removeExtra(Alerts.EXTRA_ACK);
        settings = new SettingsPages(this, this);
        // Die Waage wird beim Ausrichten beobachtet, und ein Funkupdate darf nicht am
        // Bildschirm-Timeout haengen.
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        setContentView(buildLayout());
        open(state == null ? Screens.OVERVIEW : state.getInt("tab"));
        Updates.schedule(this);
        WhatsNew.showOnce(this, view);
        if (getIntent().getBooleanExtra(Updates.EXTRA_DOWNLOAD, false)) {
            getIntent().removeExtra(Updates.EXTRA_DOWNLOAD);
            checkUpdates(true);
        }
        if (demo || prefs.contains("ssid") || KeyVault.paired(this)) connect();
        else showStatus(L.t("Willkommen"), L.t("Kopple dein Handy per Bluetooth mit dem Display. Ohne Bluetooth geht es auch über das WLAN."), false);
    }

    /** Im Hintergrund den Platz am Display freigeben; dort passen nur zwei Handys. */
    @Override
    protected void onStop() {
        if (!isChangingConfigurations()) WatchService.visible(false);
        if (ble != null && !isChangingConfigurations()) {
            droppedForPause = true;
            release();
        }
        super.onStop();
    }

    @Override
    protected void onStart() {
        super.onStart();
        WatchService.visible(true);
        if (droppedForPause) {
            droppedForPause = false;
            connect();
        }
    }

    /** Antippen der Benachrichtigung, waehrend die App schon laeuft. */
    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        if (intent.getBooleanExtra(Updates.EXTRA_DOWNLOAD, false)) checkUpdates(true);
        String ack = intent.getStringExtra(Alerts.EXTRA_ACK);
        if (ack != null) {
            if (link != null) acknowledge(ack);
            else pendingAck = ack;
        }
    }

    @Override
    protected void onSaveInstanceState(Bundle state) {
        super.onSaveInstanceState(state);
        state.putInt("tab", tab);
    }

    @Override
    protected void onResume() {
        super.onResume();
        resumed = true;
        poll();
    }

    @Override
    protected void onPause() {
        resumed = false;
        ui.removeCallbacks(poll);
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        io.shutdownNow();
        release();
        web.destroy();
        super.onDestroy();
    }

    @Override
    @SuppressWarnings("deprecation")
    public void onBackPressed() {
        if (webOpen) {
            if (overlay.getVisibility() != View.VISIBLE && web.canGoBack()) web.goBack();
            else closeWeb();
        } else if (topic >= 0) open(Screens.SETUP);
        else if (page >= 0) open(Screens.OVERVIEW);
        else if (tab != Screens.OVERVIEW) open(Screens.OVERVIEW);
        else super.onBackPressed();
    }

    // ---------------------------------------------------------------- Aufbau

    private View buildLayout() {
        LinearLayout root = Ui.column(this);
        root.setBackgroundColor(getColor(R.color.bg));
        root.setOnApplyWindowInsetsListener(this::applyInsets);

        FrameLayout stack = new FrameLayout(this);
        LinearLayout nativePane = Ui.column(this);
        offline = Ui.text(this, L.t("Keine Antwort vom Display. Die Werte sind veraltet."), 14, R.color.warn, true);
        offline.setPadding(dp(20), dp(8), dp(20), dp(8));
        offline.setVisibility(View.GONE);
        nativePane.addView(offline);
        TextView note = Ui.text(this, L.t("Demo-Modus: Alle Werte sind erfunden."), 14, R.color.warn, true);
        note.setPadding(dp(20), dp(8), dp(20), dp(8));
        note.setVisibility(demo ? View.VISIBLE : View.GONE);
        demoBanner = note;
        nativePane.addView(note);
        scroll = new ScrollView(this);
        nativePane.addView(scroll, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1));
        stack.addView(nativePane);

        webPane = Ui.column(this);
        webPane.setBackgroundColor(getColor(R.color.bg));
        LinearLayout head = new LinearLayout(this);
        head.addView(Ui.button(this, L.t("‹ Zurück"), false, v -> closeWeb()));
        head.addView(new View(this), new LinearLayout.LayoutParams(0, 1, 1));
        head.addView(Ui.button(this, L.t("Neu laden"), false, v -> {
            if (bound == null) connectWifi();
            else web.reload();
        }));
        webPane.addView(head);
        web = new WebView(this);
        web.setBackgroundColor(getColor(R.color.bg));
        setupWeb();
        webPane.addView(web, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1));
        webPane.setVisibility(View.GONE);
        stack.addView(webPane);

        stack.addView(buildStatus());
        root.addView(stack, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1));

        View line = new View(this);
        line.setBackgroundColor(getColor(R.color.line));
        bar = new LinearLayout(this);
        bar.setBackgroundColor(getColor(R.color.surface));
        int[] icons = {R.drawable.ic_home, R.drawable.ic_level, R.drawable.ic_bolt,
                R.drawable.ic_chart, R.drawable.ic_settings};
        for (int k = 0; k < icons.length; k++) bar.addView(tabItem(k, icons[k]));
        LinearLayout bottom = Ui.column(this);
        bottom.addView(line, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(1)));
        bottom.addView(bar);
        root.addView(bottom);
        return root;
    }

    private View tabItem(int index, int icon) {
        LinearLayout item = Ui.column(this);
        item.setGravity(Gravity.CENTER);
        item.setMinimumHeight(dp(68));
        item.setBackground(Ui.pressable(this, 0, 16));
        FrameLayout symbol = new FrameLayout(this);
        ImageView image = new ImageView(this);
        image.setImageResource(icon);
        symbol.addView(image, new FrameLayout.LayoutParams(dp(24), dp(24), Gravity.CENTER));
        tabIcons[index] = image;
        if (index == Screens.SETUP) {
            updateDot = new View(this);
            updateDot.setBackground(Ui.round(this, 0xFFFF453A, 5));
            symbol.addView(updateDot, new FrameLayout.LayoutParams(dp(9), dp(9), Gravity.TOP | Gravity.END));
            updateDot.setVisibility(updateAvailable() ? View.VISIBLE : View.GONE);
        }
        item.addView(symbol, new LinearLayout.LayoutParams(dp(40), dp(28)));
        TextView caption = Ui.text(this, L.t(Screens.TABS[index]), 12, R.color.muted, true);
        caption.setGravity(Gravity.CENTER);
        caption.setMaxLines(1);
        tabLabels[index] = caption;
        item.addView(caption);
        item.setContentDescription(L.t(Screens.TABS[index]));
        item.setFocusable(true);
        item.setOnClickListener(v -> open(index));
        item.setLayoutParams(new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        return item;
    }

    // --------------------------------------------------------------- Ansichten

    @Override
    public void open(int index) {
        tab = index;
        topic = -1;
        page = -1;
        webOpen = false;
        webPane.setVisibility(View.GONE);
        for (int i = 0; i < tabLabels.length; i++) {
            int color = getColor(i == index ? R.color.tint_text : R.color.muted);
            tabIcons[i].setColorFilter(color);
            tabLabels[i].setTextColor(color);
            ((View) tabLabels[i].getParent()).setSelected(i == index);
        }
        screen = screens.build(index);
        scroll.removeAllViews();
        scroll.addView(screen.root);
        scroll.scrollTo(0, 0);
        screen.update.accept(telemetry);
        updateOverlay();
    }

    @Override
    public void settings(int which) {
        withLogin(() -> {
            open(Screens.SETUP);
            topic = which;
            showTopic();
        });
    }

    private void showTopic() {
        chargeAt = 0;
        screen = settings.build(topic);
        showSubPage(L.t("‹ Setup"), Screens.SETUP);
    }

    @Override
    public void page(int which) {
        open(Screens.OVERVIEW);
        page = which;
        screen = which >= Charge.CHARGE ? charger.build(which) : safety.build(which);
        showSubPage(L.t("‹ Übersicht"), Screens.OVERVIEW);
        if (which == Safety.CHECKLIST) loadChecklist();
        if (which >= Charge.CHARGE) chargeAt = 0;
    }

    private void showSubPage(String label, int parent) {
        LinearLayout box = Ui.column(this);
        TextView back = Ui.button(this, label, false, v -> open(parent));
        box.addView(back, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT,
                LinearLayout.LayoutParams.WRAP_CONTENT));
        box.addView(screen.root);
        scroll.removeAllViews();
        scroll.addView(box);
        scroll.scrollTo(0, 0);
        screen.update.accept(telemetry);
        updateOverlay();
    }

    @Override
    public void api(String method, String path, JSONObject body, Consumer<JSONObject> done, Consumer<String> failed) {
        final Api.Link way = link;
        final String secret = password();
        final Consumer<String> report = failed != null ? failed : problem -> message(L.t("Hat nicht geklappt"), problem);
        if (way == null) {
            report.accept(L.t("Keine Verbindung zum Display"));
            return;
        }
        io.execute(() -> {
            try {
                String text = way.send(method, path, body == null ? null : body.toString(), secret);
                JSONObject answer = text.trim().startsWith("{") ? new JSONObject(text) : new JSONObject();
                ui.post(() -> done.accept(answer));
            } catch (Api.Unauthorized e) {
                ui.post(() -> {
                    logout();
                    report.accept(e.getMessage());
                });
            } catch (Exception e) {
                ui.post(() -> report.accept(String.valueOf(e.getMessage())));
            }
        });
    }

    /** Der zweite Temperaturfuehler heisst wie am Display; 0 "Innen 2", 1 "Vorzelt". */
    @Override
    public String awningName() {
        return (demo ? demoAwning : view.getInt("awning_label", 0)) == 1 ? L.t("Vorzelt") : L.t("Innen 2");
    }

    @Override
    public void awningName(int value) {
        if (demo) demoAwning = value;
        else view.edit().putInt("awning_label", value).apply();
    }

    @Override
    public void saveFile(String name, String type, String content) {
        ContentValues values = new ContentValues();
        values.put(MediaStore.Downloads.DISPLAY_NAME, name);
        values.put(MediaStore.Downloads.MIME_TYPE, type);
        values.put(MediaStore.Downloads.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS);
        try {
            Uri target = getContentResolver().insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, values);
            if (target == null) throw new IOException(L.t("Datei konnte nicht angelegt werden"));
            try (OutputStream out = getContentResolver().openOutputStream(target)) {
                out.write(content.getBytes(StandardCharsets.UTF_8));
            }
            toast(L.t("Unter Downloads gespeichert: {0}", name));
        } catch (Exception e) {
            message(L.t("Speichern ging nicht"), String.valueOf(e.getMessage()));
        }
    }

    /** Die Verlaufsdaten als Tabelle fuer deutsches Excel: Semikolon und Dezimalkomma. */
    @Override
    public void saveCsv(int days, JSONObject data) {
        if (data == null) return;
        String[] keys = {"inside", "awning", "outside", "battery", "solar", "shore", "water", "pressure"};
        StringBuilder csv = new StringBuilder("\uFEFF" + L.t("Zeit;Innen 1 (°C);{0} (°C);Außen (°C);Batterie (%);Solar (W);Landstrom (W);Wasser (l);Luftdruck (hPa)", awningName()) + "\n");
        if (data.has("co2")) {
            keys = java.util.Arrays.copyOf(keys, keys.length + 1);
            keys[keys.length - 1] = "co2";
            csv.insert(csv.length() - 1, L.column() + "CO2 (ppm)");
        }
        JSONArray first = data.optJSONArray("inside");
        int count = first == null ? 0 : first.length();
        long from = data.optLong("chart_start"), to = data.optLong("window_end");
        SimpleDateFormat time = new SimpleDateFormat(L.timePattern(), L.locale());
        for (int i = 0; i < count; i++) {
            // Ohne gestellte Uhr gibt es keine Zeit, nur die Nummer des Messpunkts.
            if (from > 1700000000L && to > from) {
                csv.append(time.format(new Date((from + (to - from) * i / Math.max(1, count - 1)) * 1000)));
            } else {
                csv.append(i + 1);
            }
            for (String key : keys) {
                JSONArray values = data.optJSONArray(key);
                csv.append(L.column());
                if (values != null && !values.isNull(i)) {
                    csv.append(String.valueOf(values.optDouble(i)).replace('.', L.decimal()));
                }
            }
            csv.append('\n');
        }
        saveFile("caravan-verlauf-" + (days == 1 ? "24h" : "7-tage") + ".csv", "text/csv", csv.toString());
    }

    /** Die Verbindungsansicht liegt ueber allem ausser dem Setup, das auch ohne Display nutzbar ist. */
    private void updateOverlay() {
        boolean needed = webOpen ? bound == null : link == null && tab != Screens.SETUP;
        backButton.setVisibility(webOpen ? View.VISIBLE : View.GONE);
        overlay.setVisibility(needed ? View.VISIBLE : View.GONE);
    }

    private void poll() {
        ui.removeCallbacks(poll);
        final Api.Link way = link;
        if (!resumed || way == null || polling || webOpen) return;
        polling = true;
        final boolean modules = polls++ % 5 == 0;
        // Alle 5 s und nur, solange Karten oder Seiten zu sehen sind.
        final boolean watching = (tab == Screens.OVERVIEW || tab == Screens.SETUP && topic == 4) && System.currentTimeMillis() - chargeAt >= 4500;
        io.execute(() -> {
            JSONObject fresh = null;
            try {
                if (modules) {
                    String status = way.get("/api/status", null);
                    Set<String> off = disabledModules(status);
                    String solar = moduleState(status, L.t("Victron Solar"));
                    ui.post(() -> {
                        disabled = off;
                        victron = solar;
                    });
                    String secret = password();
                    if (demo || way != wifiLink || secret != null) {
                        try {
                            JSONObject config = new JSONObject(way.get("/api/config", secret));
                            ui.post(() -> awningName(config.optInt("awning_label")));
                        } catch (Exception e) {
                            // Dann bleibt der zuletzt bekannte Name.
                        }
                    }
                }
                fresh = new JSONObject(way.get("/api/telemetry", null));
                if (fresh.optInt("api_level") >= 2 && polls % 3 == 0) safetyData(way);
                if (watching && fresh.optInt("api_level") >= 3) chargeData(way);
            } catch (Exception e) {
                // Zaehlt unten als Fehlversuch.
            }
            final JSONObject result = fresh;
            ui.post(() -> {
                polling = false;
                if (way == link) received(result);
                if (resumed) ui.postDelayed(poll, 2000);
            });
        });
    }

    /** Warnliste und Stand der Checkliste; laeuft im Netz-Thread. */
    private void safetyData(Api.Link way) {
        try {
            JSONObject list = new JSONObject(way.get("/api/warnings", password()));
            ui.post(() -> {
                if (way != link) return;
                warnings = list;
                warningsAt = System.currentTimeMillis();
                Alerts.announce(this, list);
                screen.update.accept(telemetry);
            });
        } catch (Exception e) {
            // Der letzte Stand bleibt stehen, mit seiner Uhrzeit.
        }
        String secret = password();
        if (!demo && way == wifiLink && secret == null) return;
        try {
            JSONObject list = new JSONObject(way.get("/api/checklist", secret));
            ui.post(() -> {
                if (way != link) return;
                checklist = list;
                screen.update.accept(telemetry);
            });
        } catch (Exception e) {
            // Beim naechsten Durchgang.
        }
    }

    /** Stand von Ladesteuerung und Klima; laeuft im Netz-Thread. */
    private void chargeData(Api.Link way) {
        String secret = password();
        if (!demo && way == wifiLink && secret == null) return;
        for (String path : new String[]{"/api/charge", "/api/climate"}) {
            try {
                JSONObject answer = new JSONObject(way.get(path, secret));
                ui.post(() -> {
                    if (way != link) return;
                    if (path.endsWith("charge")) charge = answer;
                    else climate = answer;
                    chargeAt = System.currentTimeMillis();
                    screen.update.accept(telemetry);
                });
            } catch (Exception e) {
                // Beim naechsten Durchgang.
            }
        }
    }

    @Override
    public JSONObject charge() {
        return charge;
    }

    @Override
    public JSONObject climate() {
        return climate;
    }

    @Override
    public boolean online() {
        return link != null && failures < 3;
    }

    @Override
    public void refresh() {
        // Die offene Seite neu aufbauen, etwa um einen Schalter zurueckzusetzen.
        if (page >= Charge.CHARGE) {
            screen = charger.build(page);
            showSubPage(L.t("‹ Übersicht"), Screens.OVERVIEW);
        }
    }

    @Override
    public void command(String method, String path, JSONObject body) {
        command(method, path, body, true);
    }

    private void command(String method, String path, JSONObject body, boolean mayRetry) {
        final Api.Link way = link;
        final String secret = password();
        if (way == null) {
            message(L.t("Hat nicht geklappt"), L.t("Keine Verbindung zum Display"));
            return;
        }
        io.execute(() -> {
            try {
                JSONObject answer = new JSONObject(way.send(method, path, body.toString(), secret));
                ui.post(() -> {
                    if (path.startsWith("/api/charge")) charge = answer;
                    else climate = answer;
                    screen.update.accept(telemetry);
                });
            } catch (Api.Unauthorized e) {
                ui.post(() -> {
                    logout();
                    message(L.t("Hat nicht geklappt"), e.getMessage());
                });
            } catch (Api.Refused e) {
                // 409 bei der Abfahrt: dem Display fehlt die Uhrzeit.
                if (e.status == 409 && body.has("departure") && mayRetry) {
                    try {
                        way.send("PUT", "/api/time", "{\"epoch\":" + System.currentTimeMillis() / 1000 + "}", secret);
                        ui.post(() -> command(method, path, body, false));
                        return;
                    } catch (Exception clock) {
                        // Dann gilt die Meldung unten.
                    }
                }
                ui.post(() -> refused(path, body, e));
            } catch (Exception e) {
                ui.post(() -> message(L.t("Hat nicht geklappt"), String.valueOf(e.getMessage())));
            }
        });
    }

    private void refused(String path, JSONObject body, Api.Refused e) {
        String text = e.getMessage();
        if (e.status == 409) {
            text = L.t(path.endsWith("climate") ? "Die Klimasteuerung ist am Display nicht eingeschaltet."
                    : "Dem Display fehlt die Uhrzeit.");
        } else if (e.status == 422 && body.has("departure")) {
            text = L.t("Die Abfahrt muss in der Zukunft liegen, höchstens ein Jahr voraus.");
        } else if (e.status == 422 && body.has("profile")) {
            text = L.t("Erst muss der Schalttest bestanden sein.");
        } else if (e.status == 422 && path.endsWith("action")) {
            text = L.t("Das geht gerade nicht.");
        }
        message(L.t("Hat nicht geklappt"), text);
        chargeAt = 0;
        refresh();
    }

    private void loadChecklist() {
        final Api.Link way = link;
        if (way != null && loggedIn()) io.execute(() -> safetyData(way));
    }

    @Override
    public void shellys(LinearLayout into) {
        charger.shellyCard(into);
    }

    @Override
    public int apiLevel() {
        return apiLevel;
    }

    @Override
    public boolean hasCo2() {
        return co2Seen;
    }

    @Override
    public JSONObject warnings() {
        return warnings;
    }

    @Override
    public String warningsStand() {
        if (warnings == null || failures < 3 && link != null) return null;
        return new SimpleDateFormat("HH:mm", L.locale()).format(new Date(warningsAt));
    }

    @Override
    public void acknowledge(String id) {
        withLogin(() -> {
            try {
                api("POST", "/api/warnings/ack", new JSONObject().put("id", id), list -> {
                    if (list.has("warnings")) {
                        warnings = list;
                        Alerts.announce(this, list);
                    }
                    screen.update.accept(telemetry);
                }, problem -> {
                    // 404: schon beendet. Die naechste Abfrage zeigt den neuen Stand.
                    toast(problem);
                });
            } catch (JSONException e) {
                throw new IllegalStateException(e);
            }
        });
    }

    @Override
    public JSONObject checklist() {
        return checklist;
    }

    @Override
    public void checklist(String command, JSONObject body) {
        api("POST", "/api/checklist/" + command, body, list -> {
            checklist = list;
            screen.update.accept(telemetry);
        }, problem -> {
            message(L.t("Hat nicht geklappt"), problem);
            // Die Anzeige wieder auf den Stand des Displays bringen.
            if (page == Safety.CHECKLIST) page(Safety.CHECKLIST);
        });
    }

    @Override
    public JSONObject telemetry() {
        return telemetry;
    }

    @Override
    public boolean background() {
        return WatchService.wanted(this);
    }

    @Override
    public void background(boolean on) {
        view.edit().putBoolean("background", on).apply();
        if (on && !KeyVault.paired(this)) {
            message(L.t("Erst koppeln"), L.t("Die Überwachung im Hintergrund geht nur über Bluetooth."));
        }
        if (on && Build.VERSION.SDK_INT >= 33) {
            requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS}, ASK_NOTIFY);
        }
        WatchService.update(this);
    }

    private void received(JSONObject fresh) {
        if (fresh != null) {
            failures = 0;
            apiLevel = fresh.optInt("api_level");
            co2Seen = apiLevel >= 2 && fresh.optJSONObject("co2") != null;
            if (pendingAck != null) {
                String id = pendingAck;
                pendingAck = null;
                acknowledge(id);
            }
            JSONObject valid = fresh.optJSONObject("valid");
            if (valid != null) {
                // Ob die Solarwerte aktuell sind, entscheidet der Modulzustand, nicht die Ladephase.
                if (victron != null && valid.has("solar")) {
                    try {
                        valid.put("solar", valid.optBoolean("link", true)
                                && !victron.equals("Offline") && !victron.equals("Ungültig"));
                    } catch (JSONException e) {
                        // Ein Wahrheitswert laesst sich immer eintragen.
                    }
                }
                for (String module : disabled) valid.remove(module);
            }
            telemetry = fresh;
            screen.update.accept(telemetry);
        } else {
            failures++;
        }
        offline.setVisibility(failures >= 3 ? View.VISIBLE : View.GONE);
    }

    private static String moduleState(String json, String name) throws JSONException {
        JSONArray modules = new JSONObject(json).getJSONArray("modules");
        for (int i = 0; i < modules.length(); i++) {
            JSONObject module = modules.getJSONObject(i);
            if (name.equals(module.optString("name"))) return module.optString("state");
        }
        return null;
    }

    /** /api/status nennt die Module mit ihren deutschen Namen. */
    private static Set<String> disabledModules(String json) throws JSONException {
        String[][] names = {{L.t("Innentemperatur"), "inside"}, {L.t("Außentemperatur"), "outside"},
                {L.t("Vorzelttemperatur"), "awning"}, {L.t("Frischwassertank"), "water"}, {L.t("Wasserwaage"), "level"},
                {L.t("JBD-BMS"), "battery"}, {L.t("Victron Solar"), "solar"}, {L.t("Landstrom"), "shore"}, {L.t("Gas"), "gas"}};
        JSONArray modules = new JSONObject(json).getJSONArray("modules");
        Set<String> off = new HashSet<>();
        for (int i = 0; i < modules.length(); i++) {
            JSONObject module = modules.getJSONObject(i);
            if (!L.t("Deaktiviert").equals(module.optString("state"))) continue;
            for (String[] name : names) {
                if (name[0].equals(module.optString("name"))) off.add(name[1]);
            }
        }
        return off;
    }

    private String password() {
        return view.getString("password", null);
    }

    /** Fuehrt etwas aus, wofuer das Display eine Anmeldung verlangt. */
    private void withLogin(Runnable then) {
        if (loggedIn()) {
            then.run();
            return;
        }
        Sheet sheet = new Sheet(this, L.t("Anmelden"),
                L.t("Gib das Passwort für die Einstellungen ein, das am Display gesetzt wurde."));
        EditText pass = sheet.field(L.t("Passwort"), "", true);
        sheet.showPassword(pass);
        sheet.primary(L.t("Anmelden"), () -> {
            String secret = pass.getText().toString();
            if (secret.isEmpty()) {
                pass.setError(L.t("Bitte ausfüllen"));
                return;
            }
            final Api.Link way = link;
            if (way == null) {
                pass.setError(L.t("Keine Verbindung zum Display"));
                return;
            }
            io.execute(() -> {
                try {
                    // Jede geschuetzte Seite taugt zum Pruefen; diese aendert nichts.
                    way.get("/api/config", secret);
                    ui.post(() -> {
                        view.edit().putString("password", secret).apply();
                        sheet.dismiss();
                        then.run();
                    });
                } catch (Exception e) {
                    ui.post(() -> pass.setError(e.getMessage()));
                }
            });
        }).cancel(L.t("Abbrechen")).show();
    }

    private void send(String path, String done) {
        final Api.Link way = link;
        if (way == null) {
            toast(L.t("Keine Verbindung zum Display"));
            return;
        }
        final String secret = password();
        io.execute(() -> {
            try {
                way.post(path, secret);
                ui.post(() -> toast(done));
            } catch (Api.Unauthorized e) {
                ui.post(() -> {
                    logout();
                    message(L.t("Anmeldung nötig"), e.getMessage());
                });
            } catch (Exception e) {
                ui.post(() -> message(L.t("Hat nicht geklappt"), e.getMessage()));
            }
        });
    }

    @Override
    public void confirm(String title, String text, String label, Runnable action) {
        Sheet sheet = new Sheet(this, title, text);
        sheet.primary(label, () -> {
            sheet.dismiss();
            action.run();
        }).cancel(L.t("Abbrechen")).show();
    }

    @Override
    public void zeroLevel() {
        withLogin(() -> confirm(L.t("Nullpunkt setzen"),
                L.t("Die aktuelle Lage des Wagens wird als waagerecht gespeichert."), L.t("Speichern"),
                () -> send("/api/level/zero", L.t("Nullpunkt gespeichert"))));
    }

    @Override
    public void trip(boolean start) {
        withLogin(() -> {
            if (start) askPrice();
            else confirm(L.t("Urlaub beenden"), L.t("Die Urlaubswerte bleiben stehen."), L.t("Beenden"),
                    () -> send("/api/trip/stop", L.t("Urlaub beendet")));
        });
    }

    /** Wie am Display: vor dem Start fragen, ob der Strompreis fuer diesen Urlaub stimmt. */
    private void askPrice() {
        double price = telemetry == null ? Double.NaN : telemetry.optDouble("energy_price");
        if (Double.isNaN(price) || price <= 0) {
            enterPrice(price);
            return;
        }
        Sheet sheet = new Sheet(this, L.t("Urlaub starten"), L.t("Ist der Strompreis für diesen Urlaub in Ordnung?"));
        sheet.body.addView(Ui.text(this, L.t("{0} € je kWh", String.format(L.locale(), "%.2f", price)), 34,
                R.color.text, true), Ui.wide(this, 12));
        sheet.body.addView(Ui.text(this, L.t("Damit werden die Stromkosten dieses Urlaubs berechnet. Die Urlaubswerte beginnen wieder bei null."),
                13, R.color.muted, false), Ui.wide(this, 8));
        sheet.primary(L.t("Ja, Urlaub starten"), () -> {
            sheet.dismiss();
            send("/api/trip/start", L.t("Urlaub gestartet"));
        }).secondary(L.t("Preis ändern"), () -> {
            sheet.dismiss();
            enterPrice(price);
        }).cancel(L.t("Abbrechen")).show();
    }

    private void enterPrice(double price) {
        Sheet sheet = new Sheet(this, L.t("Strompreis für diesen Urlaub"), L.t("Erlaubt sind {0} bis {1}.",
                String.format(L.locale(), "%.2f", 0.01), String.format(L.locale(), "%.2f", 10.0)));
        EditText euro = sheet.field(L.t("Euro je kWh"),
                Double.isNaN(price) || price <= 0 ? "" : String.format(L.locale(), "%.2f", price), false);
        euro.setInputType(InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_FLAG_DECIMAL);
        // Auf Deutsch tippt man ein Komma.
        euro.setKeyListener(DigitsKeyListener.getInstance("0123456789.,"));
        sheet.primary(L.t("Speichern und starten"), () -> {
            double value;
            try {
                value = Double.parseDouble(euro.getText().toString().trim().replace(',', '.'));
            } catch (NumberFormatException e) {
                value = 0;
            }
            if (!(value >= 0.01 && value <= 10)) {
                euro.setError(L.t("Erlaubt sind {0} bis {1}.", String.format(L.locale(), "%.2f", 0.01),
                        String.format(L.locale(), "%.2f", 10.0)));
                return;
            }
            sheet.dismiss();
            try {
                // Erst wenn das Display den Preis angenommen hat, beginnt der Urlaub.
                api("PUT", "/api/config/energy", new JSONObject().put("price", value),
                        answer -> send("/api/trip/start", L.t("Urlaub gestartet")), null);
            } catch (JSONException e) {
                throw new IllegalStateException(e);
            }
        }).cancel(L.t("Abbrechen")).show();
    }

    @Override
    public void history(int days, Consumer<JSONObject> result, Consumer<String> failed) {
        final Api.Link way = link;
        final String secret = password();
        if (way == null) {
            failed.accept(L.t("Keine Verbindung zum Display"));
            return;
        }
        io.execute(() -> {
            try {
                JSONObject data = new JSONObject(way.get("/api/history?days=" + days, secret));
                ui.post(() -> result.accept(data));
            } catch (Api.Unauthorized e) {
                ui.post(() -> {
                    logout();
                    failed.accept(e.getMessage());
                });
            } catch (Exception e) {
                ui.post(() -> failed.accept(String.valueOf(e.getMessage())));
            }
        });
    }

    @Override
    public void login() {
        withLogin(() -> open(tab));
    }

    @Override
    public boolean loggedIn() {
        return demo || ble != null && link != null || password() != null;
    }

    @Override
    public boolean savedPassword() {
        return password() != null;
    }

    @Override
    public void logout() {
        view.edit().remove("password").apply();
        if (tab == Screens.SETUP) open(tab);
    }

    @Override
    public int layout() {
        return view.getInt("layout", 2);
    }

    @Override
    public void layout(int value) {
        view.edit().putInt("layout", value).apply();
    }

    @Override
    public boolean demo() {
        return demo;
    }

    @Override
    public void demo(boolean on) {
        warnings = null;
        checklist = null;
        charge = null;
        climate = null;
        chargeAt = 0;
        apiLevel = 0;
        co2Seen = false;
        if (demo == on) return;
        demo = on;
        demoAwning = 1;
        view.edit().putBoolean("demo", on).apply();
        demoBanner.setVisibility(on ? View.VISIBLE : View.GONE);
        disabled = new HashSet<>();
        victron = null;
        polls = 0;
        release();
        if (on || prefs.contains("ssid") || KeyVault.paired(this)) connect();
        else showStatus(L.t("Willkommen"), L.t("Kopple dein Handy per Bluetooth mit dem Display. Ohne Bluetooth geht es auch über das WLAN."), false);
        open(tab);
    }

    @Override
    public void webInterface() {
        if (demo) {
            message(L.t("Funkupdate"), L.t("In der Demo gibt es kein Display, das aktualisiert werden kann."));
            return;
        }
        webOpen = true;
        webPane.setVisibility(View.VISIBLE);
        updateOverlay();
        if (bound == null) {
            // Die Weboberflaeche geht nur ueber das WLAN, auch wenn die Werte ueber Bluetooth kommen.
            connectWifi();
            return;
        }
        if (pageLoaded) web.reload();
        else web.loadUrl(START);
    }

    private void closeWeb() {
        open(tab);
        if (KeyVault.paired(this) && ble == null) connect();
        else poll();
    }

    @Override
    public void chooseWifi() {
        demo(false);
        showSetup();
    }

    @Override
    public void checkUpdates() {
        checkUpdates(true);
    }

    @Override
    public String wifiName() {
        return prefs.getString("ssid", L.t("Noch keins gewählt"));
    }

    @Override
    public boolean updateAvailable() {
        return Updates.prefs(this).getBoolean("available", false);
    }

    private View buildStatus() {
        overlay = Ui.column(this);
        overlay.setGravity(Gravity.CENTER);
        overlay.setPadding(dp(32), dp(24), dp(32), dp(24));
        overlay.setBackgroundColor(getColor(R.color.bg));

        ImageView symbol = new ImageView(this);
        symbol.setImageResource(R.drawable.ic_wifi);
        symbol.setColorFilter(getColor(R.color.tint_text));
        symbol.setPadding(dp(24), dp(24), dp(24), dp(24));
        symbol.setBackground(Ui.round(this, getColor(R.color.soft), 48));
        overlay.addView(symbol, new LinearLayout.LayoutParams(dp(96), dp(96)));

        statusTitle = Ui.text(this, "", 24, R.color.text, true);
        statusTitle.setGravity(Gravity.CENTER);
        statusTitle.setAccessibilityHeading(true);
        overlay.addView(statusTitle, Ui.wide(this, 24));
        status = Ui.text(this, "", 16, R.color.muted, false);
        status.setGravity(Gravity.CENTER);
        status.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        overlay.addView(status, Ui.wide(this, 8));

        busy = new ProgressBar(this);
        overlay.addView(busy, new LinearLayout.LayoutParams(dp(40), dp(72)));

        retryButton = Ui.button(this, L.t("Erneut verbinden"), true, v -> {
            if (webOpen) connectWifi();
            else connect();
        });
        overlay.addView(retryButton, Ui.wide(this, 32));
        pairButton = Ui.button(this, L.t("Mit Bluetooth koppeln"), true, v -> pairBluetooth());
        overlay.addView(pairButton, Ui.wide(this, 8));
        demoButton = Ui.button(this, L.t("Demo ansehen"), false, v -> demo(true));
        overlay.addView(demoButton, Ui.wide(this, 8));
        chooseButton = Ui.button(this, L.t("Anderes WLAN wählen"), false, v -> showSetup());
        overlay.addView(chooseButton, Ui.wide(this, 8));
        overlay.addView(Ui.button(this, L.t("WLAN-Einstellungen des Handys"), false,
                v -> startActivity(new Intent(Settings.ACTION_WIFI_SETTINGS))), Ui.wide(this, 0));
        backButton = Ui.button(this, L.t("Zurück zur App"), false, v -> closeWeb());
        overlay.addView(backButton, Ui.wide(this, 0));
        return overlay;
    }

    @SuppressWarnings("deprecation")
    private WindowInsets applyInsets(View view, WindowInsets insets) {
        boolean keyboard = false;
        if (Build.VERSION.SDK_INT >= 30) {
            Insets i = insets.getInsets(WindowInsets.Type.systemBars()
                    | WindowInsets.Type.displayCutout() | WindowInsets.Type.ime());
            view.setPadding(i.left, i.top, i.right, i.bottom);
            keyboard = insets.isVisible(WindowInsets.Type.ime());
        } else {
            view.setPadding(insets.getSystemWindowInsetLeft(), insets.getSystemWindowInsetTop(),
                    insets.getSystemWindowInsetRight(), insets.getSystemWindowInsetBottom());
        }
        // Bei offener Tastatur braucht die Seite den Platz.
        ((View) bar.getParent()).setVisibility(keyboard ? View.GONE : View.VISIBLE);
        return insets;
    }

    private int dp(int value) {
        return Ui.dp(this, value);
    }

    // --------------------------------------------------------------- WebView

    private void setupWeb() {
        web.getSettings().setJavaScriptEnabled(true);
        web.getSettings().setDomStorageEnabled(true);

        web.setWebViewClient(new WebViewClient() {
            @Override
            public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
                return !HOST.equals(request.getUrl().getAuthority());
            }

            @Override
            public void onPageFinished(WebView view, String url) {
                pageLoaded = true;
                readInstalled();
            }

            @Override
            public void onReceivedError(WebView view, WebResourceRequest request,
                                        WebResourceError error) {
                if (request.isForMainFrame()) {
                    pageLoaded = false;
                    showStatus(L.t("Seite nicht erreichbar"), String.valueOf(error.getDescription()), false);
                }
            }

            @Override
            public void onReceivedHttpAuthRequest(WebView view, HttpAuthHandler handler,
                                                  String host, String realm) {
                askPassword(handler, host, realm);
            }
        });

        // WebChromeClient liefert auch die confirm()-Rueckfragen der Seite.
        web.setWebChromeClient(new WebChromeClient() {
            @Override
            public boolean onShowFileChooser(WebView view, ValueCallback<Uri[]> result,
                                             FileChooserParams params) {
                if (fileCallback != null) fileCallback.onReceiveValue(null);
                fileCallback = result;
                // ".scu" hat keinen MIME-Typ; deshalb alle Dateien anbieten.
                Intent pick = new Intent(Intent.ACTION_OPEN_DOCUMENT)
                        .addCategory(Intent.CATEGORY_OPENABLE)
                        .setType("*/*");
                startActivityForResult(pick, PICK_FILE);
                return true;
            }

            @Override
            public boolean onJsAlert(WebView view, String url, String text, JsResult result) {
                Sheet sheet = new Sheet(MainActivity.this, L.t("Hinweis"), text);
                sheet.dialog.setOnCancelListener(d -> result.cancel());
                sheet.primary(L.t("OK"), () -> {
                    result.confirm();
                    sheet.dismiss();
                }).show();
                return true;
            }

            @Override
            public boolean onJsConfirm(WebView view, String url, String text, JsResult result) {
                Sheet sheet = new Sheet(MainActivity.this, L.t("Bitte bestätigen"), text);
                sheet.dialog.setOnCancelListener(d -> result.cancel());
                sheet.primary(L.t("Fortfahren"), () -> {
                    result.confirm();
                    sheet.dismiss();
                }).cancel(L.t("Abbrechen")).show();
                return true;
            }

            @Override
            public boolean onJsPrompt(WebView view, String url, String text, String initial,
                                      JsPromptResult result) {
                Sheet sheet = new Sheet(MainActivity.this, L.t("Eingabe"), null);
                boolean secret = text.startsWith(L.t("Passwort"));
                EditText input = sheet.field(text, initial == null ? "" : initial, secret);
                if (secret) sheet.showPassword(input);
                sheet.dialog.setOnCancelListener(d -> result.cancel());
                sheet.primary(L.t("OK"), () -> {
                    result.confirm(input.getText().toString());
                    sheet.dismiss();
                }).cancel(L.t("Abbrechen")).show();
                return true;
            }
        });
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        if (request != PICK_FILE || fileCallback == null) return;
        Uri uri = result == RESULT_OK && data != null ? data.getData() : null;
        fileCallback.onReceiveValue(uri == null ? null : new Uri[]{uri});
        fileCallback = null;
    }

    @SuppressWarnings("deprecation")
    private void askPassword(HttpAuthHandler handler, String host, String realm) {
        WebViewDatabase db = WebViewDatabase.getInstance(this);
        String[] saved = db.getHttpAuthUsernamePassword(host, realm);
        // false bedeutet: die gespeicherten Daten wurden gerade abgelehnt.
        if (saved != null && handler.useHttpAuthUsernamePassword()) {
            handler.proceed(saved[0], saved[1]);
            return;
        }
        Sheet sheet = new Sheet(this, L.t("Einstellungen entsperren"),
                L.t("Melde dich mit dem Passwort an, das am Display gesetzt wurde."));
        EditText user = sheet.field(L.t("Benutzername"), "admin", false);
        EditText pass = sheet.field(L.t("Passwort"), "", true);
        sheet.showPassword(pass);
        Switch keep = sheet.toggle(L.t("Auf diesem Handy merken"));
        sheet.dialog.setCancelable(false);
        sheet.primary(L.t("Anmelden"), () -> {
            String u = user.getText().toString();
            String p = pass.getText().toString();
            if (keep.isChecked()) db.setHttpAuthUsernamePassword(host, realm, u, p);
            handler.proceed(u, p);
            sheet.dismiss();
        }).secondary(L.t("Abbrechen"), () -> {
            handler.cancel();
            sheet.dismiss();
            web.loadUrl(START);
        }).show();
    }

    // ------------------------------------------------------------------ WLAN

    /** Android gibt die Liste der Netze nur mit Standortberechtigung heraus. */
    private void showSetup() {
        if (checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION)
                == PackageManager.PERMISSION_GRANTED) {
            showPicker();
        } else {
            requestPermissions(new String[]{Manifest.permission.ACCESS_FINE_LOCATION,
                    Manifest.permission.ACCESS_COARSE_LOCATION}, ASK_LOCATION);
        }
    }

    @Override
    public void onRequestPermissionsResult(int request, String[] names, int[] results) {
        if (request == ASK_BLUETOOTH) {
            Runnable then = afterPermission;
            afterPermission = null;
            if (bluetoothAllowed() && then != null) then.run();
            else message(L.t("Bluetooth"), L.t("Ohne die Berechtigung geht die Verbindung nur über das WLAN."));
            return;
        }
        if (request != ASK_LOCATION || results.length == 0) return;
        if (checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION)
                == PackageManager.PERMISSION_GRANTED) {
            showPicker();
        } else {
            askNetwork(null);   // ohne Berechtigung bleibt das Eintippen
        }
    }

    @SuppressWarnings("deprecation")
    private void showPicker() {
        if (picker != null) picker.dismiss();
        WifiManager wifi = getApplicationContext().getSystemService(WifiManager.class);
        Sheet sheet = new Sheet(this, L.t("Caravan-WLAN"), null);
        picker = sheet;
        TextView hint = Ui.text(this, "", 15, R.color.muted, false);
        sheet.body.addView(hint, Ui.wide(this, 8));
        if (!wifi.isWifiEnabled()) {
            sheet.body.addView(Ui.button(this, L.t("WLAN einschalten"), false,
                    v -> startActivity(new Intent(Settings.Panel.ACTION_WIFI))), Ui.wide(this, 4));
        }
        if (!getSystemService(LocationManager.class).isLocationEnabled()) {
            sheet.body.addView(Ui.button(this, L.t("Standort einschalten"), false, v -> startActivity(
                    new Intent(Settings.ACTION_LOCATION_SOURCE_SETTINGS))), Ui.wide(this, 4));
        }
        LinearLayout list = Ui.column(this);
        sheet.body.addView(list, Ui.wide(this, 8));

        Runnable fill = () -> {
            String saved = prefs.getString("ssid", null);
            // Je Name nur der staerkste Zugangspunkt.
            Map<String, Integer> found = new HashMap<>();
            for (ScanResult r : wifi.getScanResults()) {
                if (r.SSID == null || r.SSID.isEmpty()) continue;
                Integer old = found.get(r.SSID);
                if (old == null || r.level > old) found.put(r.SSID, r.level);
            }
            List<String> names = new ArrayList<>(found.keySet());
            names.sort((x, y) -> x.equals(saved) ? -1 : y.equals(saved) ? 1
                    : found.get(y) - found.get(x));
            list.removeAllViews();
            for (String name : names) {
                int bars = WifiManager.calculateSignalLevel(found.get(name), 4) + 1;
                sheet.row(list, name, name.equals(saved) ? L.t("Gespeichert") : null, signal(bars), () -> {
                    sheet.dismiss();
                    askNetwork(name);
                }).setContentDescription(name + L.t(", Signal {0} von 4", bars)
                        + (name.equals(saved) ? L.t(", gespeichert") : ""));
            }
            hint.setText(names.isEmpty()
                    ? L.t("Suche läuft. WLAN und Standort müssen eingeschaltet sein.")
                    : L.t("Tippe auf das WLAN deines Displays."));
        };

        BroadcastReceiver receiver = new BroadcastReceiver() {
            @Override
            public void onReceive(Context context, Intent intent) {
                fill.run();
            }
        };
        IntentFilter filter = new IntentFilter(WifiManager.SCAN_RESULTS_AVAILABLE_ACTION);
        if (Build.VERSION.SDK_INT >= 33) registerReceiver(receiver, filter, Context.RECEIVER_NOT_EXPORTED);
        else registerReceiver(receiver, filter);
        sheet.dialog.setOnDismissListener(d -> unregisterReceiver(receiver));

        sheet.primary(L.t("Neu suchen"), () -> {
            wifi.startScan();   // Android begrenzt das auf vier Suchen in zwei Minuten
            fill.run();
        }).secondary(L.t("Name eintippen"), () -> {
            sheet.dismiss();
            askNetwork(null);
        }).cancel(L.t("Abbrechen"));
        fill.run();
        wifi.startScan();
        sheet.show();
    }

    /** Vier Balken wie am Display. */
    private View signal(int bars) {
        LinearLayout box = new LinearLayout(this);
        box.setGravity(Gravity.BOTTOM);
        for (int i = 1; i <= 4; i++) {
            View bar = new View(this);
            bar.setBackground(Ui.round(this, getColor(i <= bars ? R.color.text : R.color.line), 2));
            LinearLayout.LayoutParams size = new LinearLayout.LayoutParams(dp(4), dp(4 + 4 * i));
            size.leftMargin = dp(3);
            box.addView(bar, size);
        }
        return box;
    }

    /** Fragt das Passwort ab; ohne Vorgabe auch den Namen. */
    private void askNetwork(String chosen) {
        String saved = prefs.getString("ssid", DEFAULT_SSID);
        Sheet sheet = new Sheet(this, chosen != null ? chosen : L.t("Caravan-WLAN"), null);
        EditText ssid = chosen != null ? null : sheet.field(L.t("WLAN-Name des Displays"), saved, false);
        EditText pass = sheet.field(L.t("WLAN-Passwort"),
                chosen == null || chosen.equals(saved) ? prefs.getString("pass", "") : "", true);
        sheet.showPassword(pass);
        sheet.primary(L.t("Speichern und verbinden"), () -> {
            String name = chosen != null ? chosen : ssid.getText().toString().trim();
            String secret = pass.getText().toString();
            if (name.isEmpty()) ssid.setError(L.t("Bitte ausfüllen"));
            else if (secret.length() < 8 || secret.length() > 63) pass.setError(L.t("8 bis 63 Zeichen"));
            else {
                prefs.edit().putString("ssid", name).putString("pass", secret).apply();
                sheet.dismiss();
                // Direkt anfordern: sonst gewaenne ein noch verbundenes altes Netz.
                release();
                pageLoaded = false;
                request(attempt);
            }
        }).cancel(L.t("Abbrechen")).show();
    }

    private void showStatus(String title, String text, boolean working) {
        statusTitle.setText(title);
        status.setText(text);
        busy.setVisibility(working ? View.VISIBLE : View.GONE);
        boolean paired = KeyVault.paired(this);
        boolean known = paired || prefs.contains("ssid");
        retryButton.setVisibility(!working && known ? View.VISIBLE : View.GONE);
        pairButton.setVisibility(!working && !paired && !webOpen ? View.VISIBLE : View.GONE);
        demoButton.setVisibility(webOpen ? View.GONE : View.VISIBLE);
        chooseButton.setText(prefs.contains("ssid") ? L.t("Anderes WLAN wählen") : L.t("WLAN wählen"));
        updateOverlay();
    }

    private void release() {
        attempt++;
        ui.removeCallbacks(retry);
        if (callback != null) {
            cm.unregisterNetworkCallback(callback);
            callback = null;
        }
        cm.bindProcessToNetwork(null);
        bound = null;
        link = null;
        if (ble != null) {
            final PhoneBle old = ble;
            ble = null;
            old.close();
        }
        telemetry = null;
        if (screen != null) screen.update.accept(null);
    }

    /** Gekoppelt zuerst ueber Bluetooth; das WLAN ist die Notloesung. */
    private void connect() {
        if (demo) {
            release();
            link = new Demo(this);
            failures = 0;
            updateOverlay();
            poll();
            return;
        }
        String key = KeyVault.load(this);
        if (key == null || !bluetoothAllowed()) {
            connectWifi();
            return;
        }
        release();
        final int current = attempt;
        final PhoneBle next = phone(current);
        ble = next;
        showStatus(L.t("Suche dein Display"), L.t("Über Bluetooth …"), true);
        new Thread(() -> {
            String problem = null;
            boolean known = true;
            try {
                next.connect(KeyVault.address(this));
                known = next.auth(key);
                if (known) listen(next, current);
            } catch (Exception e) {
                problem = String.valueOf(e.getMessage());
            }
            final String failed = problem;
            final boolean accepted = known;
            ui.post(() -> {
                if (current != attempt) return;
                if (failed == null && accepted) {
                    useBluetooth(next);
                    return;
                }
                if (!accepted) {
                    KeyVault.forget(this);
                    message(L.t("Neu koppeln"), L.t("Das Display kennt dieses Handy nicht mehr."));
                }
                if (prefs.contains("ssid")) connectWifi();
                else {
                    release();
                    showStatus(L.t("Keine Verbindung"), accepted ? failed : L.t("Kopple dein Handy neu."), false);
                }
            });
        }).start();
    }

    /** Meldet das Display eine Aenderung der Warnungen, wird die Liste sofort geholt. */
    private void listen(PhoneBle next, int current) {
        next.listen(() -> ui.post(() -> {
            if (current == attempt) loadChecklist();   // holt Warnliste und Checkliste
        }));
    }

    private PhoneBle phone(int current) {
        return new PhoneBle(this, () -> ui.post(() -> {
            if (current == attempt) lost();
        }));
    }

    private void useBluetooth(PhoneBle next) {
        link = Api.bluetooth(next);
        final Api.Link way = link;
        // Das Display hat ohne Internet keine richtige Uhr.
        io.execute(() -> {
            try {
                way.send("PUT", "/api/time", "{\"epoch\":" + System.currentTimeMillis() / 1000 + "}", null);
            } catch (Exception e) {
                // Aeltere Firmware kann das nicht; dann bleibt die Uhr, wie sie ist.
            }
        });
        failures = 0;
        open(tab);
        readInstalled();
        poll();
        if (next.listening()) loadChecklist();
        askNotifications();
        WatchService.update(this);
    }

    private String[] bluetoothPermissions() {
        return Build.VERSION.SDK_INT >= 31
                ? new String[]{Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT}
                : new String[]{Manifest.permission.ACCESS_FINE_LOCATION};
    }

    private boolean bluetoothAllowed() {
        for (String permission : bluetoothPermissions()) {
            if (checkSelfPermission(permission) != PackageManager.PERMISSION_GRANTED) return false;
        }
        return true;
    }

    @Override
    public boolean paired() {
        return KeyVault.paired(this);
    }

    @Override
    public boolean overBluetooth() {
        return ble != null && link != null;
    }

    @Override
    @SuppressWarnings("deprecation")
    public void pairBluetooth() {
        demo(false);
        if (!bluetoothAllowed()) {
            afterPermission = this::pairBluetooth;
            requestPermissions(bluetoothPermissions(), ASK_BLUETOOTH);
            return;
        }
        BluetoothAdapter adapter = PhoneBle.adapter(this);
        if (adapter == null) {
            message(L.t("Bluetooth"), L.t("Dieses Handy hat kein Bluetooth."));
            return;
        }
        if (!adapter.isEnabled()) {
            startActivity(new Intent(BluetoothAdapter.ACTION_REQUEST_ENABLE));
            return;
        }
        if (Build.VERSION.SDK_INT < 31
                && !getSystemService(LocationManager.class).isLocationEnabled()) {
            message(L.t("Standort einschalten"), L.t("Diese Android-Version sucht Bluetooth-Geräte nur bei eingeschaltetem Standort."));
            return;
        }
        Sheet sheet = new Sheet(this, L.t("Handy koppeln"), L.t("Am Display: Einstellungen → WLAN und Handy → Koppeln. Den sechsstelligen Code hier eingeben, er gilt 2 Minuten."));
        EditText code = sheet.field(L.t("Code vom Display"), "", false);
        code.setInputType(android.text.InputType.TYPE_CLASS_NUMBER);
        sheet.primary(L.t("Koppeln"), () -> {
            String digits = code.getText().toString().trim();
            if (digits.length() != 6) {
                code.setError(L.t("Sechs Ziffern"));
                return;
            }
            sheet.dismiss();
            pair(digits);
        }).cancel(L.t("Abbrechen")).show();
    }

    private void pair(String code) {
        release();
        final int current = attempt;
        final PhoneBle next = phone(current);
        ble = next;
        if (tab == Screens.SETUP) open(Screens.OVERVIEW);
        showStatus(L.t("Kopple"), L.t("Bestätige die Bluetooth-Anfrage, falls Android fragt."), true);
        new Thread(() -> {
            String problem = null;
            try {
                String address = next.connect(null);
                next.pair(code);
                KeyVault.address(this, address);
                listen(next, current);
            } catch (Exception e) {
                problem = String.valueOf(e.getMessage());
            }
            final String failed = problem;
            ui.post(() -> {
                if (current != attempt) return;
                if (failed == null) {
                    useBluetooth(next);
                    toast(L.t("Gekoppelt"));
                    return;
                }
                release();
                showStatus(L.t("Nicht gekoppelt"), failed, false);
            });
        }).start();
    }

    @Override
    public void unpairBluetooth() {
        confirm(L.t("Kopplung entfernen"), L.t("Dieses Handy verbindet sich danach nur noch über das WLAN."),
                L.t("Entfernen"), () -> {
                    final PhoneBle current = overBluetooth() ? ble : null;
                    io.execute(() -> {
                        try {
                            if (current != null) current.call("POST", "/ble/unpair", "{}");
                        } catch (Exception e) {
                            // Ohne Verbindung bleibt der Eintrag am Display; dort "Alle entfernen".
                        }
                        ui.post(() -> {
                            KeyVault.forget(this);
                            if (prefs.contains("ssid")) connectWifi();
                            else {
                                release();
                                showStatus(L.t("Nicht verbunden"), L.t("Die Kopplung ist entfernt."), false);
                            }
                            open(Screens.SETUP);
                        });
                    });
                });
    }

    /** Erst pruefen, ob das Handy schon im Caravan-WLAN ist, sonst selbst verbinden. */
    @SuppressWarnings("deprecation")
    private void connectWifi() {
        release();
        if (!prefs.contains("ssid")) {
            showSetup();
            return;
        }
        final int current = attempt;
        showStatus(L.t("Suche dein Display"), L.t("Einen Moment …"), true);
        new Thread(() -> {
            Network found = null;
            for (Network n : cm.getAllNetworks()) {
                NetworkCapabilities caps = cm.getNetworkCapabilities(n);
                if (caps != null && caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)
                        && reachable(n)) {
                    found = n;
                    break;
                }
            }
            final Network result = found;
            ui.post(() -> {
                if (current != attempt) return;
                if (result != null) use(result);
                else request(current);
            });
        }).start();
    }

    private static boolean reachable(Network network) {
        HttpURLConnection c = null;
        try {
            c = (HttpURLConnection) network.openConnection(new URL(START));
            c.setConnectTimeout(1500);
            c.setReadTimeout(2500);
            return c.getResponseCode() == 200;
        } catch (Exception e) {
            return false;
        } finally {
            if (c != null) c.disconnect();
        }
    }

    private void request(int current) {
        String ssid = prefs.getString("ssid", DEFAULT_SSID);
        showStatus(L.t("Verbinde"), L.t("Mit „{0}“. Beim ersten Mal fragt Android um Erlaubnis.", ssid), true);
        NetworkRequest wanted = new NetworkRequest.Builder()
                .addTransportType(NetworkCapabilities.TRANSPORT_WIFI)
                .removeCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
                .setNetworkSpecifier(new WifiNetworkSpecifier.Builder()
                        .setSsid(ssid)
                        .setWpa2Passphrase(prefs.getString("pass", ""))
                        .build())
                .build();
        callback = new ConnectivityManager.NetworkCallback() {
            @Override
            public void onAvailable(Network network) {
                ui.post(() -> {
                    if (current == attempt) use(network);
                });
            }

            @Override
            public void onLost(Network network) {
                ui.post(() -> {
                    if (current == attempt) lost();
                });
            }

            @Override
            public void onUnavailable() {
                ui.post(() -> {
                    if (current != attempt) return;
                    callback = null;   // nach onUnavailable bereits abgemeldet
                    showStatus(L.t("Keine Verbindung"),
                            L.t("Ist das Display eingeschaltet und das WLAN-Passwort richtig?"), false);
                });
            }
        };
        cm.requestNetwork(wanted, callback, 30000);
    }

    /** Ohne diese Bindung liefe der Verkehr ueber Mobilfunk, da das Display kein Internet hat. */
    private void use(Network network) {
        cm.bindProcessToNetwork(network);
        bound = network;
        link = Api.wifi(network);
        wifiLink = link;
        failures = 0;
        updateOverlay();
        if (webOpen) webInterface();
        readInstalled();
        poll();
        if (callback == null) watch(network);
        askNotifications();
    }

    // --------------------------------------------------------------- Updates

    private void askNotifications() {
        if (Build.VERSION.SDK_INT >= 33 && !Updates.prefs(this).getBoolean("asked", false)) {
            Updates.prefs(this).edit().putBoolean("asked", true).apply();
            requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS}, ASK_NOTIFY);
        }
    }

    /** Welche Versionen laufen auf Display und Sensor? /api/system braucht keine Anmeldung. */
    private void readInstalled() {
        final Api.Link way = link;
        if (way == null) return;
        final Context app = getApplicationContext();
        io.execute(() -> {
            try {
                Updates.rememberInstalled(app, way.get("/api/system", password()));
            } catch (Exception e) {
                // Beim naechsten Verbinden erneut.
            }
        });
    }

    /** Von Hand oder aus der Benachrichtigung: pruefen und das Laden anbieten. */
    private void checkUpdates(boolean report) {
        if (demo) {
            if (report) message(L.t("Updates"), L.t("In der Demo wird nicht nach Updates gesucht."));
            return;
        }
        final Context app = getApplicationContext();
        if (report) toast(L.t("Suche nach Updates …"));
        new Thread(() -> {
            try {
                org.json.JSONArray releases = Updates.fetch(app);
                List<Updates.Package> found = Updates.check(app, releases);
                Updates.prefs(app).edit().putBoolean("available", !found.isEmpty()).apply();
                if (Updates.preview(app)) {
                    String installed = Updates.prefs(app).getString("display", null);
                    List<Updates.Package> stable = Updates.latest(releases, false, installed);
                    List<Updates.Package> early = Updates.latest(releases, true, installed);
                    if (!Updates.ahead(early, stable)) early.clear();
                    List<Updates.Package> preview = early;
                    ui.post(() -> choose(found, stable, preview));
                } else {
                    ui.post(() -> offer(found));
                }
            } catch (Exception e) {
                ui.post(() -> message(L.t("Updates"), String.valueOf(e.getMessage())));
            }
        }).start();
    }

    private void offer(List<Updates.Package> found) {
        if (isFinishing() || isDestroyed()) return;
        updateDot.setVisibility(found.isEmpty() ? View.GONE : View.VISIBLE);
        String app = L.t("App {0}", Updates.appVersion(this));
        boolean appOutdated = false;
        for (Updates.Package item : found) appOutdated |= item.device.equals("app");
        if (found.isEmpty()) {
            boolean known = Updates.prefs(this).contains("display");
            message(L.t("Updates"), L.t("{0} ist aktuell.", app) + "\n\n" + (known
                    ? L.t("Display und Sensor sind auf dem neuesten Stand.")
                    : L.t("Die Versionen deiner Geräte sind noch nicht bekannt. Verbinde dich einmal mit dem Display und prüfe dann erneut.")));
            return;
        }
        StringBuilder text = new StringBuilder(L.t("Neu verfügbar:") + "\n");
        for (Updates.Package item : found) text.append("• ").append(item.label()).append('\n');
        if (!appOutdated) text.append('\n').append(L.t("{0} ist aktuell.", app)).append('\n');
        text.append("\n" + L.t("Die Dateien werden unter „Downloads“ gespeichert."));
        Sheet sheet = new Sheet(this, L.t("Caravan-Update"), text.toString());
        notes(sheet, found);
        sheet.primary(L.t("Herunterladen"), () -> {
            sheet.dismiss();
            download(found);
        }).cancel(L.t("Später")).show();
    }

    /** Mit eingeschalteten Vorabversionen: Stabil oder Vorabversion, jeweils die neueste. */
    private void choose(List<Updates.Package> found, List<Updates.Package> stable, List<Updates.Package> preview) {
        if (isFinishing() || isDestroyed()) return;
        updateDot.setVisibility(found.isEmpty() ? View.GONE : View.VISIBLE);
        List<Updates.Package> done = new ArrayList<>(stable);
        StringBuilder text = new StringBuilder();
        String display = Updates.prefs(this).getString("display", null);
        String sensor = Updates.prefs(this).getString("sensor", null);
        if (display != null) {
            text.append(L.t("Installiert: Display {0}", display));
            if (sensor != null) text.append(L.t(", Sensor {0}", sensor));
            text.append("\n\n");
        }
        // Eine neuere App gehoert zum stabilen Stand.
        for (Updates.Package item : found) {
            if (item.device.equals("app")) done.add(item);
        }
        Sheet sheet = new Sheet(this, L.t("Caravan-Update"), text.length() == 0 ? null : text.toString().trim());
        section(sheet, L.t("Stabil"), done);
        section(sheet, L.t("Vorabversion"), preview);
        sheet.body.addView(Ui.text(this, preview.isEmpty() ? L.t("Keine neuere Vorabversion.")
                : L.t("Vorabversionen sind zum Testen und können Fehler enthalten."), 13, R.color.muted, false),
                Ui.wide(this, 12));
        if (!done.isEmpty()) {
            sheet.primary(L.t("Stabil herunterladen"), () -> {
                sheet.dismiss();
                download(done);
            });
        }
        if (!preview.isEmpty()) {
            sheet.secondary(L.t("Vorabversion herunterladen"), () -> {
                sheet.dismiss();
                download(preview);
            });
        }
        sheet.cancel(L.t("Später")).show();
    }

    private void section(Sheet sheet, String title, List<Updates.Package> items) {
        if (items.isEmpty()) return;
        sheet.body.addView(Ui.text(this, title, 13, R.color.muted, true), Ui.wide(this, 16));
        for (Updates.Package item : items) {
            sheet.body.addView(Ui.text(this, item.label(), 15, R.color.text, false), Ui.wide(this, 4));
        }
        notes(sheet, items);
    }

    /** Je Release eine Zeile, die dessen Text zeigt. */
    private void notes(Sheet sheet, List<Updates.Package> items) {
        List<String> shown = new ArrayList<>();
        for (Updates.Package item : items) {
            if (item.notes.isEmpty() || shown.contains(item.notes)) continue;
            shown.add(item.notes);
            String name = item.device.equals("app") ? L.t("App {0}", item.version) : item.version;
            TextView arrow = Ui.text(this, "›", 22, R.color.muted, false);
            sheet.row(sheet.body, L.t("Was ist neu in {0}", name), null, arrow, () -> releaseNotes(name, item.notes));
        }
    }

    private void releaseNotes(String version, String body) {
        Sheet sheet = new Sheet(this, L.t("Neu in Version {0}", version), null);
        for (String line : Versions.notes(body)) {
            boolean heading = line.startsWith("#");
            sheet.body.addView(Ui.text(this, heading ? line.substring(1) : line, 15, R.color.text, heading),
                    Ui.wide(this, heading ? 16 : 8));
        }
        sheet.primary(L.t("Fertig"), sheet::dismiss).show();
    }

    private void download(List<Updates.Package> found) {
        final Context app = getApplicationContext();
        toast(L.t("Lade herunter …"));
        new Thread(() -> {
            try {
                StringBuilder firmware = new StringBuilder();
                Uri apk = null;
                for (Updates.Package item : found) {
                    Uri saved = Updates.download(app, item);
                    if (item.device.equals("app")) apk = saved;
                    else firmware.append(item.file).append('\n');
                }
                final Uri installer = apk;
                ui.post(() -> downloaded(firmware.toString(), installer));
            } catch (Exception e) {
                ui.post(() -> message(L.t("Laden fehlgeschlagen"), String.valueOf(e.getMessage())));
            }
        }).start();
    }

    private void downloaded(String firmware, Uri apk) {
        if (isFinishing() || isDestroyed()) return;
        StringBuilder text = new StringBuilder();
        if (!firmware.isEmpty()) {
            text.append(firmware).append("\n" + L.t("Firmware: am Display das Funkupdate freigeben, dann in den Einstellungen die Datei auswählen."));
        }
        if (apk != null) {
            if (text.length() > 0) text.append("\n\n");
            text.append(L.t("App: Auf „Installieren“ tippen. Beim ersten Mal fragt Android, ob diese App andere installieren darf."));
        }
        Sheet sheet = new Sheet(this, L.t("Gespeichert unter „Downloads“"), text.toString());
        if (apk == null) {
            sheet.primary(L.t("OK"), sheet::dismiss);
        } else {
            sheet.primary(L.t("Installieren"), () -> {
                sheet.dismiss();
                install(apk);
            }).cancel(L.t("Später"));
        }
        sheet.show();
    }

    /** Android prueft selbst, dass die neue APK mit demselben Schluessel signiert ist. */
    private void install(Uri apk) {
        try {
            startActivity(new Intent(Intent.ACTION_VIEW)
                    .setDataAndType(apk, Updates.APK_TYPE)
                    .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION));
        } catch (RuntimeException e) {
            message(L.t("Installieren nicht möglich"), L.t("Öffne die APK selbst unter „Downloads“."));
        }
    }

    private void message(String title, String text) {
        if (isFinishing() || isDestroyed()) return;
        Sheet sheet = new Sheet(this, title, text);
        sheet.primary(L.t("OK"), sheet::dismiss).show();
    }

    @Override
    public void toast(String text) {
        Toast.makeText(this, text, Toast.LENGTH_SHORT).show();
    }

    /** Ueberwacht ein WLAN, mit dem das Handy bereits selbst verbunden war. */
    private void watch(Network network) {
        final int current = attempt;
        callback = new ConnectivityManager.NetworkCallback() {
            @Override
            public void onLost(Network gone) {
                ui.post(() -> {
                    if (current == attempt && gone.equals(network)) lost();
                });
            }
        };
        cm.registerNetworkCallback(new NetworkRequest.Builder()
                .addTransportType(NetworkCapabilities.TRANSPORT_WIFI)
                .removeCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
                .build(), callback);
    }

    /** Zum Beispiel beim Neustart des Displays nach einem Update. */
    private void lost() {
        release();
        showStatus(L.t("Verbindung verloren"), L.t("Neuer Versuch in wenigen Sekunden."), true);
        ui.postDelayed(retry, 8000);
    }
}
