import SwiftUI
import UIKit

/// Lesezugriff auf die Antwort von /api/telemetry.
struct Telemetry {
    let json: [String: Any]

    subscript(_ group: String, _ key: String) -> Any? {
        (json[group] as? [String: Any])?[key]
    }

    func number(_ group: String, _ key: String) -> Double? {
        (self[group, key] as? NSNumber)?.doubleValue
    }

    /// nil: Modul ausgeschaltet. false: eingeschaltet, aber ohne gueltigen Wert.
    func valid(_ module: String) -> Bool? {
        (json["valid"] as? [String: Any])?[module] as? Bool
    }

    /// Wert nur, wenn das Modul gueltige Daten liefert.
    func value(_ module: String, _ group: String, _ key: String) -> Double? {
        valid(module) == true ? number(group, key) : nil
    }

    /// Solarwerte ohne gueltige Daten heissen laut Schnittstelle "--".
    func solar(_ key: String, _ digits: Int, _ unit: String) -> String {
        guard let v = value("solar", "solar", key), v.isFinite else { return "--" }
        return fmt(v, digits, unit)
    }

    /// Ladephase und die Farbe, die das Display dafuer nutzt (nil: neutral).
    var solarPhase: (name: String, color: Color?) {
        guard valid("solar") == true else { return ("--", nil) }
        guard let id = number("solar", "state_id").map(Int.init) else {
            // Aeltere Firmware nennt nur den Text.
            let text = self["solar", "state"] as? String ?? "--"
            return (text == "Offline" ? "Aus" : text, nil)
        }
        let names = ["Aus", "Bulk", "Absorption", "Float", "Aktiv", "Lagerung", "Ausgleich", "Fehler", "Start"]
        let color: Color?
        switch id {
        case 1, 2, 6: color = .warn
        case 3, 5: color = .green
        case 7: color = .red
        default: color = nil
        }
        return (names.indices.contains(id) ? names[id] : "Aktiv", color)
    }

    var weather: String {
        switch Int(number("climate", "weather_trend") ?? 0) {
        case 1: return "wird schnell schlechter"
        case 2: return "wird schlechter"
        case 3: return "bleibt gleich"
        case 4: return "wird besser"
        default: return "–"
        }
    }

    /// Klartext zur Lage; die Vorzeichen entsprechen der Weboberflaeche (Toleranz 5 mm).
    var advice: String {
        guard let pitch = value("level", "level", "pitch_mm"), let roll = value("level", "level", "roll_mm") else {
            return "Keine Neigungsdaten"
        }
        var lines: [String] = []
        if abs(roll) > 5 { lines.append("\(roll > 0 ? "Links" : "Rechts") \(fmt(abs(roll), 0, "mm")) unterlegen") }
        if abs(pitch) > 5 { lines.append("Stützrad \(fmt(abs(pitch), 0, "mm")) \(pitch > 0 ? "absenken" : "anheben")") }
        return lines.isEmpty ? "Steht gerade" : lines.joined(separator: "\n")
    }
}

func fmt(_ value: Double?, _ digits: Int, _ unit: String) -> String {
    guard let value, value.isFinite else { return "–" }
    let number = value.formatted(.number.precision(.fractionLength(digits))
        .grouping(.never).locale(Locale(identifier: "de_DE")))
    return unit.isEmpty ? number : "\(number) \(unit)"
}

extension Color {
    private static func adaptive(_ light: UInt, _ dark: UInt) -> Color {
        Color(UIColor { traits in
            let hex = traits.userInterfaceStyle == .dark ? dark : light
            return UIColor(red: CGFloat((hex >> 16) & 0xFF) / 255, green: CGFloat((hex >> 8) & 0xFF) / 255,
                           blue: CGFloat(hex & 0xFF) / 255, alpha: 1)
        })
    }

    static let brand = adaptive(0x0E7C74, 0x3FD0C4)
    /// Hintergrund fuer Knoepfe mit weisser Schrift, in beiden Modi dunkel genug.
    static let brandFill = adaptive(0x0E7C74, 0x0E7C74)
    static let warn = adaptive(0x9A5B00, 0xFFB340)
    static let card = Color(.secondarySystemGroupedBackground)
}
