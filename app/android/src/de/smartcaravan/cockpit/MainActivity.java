package de.smartcaravan.cockpit;

import android.app.Activity;
import android.Manifest;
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
import android.widget.Switch;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;

import java.net.HttpURLConnection;
import java.net.URL;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/** Verbindet mit dem WLAN des Displays und zeigt dessen Weboberflaeche. */
public class MainActivity extends Activity {
    private static final String HOST = "192.168.4.1";
    private static final String START = "http://" + HOST + "/";
    private static final String DEFAULT_SSID = "CaravanCockpit";
    private static final int PICK_FILE = 1;
    private static final int ASK_LOCATION = 2;
    private static final int ASK_NOTIFY = 3;

    private final Handler ui = new Handler(Looper.getMainLooper());
    private final Runnable retry = this::connect;

    private ConnectivityManager cm;
    private SharedPreferences prefs;
    private ConnectivityManager.NetworkCallback callback;
    private ValueCallback<Uri[]> fileCallback;
    private Network bound;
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
    private LinearLayout bar;
    private View updateDot;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        cm = getSystemService(ConnectivityManager.class);
        prefs = getSharedPreferences("wlan", MODE_PRIVATE);
        // Ein laufendes Funkupdate darf nicht am Bildschirm-Timeout haengen.
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        setContentView(buildLayout());
        Updates.schedule(this);
        if (getIntent().getBooleanExtra(Updates.EXTRA_DOWNLOAD, false)) {
            getIntent().removeExtra(Updates.EXTRA_DOWNLOAD);
            checkUpdates(true);
        }
        if (prefs.contains("ssid")) connect();
        else {
            showStatus("Willkommen", "Wähle das WLAN deines Caravan-Displays.", false);
            showSetup();
        }
    }

    /** Antippen der Benachrichtigung, waehrend die App schon laeuft. */
    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        if (intent.getBooleanExtra(Updates.EXTRA_DOWNLOAD, false)) checkUpdates(true);
    }

    @Override
    protected void onDestroy() {
        release();
        web.destroy();
        super.onDestroy();
    }

    @Override
    @SuppressWarnings("deprecation")
    public void onBackPressed() {
        if (overlay.getVisibility() != View.VISIBLE && web.canGoBack()) web.goBack();
        else super.onBackPressed();
    }

    // ---------------------------------------------------------------- Aufbau

    private View buildLayout() {
        LinearLayout root = Ui.column(this);
        root.setBackgroundColor(getColor(R.color.bg));
        root.setOnApplyWindowInsetsListener(this::applyInsets);

        FrameLayout stack = new FrameLayout(this);
        web = new WebView(this);
        web.setBackgroundColor(getColor(R.color.bg));
        setupWeb();
        stack.addView(web);
        stack.addView(buildStatus());
        root.addView(stack, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1));

        View line = new View(this);
        line.setBackgroundColor(getColor(R.color.line));
        bar = new LinearLayout(this);
        bar.setBackgroundColor(getColor(R.color.surface));
        bar.addView(barItem(R.drawable.ic_reload, "Neu laden", () -> {
            if (bound == null) connect();
            else web.reload();
        }));
        bar.addView(barItem(R.drawable.ic_update, "Updates", () -> checkUpdates(true)));
        bar.addView(barItem(R.drawable.ic_wifi, "WLAN", this::showSetup));
        LinearLayout bottom = Ui.column(this);
        bottom.addView(line, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(1)));
        bottom.addView(bar);
        root.addView(bottom);
        return root;
    }

    /** Werkzeugleiste unten, in Daumenreichweite: Symbol mit Beschriftung. */
    private View barItem(int icon, String label, Runnable action) {
        LinearLayout item = Ui.column(this);
        item.setGravity(Gravity.CENTER);
        item.setMinimumHeight(dp(64));
        item.setBackground(Ui.pressable(this, 0, 16));
        FrameLayout symbol = new FrameLayout(this);
        ImageView image = new ImageView(this);
        image.setImageResource(icon);
        image.setColorFilter(getColor(R.color.tint_text));
        symbol.addView(image, new FrameLayout.LayoutParams(dp(24), dp(24), Gravity.CENTER));
        if (icon == R.drawable.ic_update) {
            updateDot = new View(this);
            updateDot.setBackground(Ui.round(this, 0xFFFF453A, 5));
            symbol.addView(updateDot, new FrameLayout.LayoutParams(dp(9), dp(9), Gravity.TOP | Gravity.END));
            updateDot.setVisibility(Updates.prefs(this).getBoolean("available", false)
                    ? View.VISIBLE : View.GONE);
        }
        item.addView(symbol, new LinearLayout.LayoutParams(dp(32), dp(28)));
        TextView caption = Ui.text(this, label, 12, R.color.muted, true);
        caption.setGravity(Gravity.CENTER);
        item.addView(caption);
        item.setContentDescription(label);
        item.setFocusable(true);
        item.setOnClickListener(v -> action.run());
        item.setLayoutParams(new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        return item;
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

        retryButton = Ui.button(this, "Erneut verbinden", true, v -> connect());
        overlay.addView(retryButton, Ui.wide(this, 32));
        chooseButton = Ui.button(this, "Anderes WLAN wählen", false, v -> showSetup());
        overlay.addView(chooseButton, Ui.wide(this, 8));
        overlay.addView(Ui.button(this, "WLAN-Einstellungen des Handys", false,
                v -> startActivity(new Intent(Settings.ACTION_WIFI_SETTINGS))), Ui.wide(this, 0));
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
                return !HOST.equals(request.getUrl().getHost());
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
                    showStatus("Seite nicht erreichbar", String.valueOf(error.getDescription()), false);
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
                Sheet sheet = new Sheet(MainActivity.this, "Hinweis", text);
                sheet.dialog.setOnCancelListener(d -> result.cancel());
                sheet.primary("OK", () -> {
                    result.confirm();
                    sheet.dismiss();
                }).show();
                return true;
            }

            @Override
            public boolean onJsConfirm(WebView view, String url, String text, JsResult result) {
                Sheet sheet = new Sheet(MainActivity.this, "Bitte bestätigen", text);
                sheet.dialog.setOnCancelListener(d -> result.cancel());
                sheet.primary("Fortfahren", () -> {
                    result.confirm();
                    sheet.dismiss();
                }).cancel("Abbrechen").show();
                return true;
            }

            @Override
            public boolean onJsPrompt(WebView view, String url, String text, String initial,
                                      JsPromptResult result) {
                Sheet sheet = new Sheet(MainActivity.this, "Eingabe", null);
                boolean secret = text.startsWith("Passwort");
                EditText input = sheet.field(text, initial == null ? "" : initial, secret);
                if (secret) sheet.showPassword(input);
                sheet.dialog.setOnCancelListener(d -> result.cancel());
                sheet.primary("OK", () -> {
                    result.confirm(input.getText().toString());
                    sheet.dismiss();
                }).cancel("Abbrechen").show();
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
        Sheet sheet = new Sheet(this, "Einstellungen entsperren",
                "Melde dich mit dem Passwort an, das am Display gesetzt wurde.");
        EditText user = sheet.field("Benutzername", "admin", false);
        EditText pass = sheet.field("Passwort", "", true);
        sheet.showPassword(pass);
        Switch keep = sheet.toggle("Auf diesem Handy merken");
        sheet.dialog.setCancelable(false);
        sheet.primary("Anmelden", () -> {
            String u = user.getText().toString();
            String p = pass.getText().toString();
            if (keep.isChecked()) db.setHttpAuthUsernamePassword(host, realm, u, p);
            handler.proceed(u, p);
            sheet.dismiss();
        }).secondary("Abbrechen", () -> {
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
        Sheet sheet = new Sheet(this, "Caravan-WLAN", null);
        picker = sheet;
        TextView hint = Ui.text(this, "", 15, R.color.muted, false);
        sheet.body.addView(hint, Ui.wide(this, 8));
        if (!wifi.isWifiEnabled()) {
            sheet.body.addView(Ui.button(this, "WLAN einschalten", false,
                    v -> startActivity(new Intent(Settings.Panel.ACTION_WIFI))), Ui.wide(this, 4));
        }
        if (!getSystemService(LocationManager.class).isLocationEnabled()) {
            sheet.body.addView(Ui.button(this, "Standort einschalten", false, v -> startActivity(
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
                sheet.row(list, name, name.equals(saved) ? "Gespeichert" : null, signal(bars), () -> {
                    sheet.dismiss();
                    askNetwork(name);
                }).setContentDescription(name + ", Signal " + bars + " von 4"
                        + (name.equals(saved) ? ", gespeichert" : ""));
            }
            hint.setText(names.isEmpty()
                    ? "Suche läuft. WLAN und Standort müssen eingeschaltet sein."
                    : "Tippe auf das WLAN deines Displays.");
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

        sheet.primary("Neu suchen", () -> {
            wifi.startScan();   // Android begrenzt das auf vier Suchen in zwei Minuten
            fill.run();
        }).secondary("Name eintippen", () -> {
            sheet.dismiss();
            askNetwork(null);
        }).cancel("Abbrechen");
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
        Sheet sheet = new Sheet(this, chosen != null ? chosen : "Caravan-WLAN", null);
        EditText ssid = chosen != null ? null : sheet.field("WLAN-Name des Displays", saved, false);
        EditText pass = sheet.field("WLAN-Passwort",
                chosen == null || chosen.equals(saved) ? prefs.getString("pass", "") : "", true);
        sheet.showPassword(pass);
        sheet.primary("Speichern und verbinden", () -> {
            String name = chosen != null ? chosen : ssid.getText().toString().trim();
            String secret = pass.getText().toString();
            if (name.isEmpty()) ssid.setError("Bitte ausfüllen");
            else if (secret.length() < 8 || secret.length() > 63) pass.setError("8 bis 63 Zeichen");
            else {
                prefs.edit().putString("ssid", name).putString("pass", secret).apply();
                sheet.dismiss();
                // Direkt anfordern: sonst gewaenne ein noch verbundenes altes Netz.
                release();
                pageLoaded = false;
                request(attempt);
            }
        }).cancel("Abbrechen").show();
    }

    private void showStatus(String title, String text, boolean working) {
        statusTitle.setText(title);
        status.setText(text);
        busy.setVisibility(working ? View.VISIBLE : View.GONE);
        boolean known = prefs.contains("ssid");
        retryButton.setVisibility(!working && known ? View.VISIBLE : View.GONE);
        // Beim ersten Start ist die Auswahl die Hauptaktion.
        chooseButton.setText(known ? "Anderes WLAN wählen" : "WLAN wählen");
        chooseButton.setTextColor(getColor(known ? R.color.tint_text : android.R.color.white));
        chooseButton.setBackground(Ui.pressable(this, known ? 0 : getColor(R.color.tint), 16));
        overlay.setVisibility(View.VISIBLE);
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
    }

    /** Erst pruefen, ob das Handy schon im Caravan-WLAN ist, sonst selbst verbinden. */
    @SuppressWarnings("deprecation")
    private void connect() {
        release();
        if (!prefs.contains("ssid")) {
            showSetup();
            return;
        }
        final int current = attempt;
        showStatus("Suche dein Display", "Einen Moment …", true);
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
        showStatus("Verbinde", "Mit „" + ssid + "“. Beim ersten Mal fragt Android um Erlaubnis.", true);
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
                    showStatus("Keine Verbindung",
                            "Ist das Display eingeschaltet und das WLAN-Passwort richtig?", false);
                });
            }
        };
        cm.requestNetwork(wanted, callback, 30000);
    }

    /** Ohne diese Bindung liefe der Verkehr ueber Mobilfunk, da das Display kein Internet hat. */
    private void use(Network network) {
        cm.bindProcessToNetwork(network);
        bound = network;
        overlay.setVisibility(View.GONE);
        if (pageLoaded) web.reload();
        else web.loadUrl(START);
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
        final Network network = bound;
        if (network == null) return;
        final Context app = getApplicationContext();
        new Thread(() -> {
            try {
                HttpURLConnection c = (HttpURLConnection) network.openConnection(
                        new URL("http://" + HOST + "/api/system"));
                c.setConnectTimeout(3000);
                c.setReadTimeout(5000);
                Updates.rememberInstalled(app, Updates.read(c));
            } catch (Exception e) {
                // Beim naechsten Seitenaufruf erneut.
            }
        }).start();
    }

    /** Von Hand oder aus der Benachrichtigung: pruefen und das Laden anbieten. */
    private void checkUpdates(boolean report) {
        final Context app = getApplicationContext();
        if (report) toast("Suche nach Updates …");
        new Thread(() -> {
            try {
                List<Updates.Package> found = Updates.check(app);
                Updates.prefs(app).edit().putBoolean("available", !found.isEmpty()).apply();
                ui.post(() -> offer(found));
            } catch (Exception e) {
                ui.post(() -> message("Updates", String.valueOf(e.getMessage())));
            }
        }).start();
    }

    private void offer(List<Updates.Package> found) {
        if (isFinishing() || isDestroyed()) return;
        updateDot.setVisibility(found.isEmpty() ? View.GONE : View.VISIBLE);
        String app = "App " + Updates.appVersion(this);
        boolean appOutdated = false;
        for (Updates.Package item : found) appOutdated |= item.device.equals("app");
        if (found.isEmpty()) {
            boolean known = Updates.prefs(this).contains("display");
            message("Updates", app + " ist aktuell.\n\n" + (known
                    ? "Display und Sensor sind auf dem neuesten Stand."
                    : "Die Versionen deiner Geräte sind noch nicht bekannt. Verbinde dich einmal "
                    + "mit dem Display und prüfe dann erneut."));
            return;
        }
        StringBuilder text = new StringBuilder("Neu verfügbar:\n");
        for (Updates.Package item : found) text.append("• ").append(item.label()).append('\n');
        if (!appOutdated) text.append('\n').append(app).append(" ist aktuell.\n");
        text.append("\nDie Dateien werden unter „Downloads“ gespeichert.");
        Sheet sheet = new Sheet(this, "Caravan-Update", text.toString());
        sheet.primary("Herunterladen", () -> {
            sheet.dismiss();
            download(found);
        }).cancel("Später").show();
    }

    private void download(List<Updates.Package> found) {
        final Context app = getApplicationContext();
        toast("Lade herunter …");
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
                ui.post(() -> message("Laden fehlgeschlagen", String.valueOf(e.getMessage())));
            }
        }).start();
    }

    private void downloaded(String firmware, Uri apk) {
        if (isFinishing() || isDestroyed()) return;
        StringBuilder text = new StringBuilder();
        if (!firmware.isEmpty()) {
            text.append(firmware).append("\nFirmware: am Display das Funkupdate freigeben, dann in "
                    + "den Einstellungen die Datei auswählen.");
        }
        if (apk != null) {
            if (text.length() > 0) text.append("\n\n");
            text.append("App: Auf „Installieren“ tippen. Beim ersten Mal fragt Android, ob diese "
                    + "App andere installieren darf.");
        }
        Sheet sheet = new Sheet(this, "Gespeichert unter „Downloads“", text.toString());
        if (apk == null) {
            sheet.primary("OK", sheet::dismiss);
        } else {
            sheet.primary("Installieren", () -> {
                sheet.dismiss();
                install(apk);
            }).cancel("Später");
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
            message("Installieren nicht möglich", "Öffne die APK selbst unter „Downloads“.");
        }
    }

    private void message(String title, String text) {
        if (isFinishing() || isDestroyed()) return;
        Sheet sheet = new Sheet(this, title, text);
        sheet.primary("OK", sheet::dismiss).show();
    }

    private void toast(String text) {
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
        showStatus("Verbindung verloren", "Neuer Versuch in wenigen Sekunden.", true);
        ui.postDelayed(retry, 8000);
    }
}
