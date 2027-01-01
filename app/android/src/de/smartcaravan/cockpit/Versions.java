package de.smartcaravan.cockpit;

import java.util.regex.Matcher;
import java.util.regex.Pattern;

/** Versionsvergleich ohne Android-Abhaengigkeiten, damit er am Rechner testbar ist. */
final class Versions {
    private static final Pattern NUMBER = Pattern.compile("\\d{1,5}\\.\\d{1,5}\\.\\d{1,5}");
    private static final Pattern PACKAGE =
            Pattern.compile(
                    "Caravan(Display-Cockpit|Cockpit|Sensor|Update)-(\\d{1,5}\\.\\d{1,5}\\.\\d{1,5})\\.scu");

    private static final Pattern APP =
            Pattern.compile("CaravanCockpit-(\\d{1,5}\\.\\d{1,5}\\.\\d{1,5})\\.apk");

    private Versions() {
    }

    static boolean valid(String version) {
        return version != null && NUMBER.matcher(version).matches();
    }

    /** true nur, wenn beide bekannt sind und "latest" hoeher ist als "installed". */
    static boolean newer(String latest, String installed) {
        if (!valid(latest) || !valid(installed)) return false;
        String[] a = latest.split("\\.");
        String[] b = installed.split("\\.");
        for (int i = 0; i < 3; i++) {
            int difference = Integer.parseInt(a[i]) - Integer.parseInt(b[i]);
            if (difference != 0) return difference > 0;
        }
        return false;
    }

    /** Ab dieser Version versteht das Display eine Datei mit Sensor- und Display-Firmware. */
    private static final String FIRST_BUNDLE = "2.1.0";

    /**
     * Soll statt der Einzeldateien die Sammeldatei angeboten werden? Ihre Version ist die
     * des Displays. Aeltere Displays koennen sie nicht lesen.
     */
    static boolean useBundle(String bundle, String installedDisplay) {
        return newer(bundle, installedDisplay) && !newer(FIRST_BUNDLE, installedDisplay);
    }

    /**
     * Der Text eines Releases fuer Menschen: ohne Markdown-Zeichen und ohne die Anleitung zum
     * Installieren. Zeilen mit fuehrendem "#" sind Zwischenueberschriften.
     */
    static java.util.List<String> notes(String body) {
        java.util.List<String> lines = new java.util.ArrayList<>();
        for (String line : body.split("\r?\n")) {
            if (line.startsWith("## Installieren")) break;
            if (line.startsWith("## ")) continue;   // Titel des Releases
            String text = line.replaceAll("\\[([^\\]]*)\\]\\([^)]*\\)", "$1").replace("**", "").replace("`", "")
                    .replace("*", "").replaceFirst("^>\\s*", "").replaceFirst("^\\s*- ", "• ")
                    .replaceFirst("^#{3,}\\s*", "#").trim();
            if (!text.isEmpty()) lines.add(text);
        }
        return lines;
    }

    /** {"app"|"display"|"sensor"|"bundle", Version} zu einem Dateinamen aus einem Release, sonst null. */
    static String[] parsePackage(String file) {
        Matcher app = APP.matcher(file);
        if (app.matches()) return new String[]{"app", app.group(1)};
        Matcher m = PACKAGE.matcher(file);
        if (!m.matches()) return null;
        String kind = m.group(1).equals("Sensor") ? "sensor" : m.group(1).equals("Update") ? "bundle" : "display";
        return new String[]{kind, m.group(2)};
    }
}
