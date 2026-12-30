package de.smartcaravan.cockpit;

import android.app.Activity;
import android.content.SharedPreferences;

/**
 * Einmal je Fassung beim ersten Start: was neu und was behoben ist. Bei jeder neuen Version
 * die Listen hier anpassen (und dieselben in ios/CaravanCockpit/WhatsNew.swift).
 */
final class WhatsNew {
    private static final String[] NEW = {
            "App auf Deutsch, Englisch und Niederländisch, je nach Sprache des Handys",
            "Demo-Modus zum Ansehen der App ohne Display",
            "Alle Einstellungen des Displays direkt in der App, unter Setup nach Themen; die Weboberfläche brauchst du nur noch für Updates",
            "Eigene Anzeige für den Temperaturfühler am Display",
            "Verlauf als CSV und Sicherung der Einstellungen speichern",
    };
    private static final String[] FIXED = {
            "Der zweite Temperaturfühler heißt jetzt wie am Display: Innen 2 oder Vorzelt",
            "Victron: nicht mehr „Offline“, wenn er nur nicht lädt; die PV-Spannung nennt, dass sie das Kabel braucht",
    };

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
