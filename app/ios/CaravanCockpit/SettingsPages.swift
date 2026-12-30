import SwiftUI

/// Die Einstellungen des Displays, nach Themen. Routen und Wertebereiche stehen in
/// docs/HANDY-PROTOKOLL.md, Abschnitt 8.1; dieselben Seiten hat Android in SettingsPages.java.
enum Topic: String, CaseIterable, Identifiable {
    case display = "Anzeige", sensors = "Sensoren", gas = "Gas", water = "Wasser und Waage",
         power = "Batterie und Strom", links = "Verbindungen", system = "System"
    var id: String { rawValue }

    var paths: [String] {
        switch self {
        case .display: return ["/api/config", "/api/config/dimming"]
        case .sensors: return ["/api/config", "/api/config/altitude"]
        case .gas: return ["/api/config", "/api/telemetry"]
        case .water, .power: return ["/api/config"]
        case .links: return ["/api/config", "/api/network", "/api/device/scan", "/api/config/ap"]
        case .system: return ["/api/system", "/api/status", "/api/logging"]
        }
    }
}

typealias Answer = [String: Any]

extension Dictionary where Key == String, Value == Any {
    func num(_ key: String) -> Double? { (self[key] as? NSNumber)?.doubleValue }
    func int(_ key: String, _ fallback: Int = 0) -> Int { (self[key] as? NSNumber)?.intValue ?? fallback }
    func flag(_ key: String) -> Bool { (self[key] as? NSNumber)?.boolValue ?? false }
    func text(_ key: String) -> String { self[key] as? String ?? "" }
    func object(_ key: String) -> Answer { self[key] as? Answer ?? [:] }
    func list(_ key: String) -> [Answer] { self[key] as? [Answer] ?? [] }
}

/// Zahl ohne unnoetige Nachkommastellen, mit deutschem Komma.
private func plain(_ value: Double?) -> String {
    guard let value else { return "" }
    return value == value.rounded() ? String(Int(value)) : fmt(value, 2, "")
}

private struct Question: Identifiable {
    let id = UUID()
    let title: String
    let text: String
    let button: String
    let action: () -> Void
}

struct TopicView: View {
    @ObservedObject var model: CockpitModel
    let topic: Topic

    @State private var data: [String: Answer] = [:]
    @State private var fields: [String: String] = [:]
    @State private var loaded = false
    @State private var problem: String?
    @State private var note: String?
    @State private var question: Question?
    @State private var found: [String: [Answer]] = [:]
    @State private var searching: String?
    @State private var brightness = 80.0
    @State private var bottle = 11
    @State private var usage = 2
    @State private var opSeen: Int?
    @State private var backup: URL?
    @State private var wifiTarget: String?
    @State private var wifiPassword = ""

    var body: some View {
        Form {
            if !model.loggedIn {
                Section {
                    Button("Anmelden") { model.withLogin {} }
                } footer: {
                    Text("Dafür brauchst du das Einstellungs-Passwort. Mit Bluetooth-Kopplung entfällt es.")
                }
            } else if let problem {
                Section {
                    Text(problem)
                    Button("Erneut versuchen") { Task { await load() } }
                }
            } else if !loaded {
                Section { ProgressView("Lade …") }
            } else {
                if let note { Section { Text(note).foregroundStyle(.secondary) } }
                content
            }
        }
        .navigationTitle(topic.rawValue)
        .navigationBarTitleDisplayMode(.inline)
        .task(id: "\(model.loggedIn) \(model.status == nil)") { await load() }
        .alert(question?.title ?? "", isPresented: Binding(get: { question != nil }, set: { if !$0 { question = nil } }),
               presenting: question) { asked in
            Button(asked.button) { asked.action() }
            Button("Abbrechen", role: .cancel) {}
        } message: { Text($0.text) }
        .alert(wifiTarget ?? "", isPresented: Binding(get: { wifiTarget != nil }, set: { if !$0 { wifiTarget = nil } })) {
            SecureField("Passwort", text: $wifiPassword)
            Button("Verbinden") { connectHome(wifiTarget ?? "", wifiPassword) }
            Button("Abbrechen", role: .cancel) {}
        } message: {
            Text("Das Display verbindet sich mit diesem WLAN.")
        }
    }

    @ViewBuilder private var content: some View {
        switch topic {
        case .display: displayPage
        case .sensors: sensorPage
        case .gas: gasPage
        case .water: waterPage
        case .power: powerPage
        case .links: linkPage
        case .system: systemPage
        }
    }

