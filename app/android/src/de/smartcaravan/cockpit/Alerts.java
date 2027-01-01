package de.smartcaravan.cockpit;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.service.notification.StatusBarNotification;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.HashSet;
import java.util.Set;

/**
 * Meldet Warnungen des Displays am Handy, jede genau einmal: gemerkt wird je Warnung ihre
 * laufende Nummer (seq) zur Liste (list_id). Nutzen die App und der Hintergrunddienst.
 */
final class Alerts {
    static final String EXTRA_ACK = "ack";
    private static final String[] CHANNELS = {"warn_hint", "warn_alert", "warn_alarm"};

    private Alerts() {
    }

    static synchronized void announce(Context context, JSONObject list) {
        JSONArray warnings = list.optJSONArray("warnings");
        if (warnings == null) return;
        NotificationManager manager = context.getSystemService(NotificationManager.class);
        SharedPreferences seen = context.getSharedPreferences("alerts", Context.MODE_PRIVATE);
        String id = String.valueOf(list.optLong("list_id"));
        if (!id.equals(seen.getString("list_id", ""))) seen.edit().clear().putString("list_id", id).apply();
        channels(manager);
        Set<String> open = new HashSet<>();
        for (int i = 0; i < warnings.length(); i++) {
            JSONObject w = warnings.optJSONObject(i);
            if (w == null || w.optBoolean("acknowledged")) continue;
            String name = w.optString("id");
            open.add(name);
            long seq = w.optLong("seq");
            if (seen.getLong("seq_" + name, -1) == seq || !manager.areNotificationsEnabled()) continue;
            manager.notify(name, 2, build(context, w));
            seen.edit().putLong("seq_" + name, seq).apply();
        }
        // Beendete und quittierte Meldungen verschwinden auch aus der Mitteilungszentrale.
        for (StatusBarNotification shown : manager.getActiveNotifications()) {
            if (shown.getId() == 2 && shown.getTag() != null && !open.contains(shown.getTag())) {
                manager.cancel(shown.getTag(), 2);
            }
        }
    }

    private static void channels(NotificationManager manager) {
        String[] names = {L.t("Hinweise"), L.t("Warnungen"), L.t("Alarme")};
        int[] importance = {NotificationManager.IMPORTANCE_LOW, NotificationManager.IMPORTANCE_DEFAULT,
                NotificationManager.IMPORTANCE_HIGH};
        for (int i = 0; i < CHANNELS.length; i++) {
            manager.createNotificationChannel(new NotificationChannel(CHANNELS[i], names[i], importance[i]));
        }
    }

    private static Notification build(Context context, JSONObject w) {
        String name = w.optString("id");
        String text = w.optString("action");
        if (!w.optString("detail").isEmpty()) text += "\n" + w.optString("detail");
        int flags = PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT;
        PendingIntent open = PendingIntent.getActivity(context, 0, new Intent(context, MainActivity.class), flags);
        PendingIntent ack = PendingIntent.getActivity(context, name.hashCode(),
                new Intent(context, MainActivity.class).setAction("ack:" + name).putExtra(EXTRA_ACK, name), flags);
        int level = Math.max(1, Math.min(3, w.optInt("level", 2)));
        return new Notification.Builder(context, CHANNELS[level - 1])
                .setSmallIcon(R.drawable.notify)
                .setContentTitle(w.optString("title"))
                .setContentText(text)
                .setStyle(new Notification.BigTextStyle().bigText(text))
                .setContentIntent(open)
                .addAction(new Notification.Action.Builder(null, L.t("Quittieren"), ack).build())
                .setAutoCancel(true)
                .build();
    }
}
