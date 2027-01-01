package de.smartcaravan.cockpit;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.job.JobInfo;
import android.app.job.JobScheduler;
import android.content.ComponentName;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.SharedPreferences;
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.net.Uri;
import android.os.Environment;
import android.provider.MediaStore;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * Fragt die Releases auf GitHub ab und vergleicht sie mit der eigenen Version und
 * mit den Versionen, die das Display zuletzt gemeldet hat. Alle Methoden mit Netzzugriff blockieren.
 */
final class Updates {
    // Die ganze Liste, nicht "latest": Firmware (v…) und App (app-v…) erscheinen getrennt.
    private static final String RELEASES =
            "https://api.github.com/repos/R3ape/smart-caravan/releases?per_page=100";
    private static final String DOWNLOADS = "https://github.com/R3ape/smart-caravan/releases/download/";
    private static final String CHANNEL = "updates";
    private static final int JOB = 1;
    static final String EXTRA_DOWNLOAD = "download";
    static final String APK_TYPE = "application/vnd.android.package-archive";

    /** Ein Paket, das neuer ist als der Stand auf dem Geraet. */
    static final class Package {
        final String device;   // "app", "display" oder "sensor"
        final String version;
        final String file;
        final String url;
        String notes = "";   // Text des Releases

        Package(String device, String version, String file, String url) {
            this.device = device;
            this.version = version;
            this.file = file;
            this.url = url;
        }

        String label() {
            String name = device.equals("app") ? L.t("App {0}") : device.equals("sensor") ? L.t("Sensor {0}") : device.equals("bundle") ? L.t("Display und Sensor (eine Datei) {0}") : L.t("Display {0}");
            return L.t(name, version);
        }
    }

    private Updates() {
    }

    static SharedPreferences prefs(Context context) {
        return context.getSharedPreferences("updates", Context.MODE_PRIVATE);
    }

    /** Einmal am Tag, sobald das Handy irgendein Netz hat; ueberlebt Neustarts. */
    static void schedule(Context context) {
        JobScheduler scheduler = context.getSystemService(JobScheduler.class);
        if (scheduler.getPendingJob(JOB) != null) return;   // sonst beginnt die Frist neu
        scheduler.schedule(new JobInfo.Builder(JOB, new ComponentName(context, UpdateJob.class))
                .setPeriodic(24 * 60 * 60 * 1000L)
                .setRequiredNetworkType(JobInfo.NETWORK_TYPE_ANY)
                .setPersisted(true)
                .build());
    }

    /** Merkt sich die Versionen aus /api/system. Unbekannte Werte bleiben unveraendert. */
    static void rememberInstalled(Context context, String json) throws Exception {
        JSONObject system = new JSONObject(json);
        SharedPreferences.Editor edit = prefs(context).edit();
        String display = system.optString("firmware");
        String sensor = system.optString("sensor_firmware");
        if (Versions.valid(display)) edit.putString("display", display);
        if (Versions.valid(sensor)) edit.putString("sensor", sensor);
        edit.apply();
    }

    static String appVersion(Context context) {
        try {
            return context.getPackageManager().getPackageInfo(context.getPackageName(), 0).versionName;
        } catch (PackageManager.NameNotFoundException e) {
            return null;
        }
    }

    /**
     * Ueber ein Netz mit Internet, auch wenn die App gerade an das Caravan-WLAN
     * gebunden ist. Liefert die veralteten Pakete, leer heisst: nichts zu tun.
     */
    static List<Package> check(Context context) throws Exception {
        return check(context, fetch(context));
    }

    static JSONArray fetch(Context context) throws Exception {
        return new JSONArray(read(open(context, RELEASES)));
    }

    /** Sollen Vorabversionen der Firmware zur Wahl stehen? */
    static boolean preview(Context context) {
        return prefs(context).getBoolean("prerelease", false);
    }

    static void preview(Context context, boolean on) {
        prefs(context).edit().putBoolean("prerelease", on).apply();
    }

