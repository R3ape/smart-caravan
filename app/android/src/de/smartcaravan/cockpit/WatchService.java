package de.smartcaravan.cockpit;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.IBinder;
import android.os.PowerManager;

import org.json.JSONObject;

/**
 * Holt die Warnliste ueber Bluetooth, waehrend die App nicht zu sehen ist. Solange die App offen
 * ist, haelt der Dienst still und ueberlaesst ihr die Verbindung. Ab Cockpit 2.3.3 meldet das
 * Display Aenderungen selbst; aeltere Firmware wird regelmaessig gefragt.
 */
public class WatchService extends Service {
    private static final long EVERY = 20_000;
    private static final long RETRY = 60_000;
    private static final Object WAKE = new Object();
    private static volatile boolean appVisible = true;
    private static volatile PhoneBle current;

    private volatile boolean running;
    private Thread worker;
    private PowerManager.WakeLock awake;
    /** Das Display hat eine Aenderung gemeldet oder die Verbindung ging verloren. */
    private volatile boolean due;

    private void changed() {
        synchronized (WAKE) {
            // Die Meldung weckt das Handy nur kurz; bis zur Antwort wach halten.
            awake.acquire(60_000);
            due = true;
            WAKE.notifyAll();
        }
    }

    static boolean wanted(Context context) {
        return context.getSharedPreferences("app", MODE_PRIVATE).getBoolean("background", false);
    }

    /** Startet oder beendet den Dienst passend zu Schalter, Kopplung und Demo. Nur bei sichtbarer App rufen. */
    static void update(Context context) {
        boolean demo = context.getSharedPreferences("app", MODE_PRIVATE).getBoolean("demo", false);
        Intent service = new Intent(context, WatchService.class);
        if (wanted(context) && !demo && KeyVault.paired(context)) {
            try {
                context.startForegroundService(service);
            } catch (RuntimeException e) {
                // Ohne Bluetooth-Berechtigung laesst Android den Dienst nicht starten.
            }
        } else {
            context.stopService(service);
        }
    }

    static void visible(boolean visible) {
        appVisible = visible;
        PhoneBle ble = current;
        if (visible && ble != null) ble.close();
        synchronized (WAKE) {
            WAKE.notifyAll();
        }
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        NotificationManager manager = getSystemService(NotificationManager.class);
        manager.createNotificationChannel(new NotificationChannel("watch", L.t("Überwachung im Hintergrund"),
                NotificationManager.IMPORTANCE_LOW));
        Notification note = new Notification.Builder(this, "watch")
                .setSmallIcon(R.drawable.notify)
                .setContentTitle(L.t("Warnungen werden überwacht"))
                .setContentText(L.t("Über Bluetooth, solange das Display in Reichweite ist."))
                .setContentIntent(PendingIntent.getActivity(this, 0, new Intent(this, MainActivity.class),
                        PendingIntent.FLAG_IMMUTABLE))
                .setOngoing(true)
                .build();
        try {
            startForeground(3, note, ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE);
        } catch (RuntimeException e) {
            stopSelf();
            return START_NOT_STICKY;
        }
        if (worker == null) {
            running = true;
            worker = new Thread(this::watch);
            worker.start();
        }
        return START_STICKY;
    }

    private void watch() {
        awake = getSystemService(PowerManager.class)
                .newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "caravan:watch");
        awake.setReferenceCounted(false);
        PhoneBle ble = null;
        while (running) {
            long pause = EVERY;
            boolean quiet = false;   // nur noch auf eine Meldung warten
            if (appVisible) {
                if (ble != null) ble.close();
                ble = null;
                current = null;
                if (awake.isHeld()) awake.release();
                pause = 0;   // bis die App verschwindet
            } else {
                // Ohne Wachhalten schlaeft das Handy zwischen zwei Abfragen ein.
                awake.acquire(10 * 60_000);
                try {
                    String key = KeyVault.load(this);
                    if (key == null) {
                        stopSelf();
                        break;
                    }
                    due = false;
                    if (ble == null) {
                        ble = new PhoneBle(this, this::changed);
                        current = ble;
                        // Die App koennte inzwischen wieder da sein.
                        if (appVisible) continue;
                        ble.connect(KeyVault.address(this));
                        if (!ble.auth(key)) {
                            stopSelf();
                            break;
                        }
                        ble.listen(this::changed);
                    }
                    PhoneProto.Reply reply = ble.call("GET", "/api/warnings", null);
                    if (reply.status == 200) {
                        Alerts.announce(this, new JSONObject(reply.body));
                        if (ble.listening()) {
                            quiet = true;
                            pause = 0;
                        }
                    }
                } catch (Exception e) {
                    if (ble != null) ble.close();
                    ble = null;
                    current = null;
                    due = false;   // sonst faengt ein Fehler sofort den naechsten Versuch an
                    pause = RETRY;
                }
            }
            synchronized (WAKE) {
                try {
                    // Ein Sichtbarwechsel oder eine Meldung weckt sofort (0: ohne Frist).
                    if (running && (appVisible || !due && (pause != 0 || quiet))) {
                        if (quiet && !appVisible && awake.isHeld()) awake.release();
                        WAKE.wait(pause);
                    }
                } catch (InterruptedException e) {
                    break;
                }
            }
        }
        if (ble != null) ble.close();
        current = null;
        if (awake.isHeld()) awake.release();
    }

    @Override
    public void onDestroy() {
        running = false;
        PhoneBle ble = current;
        if (ble != null) ble.close();
        synchronized (WAKE) {
            WAKE.notifyAll();
        }
        super.onDestroy();
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }
}
