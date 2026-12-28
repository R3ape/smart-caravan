package de.smartcaravan.cockpit;

import android.app.Activity;
import android.Manifest;
import android.app.AlertDialog;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.graphics.Color;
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
import android.text.InputType;
import android.view.Gravity;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.webkit.HttpAuthHandler;
import android.webkit.ValueCallback;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceError;
import android.webkit.WebResourceRequest;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.webkit.WebViewDatabase;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ListView;
import android.widget.TextView;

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

    private final Handler ui = new Handler(Looper.getMainLooper());
    private final Runnable retry = this::connect;

    private ConnectivityManager cm;
    private SharedPreferences prefs;
    private ConnectivityManager.NetworkCallback callback;
    private ValueCallback<Uri[]> fileCallback;
    private Network bound;
    private int attempt;          // verwirft Antworten ueberholter Verbindungsversuche
    private boolean pageLoaded;
    private AlertDialog picker;

    private WebView web;
    private LinearLayout overlay;
    private TextView status;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        cm = getSystemService(ConnectivityManager.class);
        prefs = getSharedPreferences("wlan", MODE_PRIVATE);
        // Ein laufendes Funkupdate darf nicht am Bildschirm-Timeout haengen.
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        setContentView(buildLayout());
        if (prefs.contains("ssid")) connect();
        else {
            showStatus("Noch kein Caravan-WLAN ausgewählt.\nTippe oben auf „WLAN“.");
            showSetup();
        }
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
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(Color.rgb(31, 36, 40));
        root.setOnApplyWindowInsetsListener(this::applyInsets);

        LinearLayout bar = new LinearLayout(this);
        bar.setGravity(Gravity.END);
        bar.addView(button("Neu laden", v -> {
            if (bound == null) connect();
            else web.reload();
        }));
        bar.addView(button("WLAN", v -> showSetup()));
        root.addView(bar);

        FrameLayout stack = new FrameLayout(this);
        web = new WebView(this);
        setupWeb();
        stack.addView(web);

        overlay = new LinearLayout(this);
        overlay.setOrientation(LinearLayout.VERTICAL);
        overlay.setGravity(Gravity.CENTER);
        overlay.setPadding(dp(32), dp(32), dp(32), dp(32));
        overlay.setBackgroundColor(Color.rgb(31, 36, 40));
        status = new TextView(this);
        status.setTextColor(Color.WHITE);
        status.setTextSize(18);
        status.setGravity(Gravity.CENTER);
        overlay.addView(status);
        overlay.addView(button("Erneut verbinden", v -> connect()));
        overlay.addView(button("WLAN-Einstellungen des Handys",
                v -> startActivity(new Intent(Settings.ACTION_WIFI_SETTINGS))));
        stack.addView(overlay);

        root.addView(stack, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1));
        return root;
    }

    @SuppressWarnings("deprecation")
    private WindowInsets applyInsets(View view, WindowInsets insets) {
        if (Build.VERSION.SDK_INT >= 30) {
            Insets i = insets.getInsets(WindowInsets.Type.systemBars()
                    | WindowInsets.Type.displayCutout() | WindowInsets.Type.ime());
            view.setPadding(i.left, i.top, i.right, i.bottom);
        } else {
            view.setPadding(insets.getSystemWindowInsetLeft(), insets.getSystemWindowInsetTop(),
                    insets.getSystemWindowInsetRight(), insets.getSystemWindowInsetBottom());
        }
        return insets;
    }

    private Button button(String text, View.OnClickListener action) {
        Button b = new Button(this);
        b.setText(text);
        b.setAllCaps(false);
        b.setOnClickListener(action);
        return b;
    }

    private int dp(int value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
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
            }

            @Override
            public void onReceivedError(WebView view, WebResourceRequest request,
                                        WebResourceError error) {
                if (request.isForMainFrame()) {
                    pageLoaded = false;
                    showStatus("Die Seite ist nicht erreichbar.\n" + error.getDescription());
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
        LinearLayout box = form();
        EditText user = field(box, "Benutzername", "admin", InputType.TYPE_CLASS_TEXT);
        EditText pass = field(box, "Passwort (am Display gesetzt)", "",
                InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD);
        CheckBox keep = new CheckBox(this);
        keep.setText("Auf diesem Handy merken");
        box.addView(keep);
        new AlertDialog.Builder(this)
                .setTitle("Einstellungen entsperren")
                .setView(box)
                .setCancelable(false)
                .setPositiveButton("Anmelden", (d, w) -> {
                    String u = user.getText().toString();
                    String p = pass.getText().toString();
                    if (keep.isChecked()) db.setHttpAuthUsernamePassword(host, realm, u, p);
                    handler.proceed(u, p);
                })
                .setNegativeButton("Abbrechen", (d, w) -> {
                    handler.cancel();
                    web.loadUrl(START);
                })
                .show();
    }

    // ------------------------------------------------------------------ WLAN

    private LinearLayout form() {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(dp(24), dp(8), dp(24), 0);
        return box;
    }

    private EditText field(LinearLayout box, String label, String value, int type) {
        TextView title = new TextView(this);
        title.setText(label);
        box.addView(title);
        EditText input = new EditText(this);
        input.setInputType(type);
        input.setText(value);
        box.addView(input);
        return input;
    }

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
        List<String> names = new ArrayList<>();
        ArrayAdapter<String> rows = new ArrayAdapter<>(this, android.R.layout.simple_list_item_1);

        LinearLayout box = form();
        TextView hint = new TextView(this);
        box.addView(hint);
        if (!wifi.isWifiEnabled()) {
            box.addView(button("WLAN einschalten",
                    v -> startActivity(new Intent(Settings.Panel.ACTION_WIFI))));
        }
        if (!getSystemService(LocationManager.class).isLocationEnabled()) {
            box.addView(button("Standort einschalten", v -> startActivity(
                    new Intent(Settings.ACTION_LOCATION_SOURCE_SETTINGS))));
        }
        ListView list = new ListView(this);
        list.setAdapter(rows);
        box.addView(list);

        Runnable fill = () -> {
            String saved = prefs.getString("ssid", null);
            // Je Name nur der staerkste Zugangspunkt.
            Map<String, Integer> found = new HashMap<>();
            for (ScanResult r : wifi.getScanResults()) {
                if (r.SSID == null || r.SSID.isEmpty()) continue;
                Integer old = found.get(r.SSID);
                if (old == null || r.level > old) found.put(r.SSID, r.level);
            }
            names.clear();
            names.addAll(found.keySet());
            names.sort((x, y) -> x.equals(saved) ? -1 : y.equals(saved) ? 1
                    : found.get(y) - found.get(x));
            rows.clear();
            for (String name : names) {
                int bars = WifiManager.calculateSignalLevel(found.get(name), 4) + 1;
                rows.add((name.equals(saved) ? "✓ " : "") + name + "   " + "●●●●".substring(4 - bars));
            }
            hint.setText(names.isEmpty()
                    ? "Suche … WLAN und Standort müssen eingeschaltet sein."
                    : "Tippe auf das WLAN des Caravan-Displays.");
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

        picker = new AlertDialog.Builder(this)
                .setTitle("Caravan-WLAN wählen")
                .setView(box)
                .setPositiveButton("Neu suchen", null)
                .setNeutralButton("Name eintippen", (d, w) -> askNetwork(null))
                .setNegativeButton("Abbrechen", null)
                .create();
        picker.setOnDismissListener(d -> unregisterReceiver(receiver));
        picker.show();
        // Eigener Klick-Handler, damit "Neu suchen" den Dialog nicht schliesst.
        picker.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v -> {
            wifi.startScan();   // Android begrenzt das auf vier Suchen in zwei Minuten
            fill.run();
        });
        list.setOnItemClickListener((parent, view, position, id) -> {
            String name = names.get(position);
            picker.dismiss();
            askNetwork(name);
        });
        fill.run();
        wifi.startScan();
    }

    /** Fragt das Passwort ab; ohne Vorgabe auch den Namen. */
    private void askNetwork(String chosen) {
        LinearLayout box = form();
        String saved = prefs.getString("ssid", DEFAULT_SSID);
        EditText ssid = chosen != null ? null
                : field(box, "WLAN-Name des Displays", saved, InputType.TYPE_CLASS_TEXT);
        EditText pass = field(box, "WLAN-Passwort",
                chosen == null || chosen.equals(saved) ? prefs.getString("pass", "") : "",
                InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD);
        CheckBox show = new CheckBox(this);
        show.setText("Passwort anzeigen");
        show.setOnCheckedChangeListener((v, on) -> pass.setInputType(InputType.TYPE_CLASS_TEXT
                | (on ? InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD
                      : InputType.TYPE_TEXT_VARIATION_PASSWORD)));
        box.addView(show);
        AlertDialog dialog = new AlertDialog.Builder(this)
                .setTitle(chosen != null ? chosen : "Caravan-WLAN")
                .setView(box)
                .setPositiveButton("Speichern und verbinden", null)
                .setNegativeButton("Abbrechen", null)
                .show();
        dialog.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v -> {
            String name = chosen != null ? chosen : ssid.getText().toString().trim();
            String secret = pass.getText().toString();
            if (name.isEmpty()) ssid.setError("Bitte ausfüllen");
            else if (secret.length() < 8 || secret.length() > 63) pass.setError("8 bis 63 Zeichen");
            else {
                prefs.edit().putString("ssid", name).putString("pass", secret).apply();
                dialog.dismiss();
                // Direkt anfordern: sonst gewaenne ein noch verbundenes altes Netz.
                release();
                pageLoaded = false;
                request(attempt);
            }
        });
    }

    private void showStatus(String text) {
        status.setText(text);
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
        showStatus("Suche das Caravan-Display …");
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
        showStatus("Verbinde mit „" + ssid + "“ …\nBeim ersten Mal fragt Android um Erlaubnis.");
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
                    showStatus("Keine Verbindung.\nIst das Display eingeschaltet und das "
                            + "WLAN-Passwort richtig?");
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
        showStatus("Verbindung verloren. Neuer Versuch in wenigen Sekunden …");
        ui.postDelayed(retry, 8000);
    }
}
