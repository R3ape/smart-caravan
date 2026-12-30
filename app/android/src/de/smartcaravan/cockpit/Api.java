package de.smartcaravan.cockpit;

import android.net.Network;
import android.util.Base64;

import java.io.IOException;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;

/** Zugriff auf die Schnittstellen des Displays, immer ueber das Caravan-WLAN. */
final class Api {
    static final String HOST = "192.168.4.1";

    private Api() {
    }

    /** Anmeldung abgelehnt oder gesperrt; wird nie von selbst wiederholt. */
    static final class Unauthorized extends IOException {
        Unauthorized() {
            super("Passwort falsch oder kurz gesperrt");
        }
    }

    static String get(Network network, String path, String password) throws Exception {
        return call(network, "GET", path, password);
    }

    static String post(Network network, String path, String password) throws Exception {
        return call(network, "POST", path, password);
    }

    private static String call(Network network, String method, String path, String password)
            throws Exception {
        HttpURLConnection c = (HttpURLConnection)
                network.openConnection(new URL("http://" + HOST + path));
        try {
            c.setRequestMethod(method);
            c.setConnectTimeout(3000);
            c.setReadTimeout(8000);
            if (password != null) {
                c.setRequestProperty("Authorization", "Basic " + Base64.encodeToString(
                        ("admin:" + password).getBytes(StandardCharsets.UTF_8), Base64.NO_WRAP));
            }
            if (method.equals("POST")) {
                c.setRequestProperty("Content-Type", "application/json");
                c.setDoOutput(true);
                try (OutputStream out = c.getOutputStream()) {
                    out.write("{}".getBytes(StandardCharsets.UTF_8));
                }
            }
            int code = c.getResponseCode();
            if (code == 401) throw new Unauthorized();
            if (code == 403) throw new IOException("Das Display lehnt ab. Ist dort ein Passwort für die Einstellungen gesetzt?");
            if (code != 200) throw new IOException("Das Display antwortet mit Fehler " + code);
            return Updates.read(c);
        } finally {
            c.disconnect();
        }
    }
}