    // MARK: Laden und Speichern

    private func answer(_ path: String) -> Answer { data[path] ?? [:] }
    private var config: Answer { answer("/api/config") }

    private func load() async {
        guard model.loggedIn else { return }
        guard model.status == nil else { problem = "Keine Verbindung zum Display."; return }
        problem = nil
        do {
            var next: [String: Answer] = [:]
            for path in topic.paths { next[path] = try await model.request(path) }
            data = next
            fill()
            loaded = true
        } catch is CancellationError {
        } catch {
            problem = error.localizedDescription
        }
    }

    /// Uebernimmt die geladenen Werte in die Eingabefelder.
    private func fill() {
        let c = config
        switch topic {
        case .display:
            brightness = answer("/api/config/dimming").num("brightness") ?? c.num("brightness") ?? 80
        case .sensors:
            fields["meters"] = plain(answer("/api/config/altitude").num("meters"))
        case .water:
            fields["empty"] = plain(c.num("tank_empty_mm")?.rounded())
            fields["full"] = plain(c.num("tank_full_mm")?.rounded())
            fields["capacity"] = plain(c.num("tank_capacity_l")?.rounded())
            fields["width"] = plain(c.num("vehicle_width_mm")?.rounded())
            fields["length"] = plain(c.num("vehicle_length_mm")?.rounded())
        case .power:
            fields["ah"] = plain(c.num("battery_capacity_ah")?.rounded())
            fields["reserve"] = String(c.int("battery_reserve_pct", 20))
            fields["price"] = plain(c.num("energy_price"))
            fields["shelly"] = c.text("shelly_host")
        case .links:
            fields["ssid"] = answer("/api/config/ap").text("ssid")
            fields["pass"] = ""
            fields["key"] = ""
        case .gas:
            let gas = answer("/api/telemetry").object("gas")
            let mopeka = gas.object("mopeka")
            fields["fill"] = (mopeka.num("fill_kg") ?? 0) > 0 ? plain(mopeka.num("fill_kg")) : ""
            fields["low"] = plain(mopeka.num("empty_mm")?.rounded())
            fields["high"] = plain(mopeka.num("full_mm")?.rounded())
            let senso = gas.object("senso4s")
            fields["sensoEmpty"] = plain(senso.num("empty_kg"))
            fields["sensoCapacity"] = plain(senso.num("capacity_kg"))
            usage = max(1, senso.int("usage", 2))
        case .system:
            break
        }
    }

    /// Schickt eine Aenderung; danach wird die Seite neu geladen, damit sie den Stand am Display zeigt.
    private func send(_ path: String, _ body: Answer? = nil, method: String = "PUT", done: String? = "Gespeichert",
                      reload: Bool = true) {
        note = nil
        Task {
            do {
                _ = try await model.request(path, method: method, body: body)
                if reload { await load() }
                note = done
            } catch {
                model.notice = .init(title: "Hat nicht geklappt", text: error.localizedDescription)
                await load()
            }
        }
    }

    private func ask(_ title: String, _ text: String, _ button: String, _ action: @escaping () -> Void) {
        question = Question(title: title, text: text, button: button, action: action)
    }

    /// Zahl aus einem Feld; Komma ist erlaubt. nil mit Meldung, wenn ausserhalb.
    private func number(_ key: String, _ label: String, _ range: ClosedRange<Double>) -> Double? {
        let text = (fields[key] ?? "").trimmingCharacters(in: .whitespaces).replacingOccurrences(of: ",", with: ".")
        if let value = Double(text), range.contains(value) { return value }
        model.notice = .init(title: label, text: "Erlaubt sind \(plain(range.lowerBound)) bis \(plain(range.upperBound)).")
        return nil
    }

    private func field(_ label: String, _ key: String, keyboard: UIKeyboardType = .numbersAndPunctuation,
                       secret: Bool = false) -> some View {
        let binding = Binding(get: { fields[key] ?? "" }, set: { fields[key] = $0 })
        return VStack(alignment: .leading, spacing: 2) {
            Text(label).font(.footnote).foregroundStyle(.secondary)
            Group {
                if secret {
                    SecureField(label, text: binding)
                } else {
                    TextField(label, text: binding).keyboardType(keyboard)
                }
            }
            .textInputAutocapitalization(.never)
            .autocorrectionDisabled()
        }
    }

    private func toggle(_ name: String, _ on: Bool, _ change: @escaping (Bool) -> Void) -> some View {
        Toggle(name, isOn: Binding(get: { on }, set: change))
    }

