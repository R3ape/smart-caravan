import Foundation

/// Ein nachgestelltes Display zum Vorzeigen: beantwortet dieselben Anfragen mit erfundenen Werten.
/// Aenderungen bleiben nur bis zum Beenden der Demo. Die Werte stehen in demo.json,
/// dieselbe Datei nutzt die Android-App (Demo.java).
final class DemoDisplay {
    private static let modules = ["Innentemperatur", "Außentemperatur", "Vorzelttemperatur", "Frischwassertank",
                                  "Wasserwaage", "JBD-BMS", "Victron Solar", "Landstrom", "Gas"]

    private var data: [String: [String: Any]] = [:]

    init() {
        if let url = Bundle.main.url(forResource: "demo", withExtension: "json"),
           let bytes = try? Data(contentsOf: url),
           let json = (try? JSONSerialization.jsonObject(with: bytes)) as? [String: [String: Any]] {
            data = json
        }
        edit("/api/telemetry", "trip") { $0["start_epoch"] = Self.now - 3 * 86400 }
        data["/api/charge"]?["charge_expected"] = Self.now + 15 * 3600
    }

    private static var now: Int { Int(Date().timeIntervalSince1970) }

    /// nil: diese Adresse gibt es nicht.
    func answer(_ method: String, _ path: String, _ body: [String: Any]) -> [String: Any]? {
        let route = String(path.prefix { $0 != "?" })
        if method != "GET" {
            change(route, body)
            // Wie am Display: Quittieren und Checkliste antworten mit der ganzen Liste.
            if route.hasPrefix("/api/charge") { return data["/api/charge"] }
            if route == "/api/climate" { return data[route] }
            if route == "/api/warnings/ack" { return translated("/api/warnings", "warnings") }
            if route.hasPrefix("/api/checklist/") { return translated("/api/checklist", "items") }
            return ["ok": true]
        }
        if route == "/api/status" { return status }
        if route == "/api/warnings" { return translated(route, "warnings") }
        if route == "/api/checklist" { return translated(route, "items") }
        if route == "/api/history" {   // die Zeitskala endet jetzt
            var copy = data[route]
            copy?["window_end"] = Self.now
            copy?["chart_start"] = Self.now - (path.hasSuffix("days=7") ? 7 : 1) * 86400
            return copy
        }
        return data[route]
    }

    /// Am Display kommen die Texte in dessen Sprache; die Demo nimmt die des iPhones.
    private func translated(_ route: String, _ key: String) -> [String: Any]? {
        var copy = data[route]
        copy?[key] = (data[route]?[key] as? [[String: Any]] ?? []).map { entry -> [String: Any] in
            var next = entry
            for field in ["title", "action", "detail", "hint"] {
                if let text = entry[field] as? String, !text.isEmpty { next[field] = tr(text) }
            }
            return next
        }
        return copy
    }

    private func checklist(_ command: String, _ body: [String: Any]) {
        let path = "/api/checklist"
        var items = data[path]?["items"] as? [[String: Any]] ?? []
        let id = body["id"] as? String
        switch command {
        case "add":
            items.append(["id": "c\(items.count)", "title": body["title"] ?? "", "checked": false, "hidden": false,
                          "custom": true, "locked": false, "hint": ""])
        case "reset":
            for i in items.indices { items[i]["checked"] = false }
        case "remove":
            items.removeAll { $0["id"] as? String == id }
        default:
            for i in items.indices where items[i]["id"] as? String == id {
                if let checked = body["checked"] { items[i]["checked"] = checked }
                if let hidden = body["hidden"] { items[i]["hidden"] = hidden }
            }
        }
        let shown = items.filter { !(($0["hidden"] as? NSNumber)?.boolValue ?? false) }
        data[path]?["items"] = items
        data[path]?["total"] = shown.count
        data[path]?["done"] = shown.filter { ($0["checked"] as? NSNumber)?.boolValue ?? false }.count
    }

    private func flag(_ value: Any?) -> Bool { (value as? NSNumber)?.boolValue ?? false }

    private func charge(_ body: [String: Any]) {
        var c = data["/api/charge"] ?? [:]
        c.merge(body) { _, new in new }
        let full = flag(c["full_now"]), off = (c["profile"] as? NSNumber)?.intValue == 0
        let charging = full || off
        c["on"] = charging
        c["wanted_on"] = charging
        c["power"] = charging ? 96 : 0
        c["reason"] = off ? 0 : full ? 3 : 7
        c["finding"] = charging ? 2 : 1
        c["charge_expected"] = charging ? 0 : Self.now + 15 * 3600
        data["/api/charge"] = c
    }

