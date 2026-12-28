package de.smartcaravan.cockpit;

import java.util.regex.Matcher;
import java.util.regex.Pattern;

/** Versionsvergleich ohne Android-Abhaengigkeiten, damit er am Rechner testbar ist. */
final class Versions {
    private static final Pattern NUMBER = Pattern.compile("\\d{1,5}\\.\\d{1,5}\\.\\d{1,5}");
    private static final Pattern PACKAGE =
            Pattern.compile("Caravan(Display-Cockpit|Sensor)-(\\d{1,5}\\.\\d{1,5}\\.\\d{1,5})\\.scu");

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

    /** {"app"|"display"|"sensor", Version} zu einem Dateinamen aus einem Release, sonst null. */
    static String[] parsePackage(String file) {
        Matcher app = APP.matcher(file);
        if (app.matches()) return new String[]{"app", app.group(1)};
        Matcher m = PACKAGE.matcher(file);
        if (!m.matches()) return null;
        return new String[]{m.group(1).equals("Sensor") ? "sensor" : "display", m.group(2)};
    }
}