    private func choice(_ name: String, _ options: [String], _ current: Int, _ change: @escaping (Int) -> Void) -> some View {
        Picker(name, selection: Binding(get: { current }, set: change)) {
            ForEach(options.indices, id: \.self) { Text(options[$0]).tag($0) }
        }
    }

    // MARK: Anzeige

    private static let places = ["Norddeutschland", "Mitteldeutschland", "Süddeutschland", "Österreich", "Schweiz",
        "Niederlande / Belgien", "Dänemark", "Südschweden", "Südnorwegen", "Nordfrankreich", "Südfrankreich",
        "Nordspanien", "Südspanien", "Norditalien", "Süditalien", "Kroatien", "Slowenien", "Tschechien", "Polen", "Ungarn"]

    @ViewBuilder private var displayPage: some View {
        let dim = answer("/api/config/dimming")
        let times = (0..<48).map { String(format: "%02d:%02d Uhr", $0 / 2, $0 % 2 * 30) }
        Section("Helligkeit") {
            LabeledContent("Tag", value: "\(Int(brightness)) %")
            Slider(value: $brightness, in: 6...100, step: 1) { editing in
                if !editing { send("/api/config/brightness", ["value": Int(brightness)], done: nil, reload: false) }
            }
            .accessibilityLabel("Helligkeit")
        }
        Section("Automatisch abdunkeln") {
            toggle("Nachts abdunkeln", dim.flag("auto")) { send("/api/config/dimming", ["auto": $0]) }
            if dim.flag("auto") {
                choice("Helligkeit nachts", ["10 %", "20 %", "30 %", "40 %", "50 %", "60 %"],
                       dim.int("night_pct", 20) / 10 - 1) { send("/api/config/dimming", ["night_pct": ($0 + 1) * 10]) }
                toggle("Nach Sonnenstand", dim.flag("sun")) { send("/api/config/dimming", ["sun": $0]) }
                if dim.flag("sun") {
                    choice("Gegend", Self.places, dim.int("place", 1)) { send("/api/config/dimming", ["place": $0]) }
                    choice("Versatz zur Dämmerung", ["0 min", "15 min", "30 min", "45 min", "60 min"],
                           dim.int("offset_min") / 15) { send("/api/config/dimming", ["offset_min": $0 * 15]) }
                } else {
                    choice("Beginn", times, dim.int("start_min") / 30) { send("/api/config/dimming", ["start_min": $0 * 30]) }
                    choice("Ende", times, dim.int("end_min") / 30) { send("/api/config/dimming", ["end_min": $0 * 30]) }
                }
            }
        }
        Section {
            choice("Sprache am Display", ["Deutsch", "English", "Nederlands"], config.int("lang")) { value in
                restart { send("/api/config/language", ["value": value], done: "Das Display startet neu", reload: false) }
            }
            choice("Zweiter Fühler heißt", ["Innen 2", "Vorzelt"], config.int("awning_label")) { value in
                restart {
                    model.setAwning(value)
                    send("/api/config/awning_label", ["value": value], done: "Das Display startet neu", reload: false)
                }
            }
        } header: {
            Text("Sprache und Namen")
        } footer: {
            Text("Beides startet das Display neu.")
        }
    }

    private func restart(_ action: @escaping () -> Void) {
        ask("Display neu starten", "Das Display übernimmt die Änderung und startet neu. Die App verbindet sich "
            + "danach von selbst wieder.", "Ändern und neu starten", action)
    }

    // MARK: Sensoren

    @ViewBuilder private var sensorPage: some View {
        let mode = config.int("inside_mode")
        Section {
            choice("Quelle für Innen 1", ["Nur Sensor-Box", "Mittelwert beider", "Nur Display-Fühler"], mode) {
                send("/api/config/inside", ["mode": $0])
            }
        } header: {
            Text("Innen 1 mit dem Fühler am Display")
        } footer: {
            Text(probeState(mode))
        }
        Section("Module") {
            let names = ["Innen 1", "Außentemperatur", model.awningName, "Frischwassertank", "Wasserwaage",
                         "JBD-BMS", "Victron", "Landstrom", "Gaswaage"]
            let mask = config.int("modules_mask", 511)
            ForEach(names.indices, id: \.self) { index in
                toggle(names[index], mask & (1 << index) != 0) { on in
                    let next = on ? mask | (1 << index) : mask & ~(1 << index)
                    data["/api/config"]?["modules_mask"] = NSNumber(value: next)
                    send("/api/config/modules", ["mask": next], done: nil, reload: false)
                }
            }
        }
        Section {
            field("Meter", "meters")
            Button("Höhe speichern") {
                if (fields["meters"] ?? "").trimmingCharacters(in: .whitespaces).isEmpty {
                    send("/api/config/altitude", ["meters": NSNull()], done: "Höhe gelöscht")
                } else if let value = number("meters", "Höhe", -400...5000) {
                    send("/api/config/altitude", ["meters": Int(value.rounded())])
                }
            }
        } header: {
            Text("Höhe über dem Meer")
        } footer: {
            Text("Damit rechnet das Display den Luftdruck auf Meereshöhe um. Leer löscht die Höhe.")
        }
        Section {
            toggle("Demo-Daten", config.flag("demo")) { send("/api/config/demo", ["enabled": $0]) }
        } header: {
            Text("Test")
        } footer: {
            Text("Testwerte statt Messwerten; das BMS bleibt echt.")
        }
    }

