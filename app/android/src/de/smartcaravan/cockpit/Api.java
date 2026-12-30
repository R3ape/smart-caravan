package de.smartcaravan.cockpit;

import android.net.Network;
import android.util.Base64;

import java.io.IOException;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;

/** Zugriff auf die Schnittstellen des Displays, ueber Bluetooth oder das Caravan-WLAN. */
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

    /** Ein Weg zum Display. Die Aufrufe blockieren. */
    interface Link {
        String get(String path, String password) throws Exception;

        String post(String path, String password) throws Exception;
    }

    static Link wifi(Network network) {
        return new Link() {
            @Override
            public String get(String path, String password) throws Exception {
                return call(network, "GET", path, password);
            }

            @Override
            public String post(String path, String password) throws Exception {
                return call(network, "POST", path, password);
            }
        };
    }

    /** Ein gekoppeltes Handy ist angemeldet; das Webpasswort braucht es hier nicht. */
    static Link bluetooth(PhoneBle ble) {
        return new Link() {
            @Override
            public String get(String path, String password) throws Exception {
                return body(ble.call("GET", path, null));
            }

            @Override
            public String post(String path, String password) throws Exception {
                return body(ble.call("POST", path, "{}"));
            }
        };
    }

    private static String body(PhoneProto.Reply reply) throws IOException {
        if (reply.status == 401) throw new IOException("Dieses Handy ist am Display nicht mehr angemeldet. Kopple es neu.");
        if (reply.status != 200) throw new IOException("Das Display antwortet mit Fehler " + reply.status);
        return reply.body;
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
