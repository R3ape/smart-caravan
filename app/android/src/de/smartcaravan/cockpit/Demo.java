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
            data.getJSONObject("/api/charge").put("charge_expected", now + 15 * 3600);
        } catch (IOException | JSONException e) {
            throw new IllegalStateException(e);
        }
    }

    @Override
    public synchronized String send(String method, String path, String body, String password) throws Exception {
        String route = path.split("\\?")[0];
        if (!method.equals("GET")) {
            JSONObject values = body == null ? new JSONObject() : new JSONObject(body);
            change(route, values);
            // Wie am Display: Quittieren und Checkliste antworten mit der ganzen Liste.
            if (route.startsWith("/api/charge")) return data.getJSONObject("/api/charge").toString();
            if (route.equals("/api/climate")) return data.getJSONObject("/api/climate").toString();
            if (route.equals("/api/warnings/ack")) return translated("/api/warnings");
            if (route.startsWith("/api/checklist/")) return translated("/api/checklist");
            return "{\"ok\":true}";
        }
        if (route.equals("/api/status")) return status();
        if (route.equals("/api/warnings") || route.equals("/api/checklist")) return translated(route);
        JSONObject answer = data.optJSONObject(route);
        if (answer == null) throw new Api.Refused(404);
        if (route.equals("/api/history")) {   // die Zeitskala endet jetzt
            long now = System.currentTimeMillis() / 1000;
            answer.put("window_end", now).put("chart_start", now - (path.endsWith("days=7") ? 7 : 1) * 86400);
        }
        return answer.toString();
    }

    /** Am Display kommen die Texte in dessen Sprache; die Demo nimmt die des Handys. */
    private String translated(String route) throws JSONException {
        JSONObject copy = new JSONObject(data.getJSONObject(route).toString());
        JSONArray list = copy.getJSONArray(route.endsWith("warnings") ? "warnings" : "items");
        for (int i = 0; i < list.length(); i++) {
            JSONObject entry = list.getJSONObject(i);
            for (String key : new String[]{"title", "action", "detail", "hint"}) {
                if (!entry.optString(key).isEmpty()) entry.put(key, L.t(entry.getString(key)));
            }
        }
        return copy.toString();
    }

    private void checklist(String command, JSONObject body) throws JSONException {
        JSONObject list = data.getJSONObject("/api/checklist");
        JSONArray items = list.getJSONArray("items");
        if (command.equals("add")) {
            items.put(new JSONObject().put("id", "c" + items.length()).put("title", body.get("title"))
                    .put("checked", false).put("hidden", false).put("custom", true).put("locked", false).put("hint", ""));
        }
        int done = 0, total = 0;
        for (int i = items.length() - 1; i >= 0; i--) {
            JSONObject item = items.getJSONObject(i);
            if (command.equals("reset")) item.put("checked", false);
            if (item.getString("id").equals(body.optString("id"))) {
                if (command.equals("remove")) {
                    items.remove(i);
                    continue;
                }
                if (body.has("checked")) item.put("checked", body.get("checked"));
                if (body.has("hidden")) item.put("hidden", body.get("hidden"));
            }
            if (!item.getBoolean("hidden")) {
                total++;
                if (item.getBoolean("checked")) done++;
            }
        }
        list.put("done", done).put("total", total);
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

    private void change(String route, JSONObject body) throws Exception {
        JSONObject config = data.getJSONObject("/api/config");
        JSONObject t = data.getJSONObject("/api/telemetry");
        JSONObject trip = t.getJSONObject("trip");
        long now = System.currentTimeMillis() / 1000;
        if (route.startsWith("/api/checklist/")) {
            checklist(route.substring("/api/checklist/".length()), body);
            return;
        }
        switch (route) {
            case "/api/charge":
                charge(body);
                break;
            case "/api/charge/action":
                chargeAction(body);
                break;
            case "/api/climate":
                JSONObject climate = data.getJSONObject(route);
                merge(climate, body);
                if (body.has("on")) {
                    boolean on = body.getBoolean("on");
                    climate.put("state", on ? 5 : 0).put("last_command", on ? 2 : 0);
                }
                break;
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
            case "/api/warnings/ack":
                JSONArray list = data.getJSONObject("/api/warnings").getJSONArray("warnings");
                for (int i = 0; i < list.length(); i++) {
                    JSONObject w = list.getJSONObject(i);
                    if (w.getString("id").equals(body.optString("id"))) w.put("acknowledged", true);
                }
                break;
            case "/api/config/warnings":
                merge(data.getJSONObject(route), body);
                break;
            case "/api/config/co2":
                merge(t.getJSONObject("co2"), body);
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

    private void charge(JSONObject body) throws Exception {
        JSONObject c = data.getJSONObject("/api/charge");
        if (body.has("profile") && !c.getBoolean("confirmed")) throw new Api.Refused(422);
        if (body.has("departure") && body.getLong("departure") != 0
                && body.getLong("departure") <= System.currentTimeMillis() / 1000) throw new Api.Refused(422);
        merge(c, body);
        boolean full = c.getBoolean("full_now"), off = c.getInt("profile") == 0;
        c.put("on", full || off).put("wanted_on", full || off).put("power", full || off ? 96 : 0)
                .put("reason", off ? 0 : full ? 3 : 7).put("finding", full || off ? 2 : 1)
                .put("charge_expected", full || off ? 0 : System.currentTimeMillis() / 1000 + 15 * 3600);
    }

    private void chargeAction(JSONObject body) throws Exception {
        JSONObject c = data.getJSONObject("/api/charge");
        JSONArray found = c.getJSONArray("found");
        String what = body.getString("action"), host = body.optString("host");
        switch (what) {
            case "assign":
            case "shore":
                for (int i = 0; i < found.length(); i++) {
                    JSONObject f = found.getJSONObject(i);
                    boolean hit = f.getString("host").equals(host);
                    if (what.equals("shore")) f.put("shore", hit);
                    else if (hit) f.put("shore", false);
                    if (hit && what.equals("assign")) {
                        c.put("configured", true).put("confirmed", false).put("test_done", false).put("profile", 0)
                                .put("host", host).put("id", f.getString("id")).put("model", f.getString("model"))
                                .put("online", true).put("on", true).put("reason", 0).put("finding", 2).put("power", 96).put("charge_expected", 0);
                    }
                    if (hit && what.equals("shore") && f.getString("id").equals(c.getString("id"))) unassign(c);
                }
                break;
            case "test":
                c.put("test_done", true);
                break;
            case "confirm":
                c.put("confirmed", true);
                break;
            case "remove":
                unassign(c);
                break;
            default:
                // Suchen ist in der Demo sofort fertig.
        }
    }

    private static void unassign(JSONObject c) throws JSONException {
        c.put("configured", false).put("confirmed", false).put("test_done", false).put("profile", 0)
                .put("host", "").put("id", "").put("model", "").put("charge_expected", 0);
    }

    private static void merge(JSONObject into, JSONObject from) throws JSONException {
        for (Iterator<String> keys = from.keys(); keys.hasNext(); ) {
            String key = keys.next();
            into.put(key, from.get(key));
        }
    }
}