    private func probeState(_ mode: Int) -> String {
        if mode == 0 { return "Der Fühler am Display wird nicht gelesen." }
        guard let climate = model.telemetry?.json.object("climate"), !climate.isEmpty else {
            return "Warte auf das Display …"
        }
        guard climate.flag("display_ok") else {
            return "Kein Fühler am Display gefunden: Kabel, Anschluss und Adresse 0x76 oder 0x77 prüfen."
        }
        return (climate.int("display_type") == 2 ? "BME280" : "BMP280 ohne Luftfeuchte") + " · "
            + fmt(climate.num("inside_display"), 1, "°C")
    }

    // MARK: Gas

    private var liveGas: Answer { model.telemetry?.json.object("gas") ?? [:] }

    @ViewBuilder private var gasPage: some View {
        let gas = answer("/api/telemetry").object("gas")
        let sources = ["off", "hx711", "mopeka", "senso4s"]
        let source = gas["source"] as? String ?? config["gas_source"] as? String ?? "off"
        let live = liveGas
        Section("Messung") {
            choice("Quelle", ["Aus", "Waage", "Mopeka (Funk)", "Senso4s (Funk)"], sources.firstIndex(of: source) ?? 0) {
                send("/api/gas/source", ["source": sources[$0]])
            }
            if source == "mopeka" || source == "senso4s" {
                choice("Gelesen von", ["Sensor-Box", "Display"], gas.text("reader") == "display" ? 1 : 0) {
                    send("/api/gas/reader", ["reader": $0 == 1 ? "display" : "sensorbox"])
                }
            }
            LabeledContent("Aktuell", value: source == "off" ? "aus" : live.flag("kg_known")
                ? "\(fmt(live.num("kg"), 1, "kg")) · \(fmt(live.num("percent"), 0, "%"))" : "kein Messwert")
        }
        if source == "hx711" { scaleSection }
        if source == "mopeka" { mopekaSections(gas.object("mopeka")) }
        if source == "senso4s" { sensoSections(gas.object("senso4s")) }
    }

    private var scaleSection: some View {
        Section("Waage") {
            Button("Waage leeren (Tara)") {
                ask("Tara setzen", "Die Flasche muss von der Waage genommen sein.", "Tara setzen") {
                    send("/api/gas/tare", method: "POST", done: "Tara gesetzt")
                }
            }
            field("Leergewicht der Flasche (kg)", "tare")
            Picker("Flaschengröße", selection: $bottle) {
                Text("11 kg").tag(11)
                Text("5 kg").tag(5)
            }
            Button("Gasflasche speichern") {
                if let kg = number("tare", "Leergewicht", 0.1...60) {
                    send("/api/gas/bottle", ["tare_kg": kg, "capacity_kg": bottle])
                }
            }
        }
    }