    private func chargeAction(_ body: [String: Any]) {
        var c = data["/api/charge"] ?? [:]
        var found = c["found"] as? [[String: Any]] ?? []
        let what = body["action"] as? String ?? "", host = body["host"] as? String ?? ""
        func unassign() {
            c.merge(["configured": false, "confirmed": false, "test_done": false, "profile": 0,
                     "host": "", "id": "", "model": "", "charge_expected": 0]) { _, new in new }
        }
        switch what {
        case "assign", "shore":
            for i in found.indices {
                let hit = found[i]["host"] as? String == host
                if what == "shore" { found[i]["shore"] = hit } else if hit { found[i]["shore"] = false }
                guard hit else { continue }
                if what == "assign" {
                    c.merge(["configured": true, "confirmed": false, "test_done": false, "profile": 0, "host": host,
                             "id": found[i]["id"] ?? "", "model": found[i]["model"] ?? "", "online": true,
                             "on": true, "reason": 0, "finding": 2, "power": 96, "charge_expected": 0]) { _, new in new }
                } else if found[i]["id"] as? String == c["id"] as? String {
                    unassign()
                }
            }
        case "test": c["test_done"] = true
        case "confirm": c["confirmed"] = true
        case "remove": unassign()
        default: break   // Suchen ist in der Demo sofort fertig.
        }
        c["found"] = found
        data["/api/charge"] = c
    }

    private var status: [String: Any] {
        let mask = data["/api/config"]?["modules_mask"] as? Int ?? 511
        return ["modules": Self.modules.enumerated().map { index, name -> [String: Any] in
            let on = mask & (1 << index) != 0
            return ["name": name, "enabled": on, "state": on ? "OK" : "Deaktiviert", "message": "OK"]
        }]
    }

    private func edit(_ path: String, _ key: String, _ change: (inout [String: Any]) -> Void) {
        var inner = data[path]?[key] as? [String: Any] ?? [:]
        change(&inner)
        data[path]?[key] = inner
    }

    private func change(_ route: String, _ body: [String: Any]) {
        let config = "/api/config", t = "/api/telemetry"
        if route.hasPrefix("/api/checklist/") {
            checklist(String(route.dropFirst("/api/checklist/".count)), body)
            return
        }
        switch route {
        case "/api/charge":
            charge(body)
        case "/api/charge/action":
            chargeAction(body)
        case "/api/climate":
            data[route]?.merge(body) { _, new in new }
            if let on = body["on"] as? Bool {
                data[route]?["state"] = on ? 5 : 0
                data[route]?["last_command"] = on ? 2 : 0
            }
        case "/api/warnings/ack":
            let list = data["/api/warnings"]?["warnings"] as? [[String: Any]] ?? []
            data["/api/warnings"]?["warnings"] = list.map { entry -> [String: Any] in
                var next = entry
                if entry["id"] as? String == body["id"] as? String { next["acknowledged"] = true }
                return next
            }
        case "/api/config/warnings":
            data[route]?.merge(body) { _, new in new }
        case "/api/config/co2":
            edit(t, "co2") { $0.merge(body) { _, new in new } }
        case "/api/trip/start":
            edit(t, "trip") {
                $0["active"] = true; $0["start_epoch"] = Self.now; $0["stop_epoch"] = 0
                $0["water_l"] = 0; $0["gas_kg"] = 0
            }
            edit(t, "shore") { $0["energy_kwh_trip"] = 0 }
        case "/api/trip/stop":
            edit(t, "trip") { $0["active"] = false; $0["stop_epoch"] = Self.now }
        case "/api/level/zero":
            edit(t, "level") { $0["pitch_mm"] = 0; $0["roll_mm"] = 0 }
        case "/api/config/brightness":
            data[config]?["brightness"] = body["value"]
            data["/api/config/dimming"]?["brightness"] = body["value"]
        case "/api/config/dimming", "/api/config/altitude", "/api/logging":
            data[route]?.merge(body) { _, new in new }
        case "/api/config/language":
            data[config]?["lang"] = body["value"]
        case "/api/config/awning_label":
            data[config]?["awning_label"] = body["value"]
        case "/api/config/inside":
            data[config]?["inside_mode"] = body["mode"]
            edit(t, "climate") { $0["inside_mode"] = body["mode"] }
        case "/api/config/modules":
            data[config]?["modules_mask"] = body["mask"]
        case "/api/config/battery":
            data[config]?["battery_capacity_ah"] = body["capacity_ah"]
            data[config]?["battery_reserve_pct"] = body["reserve_pct"]
        case "/api/config/energy":
            data[config]?["energy_price"] = body["price"]
            data[t]?["energy_price"] = body["price"]
        case "/api/config/shelly":
            data[config]?["shelly_host"] = body["host"]
        case "/api/config/victron_prio":
            data[config]?["victron_prio"] = body["prio"]
        case "/api/config/calibration":
            if let tank = body["tank"] as? [String: Any] {
                data[config]?["tank_empty_mm"] = tank["emptyMm"]
                data[config]?["tank_full_mm"] = tank["fullMm"]
                data[config]?["tank_capacity_l"] = tank["capacityL"]
            }
            if let level = body["level"] as? [String: Any] {
                data[config]?["vehicle_width_mm"] = level["widthMm"]
                data[config]?["vehicle_length_mm"] = level["lengthMm"]
            }
        case "/api/gas/source":
            data[config]?["gas_source"] = body["source"]
            edit(t, "gas") { $0["source"] = body["source"] }
        case "/api/gas/reader":
            edit(t, "gas") { $0["reader"] = body["reader"] }
        case "/api/config/ap":
            data[route]?["ssid"] = body["ssid"]
        default:
            break   // Suchen, Koppeln und aehnliches gelten als erledigt.
        }
    }
}
