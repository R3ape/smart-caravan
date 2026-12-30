package de.smartcaravan.cockpit;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.util.Locale;

/**
 * Sprache der App: folgt dem Handy (Deutsch, Niederlaendisch, sonst Englisch).
 * Schluessel ist der deutsche Text; lang.json teilen sich beide Apps.
 */
final class L {
    private static final JSONObject TABLE = load();

    private L() {
    }

    private static JSONObject load() {
        try (InputStream in = L.class.getResourceAsStream("/lang.json")) {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buffer = new byte[8192];
            for (int n; (n = in.read(buffer)) > 0; ) out.write(buffer, 0, n);
            return new JSONObject(out.toString("UTF-8"));
        } catch (Exception e) {
            return new JSONObject();
        }
    }

    static String language() {
        String language = Locale.getDefault().getLanguage();
        return language.equals("de") || language.equals("nl") ? language : "en";
    }

    /** Uebersetzt und setzt {0}, {1} ein. Unbekannte Texte bleiben, wie sie sind. */
    static String t(String german, Object... values) {
        String text = german;
        JSONArray row = language().equals("de") ? null : TABLE.optJSONArray(german);
        if (row != null) text = row.optString(language().equals("nl") ? 1 : 0, german);
        for (int i = 0; i < values.length; i++) text = text.replace("{" + i + "}", String.valueOf(values[i]));
        return text;
    }

    /** Fuer Zahlen: Komma auf Deutsch und Niederlaendisch, Punkt auf Englisch. */
    static Locale locale() {
        switch (language()) {
            case "de": return Locale.GERMANY;
            case "nl": return new Locale("nl", "NL");
            default: return Locale.UK;
        }
    }

    static String dayPattern() {
        return language().equals("de") ? "dd.MM." : language().equals("nl") ? "dd-MM" : "dd/MM";
    }

    static String timePattern() {
        String day = language().equals("de") ? "dd.MM.yyyy" : language().equals("nl") ? "dd-MM-yyyy" : "dd/MM/yyyy";
        return day + " HH:mm";
    }

    /** Trennzeichen der CSV-Datei, passend zum Excel der Sprache. */
    static char column() {
        return language().equals("en") ? ',' : ';';
    }

    static char decimal() {
        return language().equals("en") ? '.' : ',';
    }
}