    @ViewBuilder private func mopekaSections(_ saved: Answer) -> some View {
        let x = liveGas.object("mopeka")
        let seen = x.flag("seen")
        Section("Mopeka") {
            LabeledContent("Füllhöhe", value: x.flag("valid") ? fmt(x.num("height_mm"), 0, "mm")
                : !x.flag("paired") ? "kein Sensor gewählt" : seen ? "keine gültige Messung" : "noch kein Paket")
            LabeledContent("Temperatur", value: seen ? "\(x.int("temp_c")) °C" : "–")
            LabeledContent("Sensorbatterie", value: seen ? fmt(x.num("battery_v"), 2, "V") : "–")
            LabeledContent("Qualität", value: seen ? "\(x.int("quality")) von 3" : "–")
        }
        Section("Flasche einstellen") {
            field("Füllgewicht (kg)", "fill")
            field("Höhe leer (mm)", "low")
            field("Höhe voll (mm)", "high")
            ForEach([5, 11], id: \.self) { kg in
                Button("Werte für \(kg)-kg-Flasche eintragen") {
                    fields["fill"] = String(kg)
                    if let profile = saved.list("profiles").first(where: { $0.int("kg") == kg }) {
                        fields["low"] = plain(profile.num("empty_mm")?.rounded())
                        fields["high"] = plain(profile.num("full_mm")?.rounded())
                        note = profile.flag("learned") ? "Gemerkte Werte, mit Speichern übernehmen."
                            : "Grobe Startwerte, mit Leer und Voll nachstellen."
                    }
                }
            }
            Button("Jetzt als LEER merken") { mark("empty", "Als leer merken") }
            Button("Jetzt als VOLL merken") { mark("full", "Als voll merken") }
            Button("Speichern") {
                guard let fill = number("fill", "Füllgewicht", 0.5...60),
                      let low = number("low", "Höhe leer", 0...2000),
                      let high = number("high", "Höhe voll", 0...2000) else { return }
                if !(low == 0 && high == 0) && high <= low + 1 {
                    model.notice = .init(title: "Höhe voll", text: "Voll muss höher als leer liegen.")
                    return
                }
                send("/api/gas/mopeka", ["fill_kg": fill, "empty_mm": low, "full_mm": high])
            }
        }
    }

    private func mark(_ point: String, _ title: String) {
        ask(title, "Die aktuelle Füllhöhe wird übernommen.", "Merken") {
            send("/api/gas/mark", ["point": point], method: "POST", done: "Höhe gespeichert")
        }
    }

    private static let results = ["", "Fertig", "Sensor nicht gehört: näher heran oder warten",
        "Kein freier Funkplatz: gleich noch einmal", "Verbindung fehlgeschlagen: ist die Hersteller-App noch verbunden?",
        "Sensor antwortet nicht wie ein Senso4s", "Sensor hat die Änderung abgelehnt", "Keine Antwort vom Nullabgleich",
        "Nullabgleich nicht erfolgreich (Flasche noch auf der Waage?)", "Fehlgeschlagen"]

    @ViewBuilder private func sensoSections(_ saved: Answer) -> some View {
        let x = liveGas.object("senso4s")
        let heard = x.flag("seen")
        let state = ["ok": "in Ordnung", "not_ready": "Nullabgleich fehlt", "battery_empty": "Batterie leer",
                     "setup_error": "Einrichtungsfehler", "startup": "startet"]
        let warnings = [(1, "Temperatur"), (2, "Neigung"), (4, "Bewegung")]
            .filter { x.int("warn") & $0.0 != 0 }.map(\.1)
        let op = x.object("op")
        Section("Senso4s") {
            LabeledContent("Füllstand", value: x.flag("valid") ? fmt(liveGas.num("percent"), 0, "%")
                : !x.flag("paired") ? "kein Sensor gewählt" : heard ? "keine gültige Messung" : "noch nicht abgefragt")
            LabeledContent("Sensorbatterie", value: heard && x.int("battery_pct", -1) >= 0 ? "\(x.int("battery_pct")) %" : "–")
            LabeledContent("Zustand", value: heard ? state[x.text("status")] ?? "unbekannt" : "–")
            LabeledContent("Warnung", value: !heard ? "–" : warnings.isEmpty ? "keine" : warnings.joined(separator: ", "))
        }
        .onChange(of: op.int("seq", -1)) { old, new in
            if old >= 0, new != old, !op.flag("busy"), Self.results.indices.contains(op.int("code")) {
                note = Self.results[op.int("code")]
            }
        }
        Section("Flasche einstellen") {
            field("Leergewicht der Flasche (kg)", "sensoEmpty")
            field("Gasmenge (kg)", "sensoCapacity")
            Picker("Nutzung", selection: $usage) {
                Text("BBQ").tag(1)
                Text("Camping").tag(2)
                // Caravanning kann nur der Senso4s Plus.
                if !heard || x.flag("plus") { Text("Caravanning").tag(3) }
                Text("Heizung").tag(4)
                Text("Haushalt").tag(5)
            }
            Button("Vom Sensor lesen") { senso(["action": "read"]) }
            Button("Auf Sensor schreiben") {
                guard let empty = number("sensoEmpty", "Leergewicht", 3...45),
                      let capacity = number("sensoCapacity", "Gasmenge", 0.5...30) else { return }
                senso(["action": "write", "empty_kg": empty, "capacity_kg": capacity, "usage": usage])
            }
            Button("Nullabgleich") {
                ask("Nullabgleich", "Ist die Flasche von der Waage genommen?", "Abgleichen") { senso(["action": "zero"]) }
            }
        }
    }