    /**
     * Die neueste Firmware eines Kanals, auch wenn sie nicht neuer ist als die installierte:
     * so kommt man von einer Vorabversion wieder zurueck.
     */
    static List<Package> latest(JSONArray releases, boolean preview, String display) throws Exception {
        Map<String, Package> newest = new LinkedHashMap<>();
        for (int i = 0; i < releases.length(); i++) {
            JSONObject release = releases.getJSONObject(i);
            if (release.optBoolean("draft") || release.optBoolean("prerelease") != preview) continue;
            JSONArray assets = release.getJSONArray("assets");
            for (int k = 0; k < assets.length(); k++) {
                JSONObject asset = assets.getJSONObject(k);
                String file = asset.getString("name");
                String url = asset.getString("browser_download_url");
                String[] parsed = Versions.parsePackage(file);
                if (parsed == null || parsed[0].equals("app") || !url.startsWith(DOWNLOADS)) continue;
                Package best = newest.get(parsed[0]);
                if (best == null || Versions.newer(parsed[1], best.version)) {
                    Package item = new Package(parsed[0], parsed[1], file, url);
                    item.notes = release.isNull("body") ? "" : release.optString("body");
                    newest.put(parsed[0], item);
                }
            }
        }
        Package bundle = newest.remove("bundle");
        Package cockpit = newest.get("display");
        if (bundle != null && !Versions.newer("2.1.0", display)
                && (cockpit == null || !Versions.newer(cockpit.version, bundle.version))) {
            newest.clear();
            newest.put("bundle", bundle);
        }
        return new ArrayList<>(newest.values());
    }

    /** Bringt die Vorabversion etwas, das neuer ist als das Fertige? Sonst ist sie ueberholt. */
    static boolean ahead(List<Package> preview, List<Package> stable) {
        for (Package early : preview) {
            boolean covered = false;
            for (Package done : stable) {
                if (early.device.equals("sensor") == done.device.equals("sensor")) {
                    covered |= !Versions.newer(early.version, done.version);
                }
            }
            if (!covered) return true;
        }
        return false;
    }

    static List<Package> check(Context context, JSONArray releases) throws Exception {
        SharedPreferences devices = prefs(context);
        Map<String, Package> newest = new LinkedHashMap<>();
        for (int i = 0; i < releases.length(); i++) {
            JSONObject release = releases.getJSONObject(i);
            if (release.optBoolean("draft") || release.optBoolean("prerelease")) continue;
            JSONArray assets = release.getJSONArray("assets");
            for (int k = 0; k < assets.length(); k++) {
                JSONObject asset = assets.getJSONObject(k);
                String file = asset.getString("name");
                String url = asset.getString("browser_download_url");
                String[] parsed = Versions.parsePackage(file);
                if (parsed == null || !url.startsWith(DOWNLOADS)) continue;
                String installed = parsed[0].equals("app") ? appVersion(context)
                        : devices.getString(parsed[0].equals("bundle") ? "display" : parsed[0], null);
                Package best = newest.get(parsed[0]);
                if (Versions.newer(parsed[1], best == null ? installed : best.version)) {
                    Package item = new Package(parsed[0], parsed[1], file, url);
                    item.notes = release.isNull("body") ? "" : release.optString("body");
                    newest.put(parsed[0], item);
                }
            }
        }
        Package bundle = newest.get("bundle");
        if (bundle != null && Versions.useBundle(bundle.version, devices.getString("display", null))) {
            newest.remove("display");
            newest.remove("sensor");
        } else {
            newest.remove("bundle");
        }
        return new ArrayList<>(newest.values());
    }

