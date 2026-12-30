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
    }

    private static var now: Int { Int(Date().timeIntervalSince1970) }

    /// nil: diese Adresse gibt es nicht.
    func answer(_ method: String, _ path: String, _ body: [String: Any]) -> [String: Any]? {
        let route = String(path.prefix { $0 != "?" })
        if method != "GET" {
            change(route, body)
            return ["ok": true]
        }
        if route == "/api/status" { return status }
        return data[route]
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
        switch route {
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