    private func senso(_ body: Answer) {
        send("/api/gas/senso4s", body, done: "Wird an den Sensor gesendet …", reload: false)
    }

    // MARK: Wasser und Waage

    @ViewBuilder private var waterPage: some View {
        let distance = model.telemetry?.number("water", "distance_mm") ?? 0
        Section("Frischwassertank") {
            LabeledContent("Gemessener Abstand", value: distance > 0 ? fmt(distance, 0, "mm") : "–")
            field("Abstand bei leerem Tank (mm)", "empty")
            Button("Aktuellen Abstand als leer eintragen") { take("empty", distance) }
            field("Abstand bei vollem Tank (mm)", "full")
            Button("Aktuellen Abstand als voll eintragen") { take("full", distance) }
            field("Tankvolumen (Liter)", "capacity")
            Button("Tank speichern") {
                guard let empty = number("empty", "Leer", 1...5000), let full = number("full", "Voll", 1...5000),
                      let liters = number("capacity", "Tankvolumen", 5...1000) else { return }
                send("/api/config/calibration", ["tank": ["emptyMm": empty, "fullMm": full, "capacityL": liters]])
            }
        }
        Section("Fahrzeugmaße für die Wasserwaage") {
            field("Spurweite (mm)", "width")
            field("Achse bis Stützrad (mm)", "length")
            Button("Maße speichern") {
                guard let width = number("width", "Spurweite", 1000...4000),
                      let length = number("length", "Achse bis Stützrad", 1000...20000) else { return }
                send("/api/config/calibration", ["level": ["widthMm": width, "lengthMm": length]])
            }
            Button("Aktuelle Position als Nullpunkt") {
                ask("Nullpunkt setzen", "Die aktuelle Lage des Wagens wird als waagerecht gespeichert.", "Speichern") {
                    send("/api/level/zero", method: "POST", done: "Nullpunkt gespeichert")
                }
            }
        }
    }

    private func take(_ key: String, _ distance: Double) {
        if distance > 0 {
            fields[key] = String(Int(distance.rounded()))
        } else {
            note = "Kein Abstand gemessen."
        }
    }

    // MARK: Batterie und Strom

    @ViewBuilder private var powerPage: some View {
        let shore = model.telemetry?.json.object("shore") ?? [:]
        Section("Batterie") {
            field("Nennkapazität (Ah), falls das BMS keine liefert", "ah")
            field("Reserve (%), bei der die Restlaufzeit endet", "reserve")
            Button("Speichern") {
                guard let ah = number("ah", "Nennkapazität", 1...2000),
                      let reserve = number("reserve", "Reserve", 0...80) else { return }
                send("/api/config/battery", ["capacity_ah": ah, "reserve_pct": Int(reserve)])
            }
        }
        Section("Strompreis") {
            field("Euro je kWh", "price")
            Button("Preis speichern") {
                if let price = number("price", "Strompreis", 0...10) { send("/api/config/energy", ["price": price]) }
            }
        }
        Section("Landstrom (Shelly)") {
            LabeledContent("Status", value: shore.flag("online") ? fmt(shore.num("power"), 0, "W")
                : shore.flag("configured") ? "nicht erreichbar" : "kein Gerät")
            field("Adresse des Shelly", "shelly", keyboard: .URL)
            Button(searching == "shelly" ? "Suche …" : "Automatisch suchen") { detectShelly() }
                .disabled(searching != nil)
            Button("Adresse speichern") {
                send("/api/config/shelly", ["host": (fields["shelly"] ?? "").trimmingCharacters(in: .whitespaces)])
            }
        }
    }

    /// Fragt nach, bis die Suche am Display fertig ist.
    private func search(_ tag: String, path: String, body: Answer?, done: @escaping (Answer) -> Void) {
        searching = tag
        note = nil
        Task {
            defer { searching = nil }
            do {
                var answer: Answer = [:]
                if path == "/api/wifi/scan" {
                    answer = try await model.request(path)
                    if !answer.flag("scanning") { return done(answer) }
                } else {
                    _ = try await model.request(path, method: "POST", body: body)
                }
                for _ in 0..<15 {
                    try await Task.sleep(for: .milliseconds(1400))
                    answer = try await model.request(path)
                    if !answer.flag("scanning") { break }
                }
                done(answer)
            } catch is CancellationError {
            } catch {
                note = error.localizedDescription
            }
        }
    }

