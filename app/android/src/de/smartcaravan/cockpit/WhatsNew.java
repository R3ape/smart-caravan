package de.smartcaravan.cockpit;

import android.app.Activity;
import android.content.SharedPreferences;

/**
 * Einmal je Fassung beim ersten Start: was neu und was behoben ist. Bei jeder neuen Version
 * die Listen hier anpassen (und dieselben in ios/CaravanCockpit/WhatsNew.swift).
 */
final class WhatsNew {
    private static final String[] NEW = {
            "Eigene Ansichten: Übersicht, Waage, Energie, Verlauf und Setup",
            "Verbindung über Bluetooth, ohne das WLAN zu wechseln (Display ab Cockpit 2.2.0, unter Setup koppeln)",
            "Übersicht als Kacheln, Wohnwagen oder beides",
            "Urlaub mit Kosten, Strom, Wasser und Gas; Verlauf mit Luftdruck (ab Cockpit 2.1.0)",
    };
    private static final String[] FIXED = {
            "Die Update-Prüfung erkennt die gemeinsame Datei für Display und Sensor (ab Cockpit 2.1.0)",
    };

    private WhatsNew() {
    }

    static void showOnce(Activity activity, SharedPreferences prefs) {
        String version = Updates.appVersion(activity);
        if (version == null || version.equals(prefs.getString("seen", null))) return;
        Sheet sheet = new Sheet(activity, "Neu in Version " + version, null);
        section(activity, sheet, "Neu", NEW);
        section(activity, sheet, "Behoben", FIXED);
        // Nur der Knopf schliesst: nicht die Zuruecktaste und kein Tippen daneben.
        sheet.dialog.setCancelable(false);
        sheet.primary("Verstanden", () -> {
            prefs.edit().putString("seen", version).apply();
            sheet.dismiss();
        }).show();
    }

    private static void section(Activity activity, Sheet sheet, String title, String[] lines) {
        if (lines.length == 0) return;
        sheet.body.addView(Ui.text(activity, title, 13, R.color.muted, true), Ui.wide(activity, 16));
        for (String line : lines) {
            sheet.body.addView(Ui.text(activity, "•  " + line, 15, R.color.text, false), Ui.wide(activity, 8));
        }
    }
}
