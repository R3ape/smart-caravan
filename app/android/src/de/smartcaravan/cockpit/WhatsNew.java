package de.smartcaravan.cockpit;

import android.app.Activity;
import android.content.SharedPreferences;

/**
 * Einmal je Fassung beim ersten Start: was neu und was behoben ist. Bei jeder neuen Version
 * die Listen hier anpassen (und dieselben in ios/CaravanCockpit/WhatsNew.swift).
 */
final class WhatsNew {
    private static final String[] NEW = {
            "Warnungen ganz oben in der Übersicht, mit Quittieren und Mitteilungen",
            "Abfahrts-Checkliste",
            "CO2-Wert, -Einstellungen und -Verlauf; Strom am Landstrom-Anschluss",
            "Warnungen auch im Hintergrund, einschaltbar unter Setup",
            "Wettertendenz farbig: besser grün, schlechter orange, schnell schlechter rot",
            "Firmware-Vorabversionen zur Auswahl, einschaltbar unter Setup",
            "Release Notes vor dem Laden ansehen",
    };
    private static final String[] FIXED = {};

    private WhatsNew() {
    }

    static void showOnce(Activity activity, SharedPreferences prefs) {
        String version = Updates.appVersion(activity);
        if (version == null || version.equals(prefs.getString("seen", null))) return;
        Sheet sheet = new Sheet(activity, L.t("Neu in Version {0}", version), null);
        section(activity, sheet, L.t("Neu"), NEW);
        section(activity, sheet, L.t("Behoben"), FIXED);
        // Nur der Knopf schliesst: nicht die Zuruecktaste und kein Tippen daneben.
        sheet.dialog.setCancelable(false);
        sheet.primary(L.t("Verstanden"), () -> {
            prefs.edit().putString("seen", version).apply();
            sheet.dismiss();
        }).show();
    }

    private static void section(Activity activity, Sheet sheet, String title, String[] lines) {
        if (lines.length == 0) return;
        sheet.body.addView(Ui.text(activity, title, 13, R.color.muted, true), Ui.wide(activity, 16));
        for (String line : lines) {
            line = L.t(line);
            sheet.body.addView(Ui.text(activity, "•  " + line, 15, R.color.text, false), Ui.wide(activity, 8));
        }
    }
}