    private func detectShelly() {
        search("shelly", path: "/api/shelly/detect", body: nil) { answer in
            if answer.flag("found") {
                fields["shelly"] = answer.text("host")
                note = "Gefunden: \(answer.text("host"))"
            } else {
                note = "Kein Shelly gefunden."
            }
        }
    }

    // MARK: Verbindungen

    private static let roles: [(role: Int, name: String, selected: String)] = [
        (0, "Batterie (BMS)", "selected_bms"), (1, "Victron Solar", "selected_victron"),
        (3, "Mopeka", "selected_mopeka"), (4, "Senso4s", "selected_senso4s")]

    @ViewBuilder private var linkPage: some View {
        let network = answer("/api/network")
        let devices = answer("/api/device/scan")
        Section("Sensor-Box") {
            LabeledContent("Gewählt", value: config.text("sensor_mac").isEmpty ? "keine" : config.text("sensor_mac"))
            Button(searching == "box" ? "Suche …" : "Sensor-Box suchen") {
                search("box", path: "/api/ble/scan", body: nil) { answer in
                    found["box"] = answer.list("devices")
                    if answer.list("devices").isEmpty { note = "Keine Sensor-Box gefunden." }
                }
            }
            .disabled(searching != nil)
            results("box") { device in
                send("/api/ble/select", ["mac": device.text("mac")], done: "Gekoppelt")
            }
        }
        ForEach(Self.roles, id: \.role) { role in
            let selected = devices.text(role.selected)
            Section(role.name) {
                LabeledContent("Gewählt", value: selected.isEmpty ? "keiner" : selected)
                Button(searching == role.name ? "Suche …" : "Suchen") {
                    search(role.name, path: "/api/device/scan", body: ["role": role.role]) { answer in
                        let list = answer.list("devices").filter { $0.int("role") == role.role }
                        found[role.name] = list
                        if list.isEmpty { note = "\(role.name): nichts gefunden." }
                    }
                }
                .disabled(searching != nil)
                results(role.name) { device in
                    send("/api/device/select", ["role": role.role, "mac": device.text("mac")], done: "Gekoppelt")
                }
                if !selected.isEmpty {
                    Button("Zuordnung entfernen", role: .destructive) {
                        ask("Zuordnung entfernen", "\(role.name) wird nicht mehr abgefragt.", "Entfernen") {
                            send("/api/device/clear", ["role": role.role], done: "Entfernt")
                        }
                    }
                }
            }
        }
        Section("Victron") {
            choice("Datenquelle", ["Auto", "VE.Direct", "Bluetooth"], config.int("victron_prio")) {
                send("/api/config/victron_prio", ["prio": $0])
            }
            field("Schlüssel (32 Zeichen)", "key", secret: true)
            Button("Schlüssel speichern") {
                let key = (fields["key"] ?? "").trimmingCharacters(in: .whitespaces)
                if key.count == 32 && key.allSatisfy(\.isHexDigit) {
                    send("/api/victron", ["key": key], done: "Schlüssel gespeichert")
                } else {
                    model.notice = .init(title: "Schlüssel", text: "32 Zeichen, nur 0-9 und a-f.")
                }
            }
        }
        Section("Heim-WLAN des Displays") {
            LabeledContent("Status", value: network.flag("sta_connected") ? network.text("sta_ssid") : "nicht verbunden")
            Button(searching == "wifi" ? "Suche …" : "WLAN suchen") {
                search("wifi", path: "/api/wifi/scan", body: nil) { answer in
                    found["wifi"] = answer.list("networks")
                    if answer.list("networks").isEmpty { note = "Keine Netze gefunden." }
                }
            }
            .disabled(searching != nil)
            ForEach(Array((found["wifi"] ?? []).enumerated()), id: \.offset) { _, net in
                Button {
                    if net.flag("open") {
                        connectHome(net.text("ssid"), "")
                    } else {
                        wifiPassword = ""
                        wifiTarget = net.text("ssid")
                    }
                } label: {
                    LabeledContent(net.text("ssid"), value: "\(net.int("rssi")) dBm" + (net.flag("open") ? " · offen" : ""))
                }
            }
            if network.flag("sta_connected") {
                Button("Heim-WLAN trennen", role: .destructive) {
                    ask("Heim-WLAN entfernen", "Das eigene WLAN des Displays bleibt aktiv.", "Entfernen") {
                        send("/api/wifi/disconnect", [:], done: "Entfernt")
                    }
                }
            }
        }
        Section {
            field("Name", "ssid", keyboard: .default)
            field("Neues Passwort (leer lässt es unverändert)", "pass", secret: true)
            Button("WLAN ändern") { changeAccessPoint() }
        } header: {
            Text("Eigenes WLAN des Displays")
        } footer: {
            Text("Danach musst du in der App das Caravan-WLAN neu wählen. Bluetooth bleibt verbunden.")
        }
    }

