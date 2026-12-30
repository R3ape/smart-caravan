package de.smartcaravan.cockpit;

import android.content.Context;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.Iterator;

/**
 * Ein nachgestelltes Display zum Vorzeigen: beantwortet dieselben Anfragen mit erfundenen Werten.
 * Aenderungen bleiben nur bis zum Beenden der Demo. Die Werte stehen in demo.json,
 * dieselbe Datei nutzt die iPhone-App (ios/CaravanCockpit/Demo.swift).
 */
final class Demo implements Api.Link {
    private static final String[] MODULES = {"Innentemperatur", "Außentemperatur", "Vorzelttemperatur",
            "Frischwassertank", "Wasserwaage", "JBD-BMS", "Victron Solar", "Landstrom", "Gas"};

    private final JSONObject data;

    Demo(Context context) {
        try (InputStream in = context.getAssets().open("demo.json")) {
            ByteArrayOutputStream bytes = new ByteArrayOutputStream();
            byte[] buffer = new byte[4096];
            for (int n; (n = in.read(buffer)) > 0; ) bytes.write(buffer, 0, n);
            data = new JSONObject(new String(bytes.toByteArray(), StandardCharsets.UTF_8));
            long now = System.currentTimeMillis() / 1000;
            data.getJSONObject("/api/telemetry").getJSONObject("trip").put("start_epoch", now - 3 * 86400);
        } catch (IOException | JSONException e) {
            throw new IllegalStateException(e);
        }
    }

    @Override
    public synchronized String send(String method, String path, String body, String password) throws Exception {
        String route = path.split("\\?")[0];
        if (!method.equals("GET")) {
            change(route, body == null ? new JSONObject() : new JSONObject(body));
            return "{\"ok\":true}";
        }
        if (route.equals("/api/status")) return status();
        JSONObject answer = data.optJSONObject(route);
        if (answer == null) throw new Api.Refused(404);
        return answer.toString();
    }

    private String status() throws JSONException {
        int mask = data.getJSONObject("/api/config").getInt("modules_mask");
        JSONArray modules = new JSONArray();
        for (int i = 0; i < MODULES.length; i++) {
            boolean on = (mask & 1 << i) != 0;
            modules.put(new JSONObject().put("name", MODULES[i]).put("enabled", on)
                    .put("state", on ? "OK" : "Deaktiviert").put("message", "OK"));
        }
        return new JSONObject().put("modules", modules).toString();
    }

    private void change(String route, JSONObject body) throws JSONException {
        JSONObject config = data.getJSONObject("/api/config");
        JSONObject t = data.getJSONObject("/api/telemetry");
        JSONObject trip = t.getJSONObject("trip");
        long now = System.currentTimeMillis() / 1000;
        switch (route) {
            case "/api/trip/start":
                trip.put("active", true).put("start_epoch", now).put("stop_epoch", 0)
                        .put("water_l", 0).put("gas_kg", 0);
                t.getJSONObject("shore").put("energy_kwh_trip", 0);
                break;
            case "/api/trip/stop":
                trip.put("active", false).put("stop_epoch", now);
                break;
            case "/api/level/zero":
                t.getJSONObject("level").put("pitch_mm", 0).put("roll_mm", 0);
                break;
            case "/api/config/brightness":
                config.put("brightness", body.get("value"));
                data.getJSONObject("/api/config/dimming").put("brightness", body.get("value"));
                break;
            case "/api/config/dimming":
            case "/api/config/altitude":
                merge(data.getJSONObject(route), body);
                break;
            case "/api/config/language":
                config.put("lang", body.get("value"));
                break;
            case "/api/config/awning_label":
                config.put("awning_label", body.get("value"));
                break;
            case "/api/config/inside":
                config.put("inside_mode", body.get("mode"));
                t.getJSONObject("climate").put("inside_mode", body.get("mode"));
                break;
            case "/api/config/modules":
                config.put("modules_mask", body.get("mask"));
                break;
            case "/api/config/battery":
                config.put("battery_capacity_ah", body.get("capacity_ah"))
                        .put("battery_reserve_pct", body.get("reserve_pct"));
                break;
            case "/api/config/energy":
                config.put("energy_price", body.get("price"));
                t.put("energy_price", body.get("price"));
                break;
            case "/api/config/shelly":
                config.put("shelly_host", body.get("host"));
                break;
            case "/api/config/victron_prio":
                config.put("victron_prio", body.get("prio"));
                break;
            case "/api/config/calibration":
                JSONObject tank = body.optJSONObject("tank"), level = body.optJSONObject("level");
                if (tank != null) {
                    config.put("tank_empty_mm", tank.get("emptyMm")).put("tank_full_mm", tank.get("fullMm"))
                            .put("tank_capacity_l", tank.get("capacityL"));
                }
                if (level != null) {
                    config.put("vehicle_width_mm", level.get("widthMm")).put("vehicle_length_mm", level.get("lengthMm"));
                }
                break;
            case "/api/gas/source":
                config.put("gas_source", body.get("source"));
                t.getJSONObject("gas").put("source", body.get("source"));
                break;
            case "/api/gas/reader":
                t.getJSONObject("gas").put("reader", body.get("reader"));
                break;
            case "/api/config/ap":
                data.getJSONObject(route).put("ssid", body.get("ssid"));
                break;
            case "/api/logging":
                merge(data.getJSONObject(route), body);
                break;
            default:
                // Suchen, Koppeln und aehnliches gelten als erledigt.
        }
    }

    private static void merge(JSONObject into, JSONObject from) throws JSONException {
        for (Iterator<String> keys = from.keys(); keys.hasNext(); ) {
            String key = keys.next();
            into.put(key, from.get(key));
        }
    }
}