    /** Legt das Paket im Ordner "Downloads" ab, wo die Dateiauswahl es findet. */
    static Uri download(Context context, Package item) throws Exception {
        ContentValues values = new ContentValues();
        values.put(MediaStore.Downloads.DISPLAY_NAME, item.file);
        values.put(MediaStore.Downloads.MIME_TYPE,
                item.device.equals("app") ? APK_TYPE : "application/octet-stream");
        values.put(MediaStore.Downloads.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS);
        values.put(MediaStore.Downloads.IS_PENDING, 1);
        Uri target = context.getContentResolver()
                .insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, values);
        if (target == null) throw new IOException(L.t("Datei konnte nicht angelegt werden"));
        boolean complete = false;
        try {
            HttpURLConnection c = open(context, item.url);
            try (InputStream in = c.getInputStream();
                 OutputStream out = context.getContentResolver().openOutputStream(target)) {
                long written = copy(in, out, 16 * 1024 * 1024);
                long expected = c.getContentLengthLong();
                complete = written > 0 && (expected < 0 || written == expected);
            } finally {
                c.disconnect();
            }
            if (!complete) throw new IOException(L.t("Datei unvollständig"));
            ContentValues done = new ContentValues();
            done.put(MediaStore.Downloads.IS_PENDING, 0);
            context.getContentResolver().update(target, done, null, null);
        } finally {
            // Halbe Dateien nicht liegen lassen.
            if (!complete) context.getContentResolver().delete(target, null, null);
        }
        return target;
    }

    static void notifyIfNew(Context context, List<Package> found) {
        prefs(context).edit().putBoolean("available", !found.isEmpty()).apply();
        if (found.isEmpty()) return;
        StringBuilder text = new StringBuilder();
        for (Package item : found) {
            if (text.length() > 0) text.append(", ");
            text.append(item.label());
        }
        SharedPreferences prefs = prefs(context);
        if (text.toString().equals(prefs.getString("notified", null))) return;
        NotificationManager manager = context.getSystemService(NotificationManager.class);
        // Ohne Erlaubnis nicht als gemeldet vermerken.
        if (!manager.areNotificationsEnabled()) return;
        manager.createNotificationChannel(new NotificationChannel(
                CHANNEL, L.t("Updates"), NotificationManager.IMPORTANCE_DEFAULT));
        Intent open = new Intent(context, MainActivity.class)
                .putExtra(EXTRA_DOWNLOAD, true)
                .addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_SINGLE_TOP);
        manager.notify(1, new Notification.Builder(context, CHANNEL)
                .setSmallIcon(R.drawable.notify)
                .setContentTitle(L.t("Neues Caravan-Update"))
                .setContentText(L.t("{0} – antippen zum Laden", text))
                .setContentIntent(PendingIntent.getActivity(context, 0, open,
                        PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE))
                .setAutoCancel(true)
                .build());
        prefs.edit().putString("notified", text.toString()).apply();
    }

    /**
     * Das Caravan-WLAN hat kein Internet, die App ist aber daran gebunden. Deshalb
     * ausdruecklich ein Netz mit Internet nehmen und bei Fehlschlag das naechste.
     * INTERNET mitpruefen: Netze ohne Internetanspruch (eigens angefordertes WLAN,
     * Telefonie-Netze) gelten fuer Android auch ohne Pruefung als VALIDATED.
     */
    private static HttpURLConnection open(Context context, String address) throws IOException {
        ConnectivityManager cm = context.getSystemService(ConnectivityManager.class);
        for (Network network : cm.getAllNetworks()) {
            NetworkCapabilities caps = cm.getNetworkCapabilities(network);
            if (caps == null
                    || !caps.hasCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
                    || !caps.hasCapability(NetworkCapabilities.NET_CAPABILITY_VALIDATED)) continue;
            HttpURLConnection c = null;
            int code;
            try {
                c = (HttpURLConnection) network.openConnection(new URL(address));
                c.setConnectTimeout(10000);
                c.setReadTimeout(20000);
                c.setRequestProperty("User-Agent", "CaravanCockpit-App");
                code = c.getResponseCode();
            } catch (IOException e) {
                if (c != null) c.disconnect();
                continue;
            }
            if (code == 200) return c;
            c.disconnect();
            throw new IOException(L.t("GitHub antwortet gerade nicht (Code {0}).", code));
        }
        throw new IOException(L.t("Keine Internetverbindung. Schalte die mobilen Daten ein oder wechsle in ein WLAN mit Internet."));
    }

    static String read(HttpURLConnection c) throws IOException {
        try (InputStream in = c.getInputStream()) {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            copy(in, out, 8 * 1024 * 1024);
            return out.toString("UTF-8");
        } finally {
            c.disconnect();
        }
    }

    private static long copy(InputStream in, OutputStream out, long limit) throws IOException {
        byte[] buffer = new byte[16 * 1024];
        long total = 0;
        for (int n; (n = in.read(buffer)) > 0; ) {
            total += n;
            if (total > limit) throw new IOException(L.t("Antwort unerwartet gross"));
            out.write(buffer, 0, n);
        }
        return total;
    }
}