    private func results(_ tag: String, pick: @escaping (Answer) -> Void) -> some View {
        ForEach(Array((found[tag] ?? []).enumerated()), id: \.offset) { _, device in
            Button {
                found[tag] = nil
                pick(device)
            } label: {
                LabeledContent(device.text("name").isEmpty ? "(ohne Name)" : device.text("name"),
                               value: device.text("mac"))
            }
        }
    }

    private func connectHome(_ ssid: String, _ password: String) {
        found["wifi"] = nil
        send("/api/wifi/connect", ["ssid": ssid, "password": password], done: "Display verbindet sich …", reload: false)
        Task {
            try? await Task.sleep(for: .seconds(5))
            await load()
        }
    }

    private func changeAccessPoint() {
        let name = (fields["ssid"] ?? "").trimmingCharacters(in: .whitespaces)
        let secret = fields["pass"] ?? ""
        if name.isEmpty || name.count > 32 {
            model.notice = .init(title: "Name", text: "1 bis 32 Zeichen.")
        } else if !secret.isEmpty && !(8...63).contains(secret.count) {
            model.notice = .init(title: "Passwort", text: "8 bis 63 Zeichen.")
        } else {
            let body: Answer = secret.isEmpty ? ["ssid": name] : ["ssid": name, "password": secret]
            ask("WLAN des Displays ändern", "Alle Geräte im WLAN werden kurz getrennt.", "Ändern") {
                send("/api/config/ap", body)
            }
        }
    }

    // MARK: System

    @ViewBuilder private var systemPage: some View {
        let system = answer("/api/system")
        Section("Display") {
            LabeledContent("Firmware Display", value: system.text("firmware"))
            LabeledContent("Firmware Sensor-Box", value: system.text("sensor_firmware").isEmpty ? "–" : system.text("sensor_firmware"))
            LabeledContent("Läuft seit", value: "\(system.int("uptime_ms") / 60000) min")
            LabeledContent("Freier Speicher", value: "\(system.int("heap_free") / 1024) KB")
        }
        Section("Modulstatus") {
            ForEach(Array(answer("/api/status").list("modules").enumerated()), id: \.offset) { _, module in
                let enabled = module["enabled"] == nil || module.flag("enabled")
                let state = module.text("state")
                let message = module.text("message")
                VStack(alignment: .leading, spacing: 2) {
                    // Die Firmware nennt den zweiten Fuehler hier immer "Vorzelt".
                    LabeledContent(module.text("name") == "Vorzelttemperatur" ? model.awningName : module.text("name"), value: enabled ? state : "deaktiviert")
                    if enabled && message != state && message != "OK" {
                        Text(message).font(.footnote).foregroundStyle(.secondary)
                    }
                }
            }
        }
        Section {
            Button("Uhrzeit vom Handy übernehmen") {
                send("/api/time", ["epoch": Int(Date().timeIntervalSince1970)], done: "Uhr gestellt", reload: false)
            }
            toggle("Messwerte auf SD-Karte protokollieren", answer("/api/logging").flag("enabled")) {
                send("/api/logging", ["enabled": $0])
            }
            if let backup {
                ShareLink(item: backup) { Label("Sicherung sichern", systemImage: "square.and.arrow.down") }
            } else {
                Button("Sicherung der Einstellungen erstellen") { makeBackup() }
            }
        } header: {
            Text("Werkzeuge")
        } footer: {
            Text("Das Passwort der Weboberfläche setzt du nur am Display.")
        }
    }

    private func makeBackup() {
        Task {
            do {
                let answer = try await model.request("/api/backup")
                let file = FileManager.default.temporaryDirectory.appendingPathComponent("caravan-einstellungen.json")
                try JSONSerialization.data(withJSONObject: answer, options: [.prettyPrinted, .sortedKeys]).write(to: file)
                backup = file
            } catch {
                note = error.localizedDescription
            }
        }
    }
}
