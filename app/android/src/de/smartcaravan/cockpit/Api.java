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
            super(L.t("Passwort falsch oder kurz gesperrt"));
        }
    }

    /** Das Display hat die Anfrage beantwortet, aber nicht mit Erfolg. */
    static final class Refused extends IOException {
        final int status;

        Refused(int status) {
            super(explain(status));
            this.status = status;
        }

        private static String explain(int status) {
            if (status == 400 || status == 422) return L.t("Das Display nimmt diesen Wert nicht an.");
            if (status == 403) return L.t("Das Display lehnt ab. Ist dort ein Passwort für die Einstellungen gesetzt, und läuft die neueste Firmware?");
            if (status == 404) return L.t("Das kennt diese Display-Firmware noch nicht.");
            if (status == 502) return L.t("Die Sensor-Box oder der Sensor ist gerade nicht erreichbar.");
            return L.t("Das Display antwortet mit Fehler {0}", status);
        }
    }

    /** Ein Weg zum Display. Die Aufrufe blockieren. */
    interface Link {
        /** body ist JSON oder null. */
        String send(String method, String path, String body, String password) throws Exception;

        default String get(String path, String password) throws Exception {
            return send("GET", path, null, password);
        }

        default String post(String path, String password) throws Exception {
            return send("POST", path, "{}", password);
        }
    }

    static Link wifi(Network network) {
        return (method, path, body, password) -> call(network, method, path, body, password);
    }

    /** Ein gekoppeltes Handy ist angemeldet; das Webpasswort braucht es hier nicht. */
    static Link bluetooth(PhoneBle ble) {
        return (method, path, body, password) -> {
            PhoneProto.Reply reply = ble.call(method, path, body);
            if (reply.status == 401) {
                throw new IOException(L.t("Dieses Handy ist am Display nicht mehr angemeldet. Kopple es neu."));
            }
            if (reply.status != 200 && reply.status != 202) throw new Refused(reply.status);
            return reply.body;
        };
    }

    private static String call(Network network, String method, String path, String body, String password)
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
            if (!method.equals("GET")) {
                c.setRequestProperty("Content-Type", "application/json");
                c.setDoOutput(true);
                try (OutputStream out = c.getOutputStream()) {
                    out.write((body == null ? "{}" : body).getBytes(StandardCharsets.UTF_8));
                }
            }
            int code = c.getResponseCode();
            if (code == 401) throw new Unauthorized();
            if (code != 200 && code != 202) throw new Refused(code);
            return Updates.read(c);
        } finally {
            c.disconnect();
        }
    }
}
