import SwiftUI

/// Die Einstellungen des Displays, nach Themen. Routen und Wertebereiche stehen in
/// docs/HANDY-PROTOKOLL.md, Abschnitt 8.1; dieselben Seiten hat Android in SettingsPages.java.
enum Topic: String, CaseIterable, Identifiable {
    case display = "Anzeige", sensors = "Sensoren", gas = "Gas", water = "Wasser und Waage",
         power = "Batterie und Strom", links = "Verbindungen", system = "System", warnings = "Warnungen"
    var id: String { rawValue }

    var paths: [String] {
        switch self {
        case .display: return ["/api/config", "/api/config/dimming"]
        case .sensors: return ["/api/config", "/api/config/altitude"]
        case .gas: return ["/api/config", "/api/telemetry"]
        case .water, .power: return ["/api/config"]
        case .warnings: return ["/api/config/warnings"]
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
                    Button(tr("Anmelden")) { model.withLogin {} }
                } footer: {
                    Text(tr("Dafür brauchst du das Einstellungs-Passwort. Mit Bluetooth-Kopplung entfällt es."))
                }
            } else if let problem {
                Section {
                    Text(problem)
                    Button(tr("Erneut versuchen")) { Task { await load() } }
                }
            } else if !loaded {
                Section { ProgressView(tr("Lade …")) }
            } else {
                if let note { Section { Text(note).foregroundStyle(.secondary) } }
                content
            }
        }
        .navigationTitle(tr(topic.rawValue))
        .modifier(Watching(model: model, active: topic == .power && model.apiLevel >= 3))
        .navigationBarTitleDisplayMode(.inline)
        .task(id: "\(model.loggedIn) \(model.status == nil)") { await load() }
        .alert(question?.title ?? "", isPresented: Binding(get: { question != nil }, set: { if !$0 { question = nil } }),
               presenting: question) { asked in
            Button(asked.button) { asked.action() }
            Button(tr("Abbrechen"), role: .cancel) {}
        } message: { Text($0.text) }
        .alert(wifiTarget ?? "", isPresented: Binding(get: { wifiTarget != nil }, set: { if !$0 { wifiTarget = nil } })) {
            SecureField(tr("Passwort"), text: $wifiPassword)
            Button(tr("Verbinden")) { connectHome(wifiTarget ?? "", wifiPassword) }
            Button(tr("Abbrechen"), role: .cancel) {}
        } message: {
            Text(tr("Das Display verbindet sich mit diesem WLAN."))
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
        case .warnings: warningsPage
        }
    }

    // MARK: Laden und Speichern

    private func answer(_ path: String) -> Answer { data[path] ?? [:] }
    private var config: Answer { answer("/api/config") }

    private func load() async {
        guard model.loggedIn else { return }
        guard model.status == nil else { problem = tr("Keine Verbindung zum Display."); return }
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
        case .warnings:
            let w = answer("/api/config/warnings")
            for key in ["frost_hint_c", "frost_warn_c", "frost_alarm_c"] { fields[key] = String(w.int(key)) }
        }
    }

    /// Schickt eine Aenderung; danach wird die Seite neu geladen, damit sie den Stand am Display zeigt.
    private func send(_ path: String, _ body: Answer? = nil, method: String = "PUT", done: String? = tr("Gespeichert"),
                      reload: Bool = true) {
        note = nil
        Task {
            do {
                _ = try await model.request(path, method: method, body: body)
                if reload { await load() }
                note = done
            } catch {
                model.notice = .init(title: tr("Hat nicht geklappt"), text: error.localizedDescription)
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
        model.notice = .init(title: label, text: tr("Erlaubt sind {0} bis {1}.", plain(range.lowerBound), plain(range.upperBound)))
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

    private static let places = [tr("Norddeutschland"), tr("Mitteldeutschland"), tr("Süddeutschland"), tr("Österreich"), tr("Schweiz"),
        tr("Niederlande / Belgien"), tr("Dänemark"), tr("Südschweden"), tr("Südnorwegen"), tr("Nordfrankreich"), tr("Südfrankreich"),
        tr("Nordspanien"), tr("Südspanien"), tr("Norditalien"), tr("Süditalien"), tr("Kroatien"), tr("Slowenien"), tr("Tschechien"), tr("Polen"), tr("Ungarn")]

    @ViewBuilder private var displayPage: some View {
        let dim = answer("/api/config/dimming")
        let times = (0..<48).map { tr("{0} Uhr", String(format: "%02d:%02d", $0 / 2, $0 % 2 * 30)) }
        Section(tr("Helligkeit")) {
            LabeledContent(tr("Tag"), value: "\(Int(brightness)) %")
            Slider(value: $brightness, in: 6...100, step: 1) { editing in
                if !editing { send("/api/config/brightness", ["value": Int(brightness)], done: nil, reload: false) }
            }
            .accessibilityLabel(tr("Helligkeit"))
        }
        Section(tr("Automatisch abdunkeln")) {
            toggle(tr("Nachts abdunkeln"), dim.flag("auto")) { send("/api/config/dimming", ["auto": $0]) }
            if dim.flag("auto") {
                choice(tr("Helligkeit nachts"), ["10 %", "20 %", "30 %", "40 %", "50 %", "60 %"],
                       dim.int("night_pct", 20) / 10 - 1) { send("/api/config/dimming", ["night_pct": ($0 + 1) * 10]) }
                toggle(tr("Nach Sonnenstand"), dim.flag("sun")) { send("/api/config/dimming", ["sun": $0]) }
                if dim.flag("sun") {
                    choice(tr("Gegend"), Self.places, dim.int("place", 1)) { send("/api/config/dimming", ["place": $0]) }
                    choice(tr("Versatz zur Dämmerung"), ["0 min", "15 min", "30 min", "45 min", "60 min"],
                           dim.int("offset_min") / 15) { send("/api/config/dimming", ["offset_min": $0 * 15]) }
                } else {
                    choice(tr("Beginn"), times, dim.int("start_min") / 30) { send("/api/config/dimming", ["start_min": $0 * 30]) }
                    choice(tr("Ende"), times, dim.int("end_min") / 30) { send("/api/config/dimming", ["end_min": $0 * 30]) }
                }
            }
        }
        Section {
            choice(tr("Sprache am Display"), ["Deutsch", "English", "Nederlands"], config.int("lang")) { value in
                restart { send("/api/config/language", ["value": value], done: tr("Das Display startet neu"), reload: false) }
            }
            choice(tr("Zweiter Fühler heißt"), [tr("Innen 2"), tr("Vorzelt")], config.int("awning_label")) { value in
                restart {
                    model.setAwning(value)
                    send("/api/config/awning_label", ["value": value], done: tr("Das Display startet neu"), reload: false)
                }
            }
        } header: {
            Text(tr("Sprache und Namen"))
        } footer: {
            Text(tr("Beides startet das Display neu."))
        }
    }

    private func restart(_ action: @escaping () -> Void) {
        ask(tr("Display neu starten"), tr("Das Display übernimmt die Änderung und startet neu. Die App verbindet sich danach von selbst wieder."), tr("Ändern und neu starten"), action)
    }

    // MARK: Warnungen

    @ViewBuilder private var warningsPage: some View {
        let w = answer("/api/config/warnings")
        let fuses = [4, 6, 10, 13, 16]
        Section(tr("Frost")) {
            toggle(tr("Tank liegt außen"), w.flag("tank_outside")) { send("/api/config/warnings", ["tank_outside": $0]) }
            field(tr("Hinweis ab (°C)"), "frost_hint_c")
            field(tr("Warnung ab (°C)"), "frost_warn_c")
            field(tr("Alarm ab (°C)"), "frost_alarm_c")
            Button(tr("Speichern")) {
                guard let hint = number("frost_hint_c", tr("Hinweis ab (°C)"), -10...10),
                      let warn = number("frost_warn_c", tr("Warnung ab (°C)"), -10...10),
                      let alarm = number("frost_alarm_c", tr("Alarm ab (°C)"), -10...10) else { return }
                if alarm > warn {
                    model.notice = .init(title: tr("Alarm ab (°C)"), text: tr("Nicht über der Warnung"))
                    return
                }
                send("/api/config/warnings", ["frost_hint_c": Int(hint), "frost_warn_c": Int(warn),
                                              "frost_alarm_c": Int(alarm)])
            }
        }
        Section {
            // Erst ab Cockpit 2.7.0.
            if w["off_grid"] != nil {
                toggle(tr("Autarkes Stehen"), w.flag("off_grid")) { send("/api/config/warnings", ["off_grid": $0]) }
            }
            choice(tr("Absicherung am Stellplatz"), fuses.map { "\($0) A" },
                   fuses.firstIndex(of: w.int("shore_fuse_a")) ?? 0) { send("/api/config/warnings", ["shore_fuse_a": fuses[$0]]) }
        } header: {
            Text(tr("Landstrom"))
        } footer: {
            if w["off_grid"] != nil { Text(tr("Autarkes Stehen: Keine Meldung, wenn ein Shelly fehlt")) }
        }
    }

    /// Nur, wenn die Sensor-Box CO2 meldet. Befehle gehen an die Box; das Ergebnis kommt später.
    @ViewBuilder private var co2Section: some View {
        if model.hasCo2, let co2 = model.telemetry?.json["co2"] as? Answer, co2.text("state") != "missing" {
            Section {
                choice(tr("Messung"), [tr("Automatisch"), tr("Aus")], co2.text("mode") == "off" ? 1 : 0) {
                    command("/api/config/co2", "PUT", ["mode": $0 == 0 ? "auto" : "off"])
                }
                toggle(tr("Selbstkalibrierung"), co2.flag("asc")) { command("/api/config/co2", "PUT", ["asc": $0]) }
                Button(tr("Jetzt kalibrieren")) {
                    ask(tr("CO2 kalibrieren?"), tr("Der Sensor muss seit mindestens 3 Minuten an frischer Luft messen."),
                        tr("Kalibrieren")) { command("/api/co2/calibrate", "POST", ["ref_ppm": 425]) }
                }
            } header: {
                Text("CO2")
            } footer: {
                Text(tr("CO2 ist nicht CO und ersetzt keinen CO-Melder."))
            }
        }
    }

    private func command(_ path: String, _ method: String, _ body: Answer) {
        let result = { ((model.telemetry?.json["co2"] as? Answer)?.object("result")) ?? [:] }
        let before = result().int("seq", -1)
        Task {
            do {
                _ = try await model.request(path, method: method, body: body)
                note = tr("An die Sensor-Box gesendet")
                for _ in 0..<10 {
                    try await Task.sleep(for: .milliseconds(1400))
                    let now = result()
                    if now.int("seq", -1) == before { continue }
                    let texts = ["ok": tr("Übernommen"), "too_early": tr("Noch zu früh, 3 Minuten warten"),
                                 "no_sensor": tr("Kein CO2-Sensor"), "busy": tr("Sensor ist beschäftigt")]
                    note = texts[now.text("code")] ?? tr("Hat nicht geklappt")
                    return
                }
            } catch {
                model.notice = .init(title: tr("Hat nicht geklappt"), text: error.localizedDescription)
            }
        }
    }

    // MARK: Sensoren

    @ViewBuilder private var sensorPage: some View {
        let mode = config.int("inside_mode")
        Section {
            choice(tr("Quelle für Innen 1"), [tr("Nur Sensor-Box"), tr("Mittelwert beider"), tr("Nur Display-Fühler")], mode) {
                send("/api/config/inside", ["mode": $0])
            }
        } header: {
            Text(tr("Innen 1 mit dem Fühler am Display"))
        } footer: {
            Text(probeState(mode))
        }
        co2Section
        Section(tr("Module")) {
            let names = [tr("Innen 1"), tr("Außentemperatur"), model.awningName, tr("Frischwassertank"), tr("Wasserwaage"),
                         tr("JBD-BMS"), tr("Victron"), tr("Landstrom"), tr("Gaswaage")]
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
            field(tr("Meter"), "meters")
            Button(tr("Höhe speichern")) {
                if (fields["meters"] ?? "").trimmingCharacters(in: .whitespaces).isEmpty {
                    send("/api/config/altitude", ["meters": NSNull()], done: tr("Höhe gelöscht"))
                } else if let value = number("meters", tr("Höhe"), -400...5000) {
                    send("/api/config/altitude", ["meters": Int(value.rounded())])
                }
            }
        } header: {
            Text(tr("Höhe über dem Meer"))
        } footer: {
            Text(tr("Damit rechnet das Display den Luftdruck auf Meereshöhe um. Leer löscht die Höhe."))
        }
        Section {
            toggle(tr("Demo-Daten"), config.flag("demo")) { send("/api/config/demo", ["enabled": $0]) }
        } header: {
            Text(tr("Test"))
        } footer: {
            Text(tr("Testwerte statt Messwerten; das BMS bleibt echt."))
        }
    }

    private func probeState(_ mode: Int) -> String {
        if mode == 0 { return tr("Der Fühler am Display wird nicht gelesen.") }
        guard let climate = model.telemetry?.json.object("climate"), !climate.isEmpty else {
            return tr("Warte auf das Display …")
        }
        guard climate.flag("display_ok") else {
            return tr("Kein Fühler am Display gefunden: Kabel, Anschluss und Adresse 0x76 oder 0x77 prüfen.")
        }
        return (climate.int("display_type") == 2 ? tr("BME280") : tr("BMP280 ohne Luftfeuchte")) + " · "
            + fmt(climate.num("inside_display"), 1, "°C")
    }

    // MARK: Gas

    private var liveGas: Answer { model.telemetry?.json.object("gas") ?? [:] }

    @ViewBuilder private var gasPage: some View {
        let gas = answer("/api/telemetry").object("gas")
        let sources = ["off", "hx711", "mopeka", "senso4s"]
        let source = gas["source"] as? String ?? config["gas_source"] as? String ?? "off"
        let live = liveGas
        Section(tr("Messung")) {
            choice(tr("Quelle"), [tr("Aus"), tr("Waage"), tr("Mopeka (Funk)"), tr("Senso4s (Funk)")], sources.firstIndex(of: source) ?? 0) {
                send("/api/gas/source", ["source": sources[$0]])
            }
            if source == "mopeka" || source == "senso4s" {
                choice(tr("Gelesen von"), [tr("Sensor-Box"), tr("Display")], gas.text("reader") == "display" ? 1 : 0) {
                    send("/api/gas/reader", ["reader": $0 == 1 ? "display" : "sensorbox"])
                }
            }
            LabeledContent(tr("Aktuell"), value: source == "off" ? tr("aus") : live.flag("kg_known")
                ? "\(fmt(live.num("kg"), 1, "kg")) · \(fmt(live.num("percent"), 0, "%"))" : tr("kein Messwert"))
        }
        if source == "hx711" { scaleSection }
        if source == "mopeka" { mopekaSections(gas.object("mopeka")) }
        if source == "senso4s" { sensoSections(gas.object("senso4s")) }
    }

    private var scaleSection: some View {
        Section(tr("Waage")) {
            Button(tr("Waage leeren (Tara)")) {
                ask(tr("Tara setzen"), tr("Die Flasche muss von der Waage genommen sein."), tr("Tara setzen")) {
                    send("/api/gas/tare", method: "POST", done: tr("Tara gesetzt"))
                }
            }
            field(tr("Leergewicht der Flasche (kg)"), "tare")
            Picker(tr("Flaschengröße"), selection: $bottle) {
                Text("11 kg").tag(11)
                Text("5 kg").tag(5)
            }
            Button(tr("Gasflasche speichern")) {
                if let kg = number("tare", tr("Leergewicht"), 0.1...60) {
                    send("/api/gas/bottle", ["tare_kg": kg, "capacity_kg": bottle])
                }
            }
        }
    }

    @ViewBuilder private func mopekaSections(_ saved: Answer) -> some View {
        let x = liveGas.object("mopeka")
        let seen = x.flag("seen")
        Section(tr("Mopeka")) {
            LabeledContent(tr("Füllhöhe"), value: x.flag("valid") ? fmt(x.num("height_mm"), 0, "mm")
                : !x.flag("paired") ? tr("kein Sensor gewählt") : seen ? tr("keine gültige Messung") : tr("noch kein Paket"))
            LabeledContent(tr("Temperatur"), value: seen ? "\(x.int("temp_c")) °C" : "–")
            LabeledContent(tr("Sensorbatterie"), value: seen ? fmt(x.num("battery_v"), 2, "V") : "–")
            LabeledContent(tr("Qualität"), value: seen ? tr("{0} von 3", x.int("quality")) : "–")
        }
        Section(tr("Flasche einstellen")) {
            field(tr("Füllgewicht (kg)"), "fill")
            field(tr("Höhe leer (mm)"), "low")
            field(tr("Höhe voll (mm)"), "high")
            ForEach([5, 11], id: \.self) { kg in
                Button(tr("Werte für {0}-kg-Flasche eintragen", kg)) {
                    fields["fill"] = String(kg)
                    if let profile = saved.list("profiles").first(where: { $0.int("kg") == kg }) {
                        fields["low"] = plain(profile.num("empty_mm")?.rounded())
                        fields["high"] = plain(profile.num("full_mm")?.rounded())
                        note = profile.flag("learned") ? tr("Gemerkte Werte, mit Speichern übernehmen.")
                            : tr("Grobe Startwerte, mit Leer und Voll nachstellen.")
                    }
                }
            }
            Button(tr("Jetzt als LEER merken")) { mark("empty", tr("Als leer merken")) }
            Button(tr("Jetzt als VOLL merken")) { mark("full", tr("Als voll merken")) }
            Button(tr("Speichern")) {
                guard let fill = number("fill", tr("Füllgewicht"), 0.5...60),
                      let low = number("low", tr("Höhe leer"), 0...2000),
                      let high = number("high", tr("Höhe voll"), 0...2000) else { return }
                if !(low == 0 && high == 0) && high <= low + 1 {
                    model.notice = .init(title: tr("Höhe voll"), text: tr("Voll muss höher als leer liegen."))
                    return
                }
                send("/api/gas/mopeka", ["fill_kg": fill, "empty_mm": low, "full_mm": high])
            }
        }
    }

    private func mark(_ point: String, _ title: String) {
        ask(title, tr("Die aktuelle Füllhöhe wird übernommen."), tr("Merken")) {
            send("/api/gas/mark", ["point": point], method: "POST", done: tr("Höhe gespeichert"))
        }
    }

    private static let results = ["", tr("Fertig"), tr("Sensor nicht gehört: näher heran oder warten"),
        tr("Kein freier Funkplatz: gleich noch einmal"), tr("Verbindung fehlgeschlagen: ist die Hersteller-App noch verbunden?"),
        tr("Sensor antwortet nicht wie ein Senso4s"), tr("Sensor hat die Änderung abgelehnt"), tr("Keine Antwort vom Nullabgleich"),
        tr("Nullabgleich nicht erfolgreich (Flasche noch auf der Waage?)"), tr("Fehlgeschlagen")]

    @ViewBuilder private func sensoSections(_ saved: Answer) -> some View {
        let x = liveGas.object("senso4s")
        let heard = x.flag("seen")
        let state = ["ok": tr("in Ordnung"), "not_ready": tr("Nullabgleich fehlt"), "battery_empty": tr("Batterie leer"),
                     "setup_error": tr("Einrichtungsfehler"), "startup": tr("startet")]
        let warnings = [(1, tr("Temperatur")), (2, tr("Neigung")), (4, tr("Bewegung"))]
            .filter { x.int("warn") & $0.0 != 0 }.map(\.1)
        let op = x.object("op")
        Section(tr("Senso4s")) {
            LabeledContent(tr("Füllstand"), value: x.flag("valid") ? fmt(liveGas.num("percent"), 0, "%")
                : !x.flag("paired") ? tr("kein Sensor gewählt") : heard ? tr("keine gültige Messung") : tr("noch nicht abgefragt"))
            LabeledContent(tr("Sensorbatterie"), value: heard && x.int("battery_pct", -1) >= 0 ? "\(x.int("battery_pct")) %" : "–")
            LabeledContent(tr("Zustand"), value: heard ? state[x.text("status")] ?? tr("unbekannt") : "–")
            LabeledContent(tr("Warnung"), value: !heard ? "–" : warnings.isEmpty ? tr("keine") : warnings.map { tr($0) }.joined(separator: ", "))
        }
        .onChange(of: op.int("seq", -1)) { old, new in
            if old >= 0, new != old, !op.flag("busy"), Self.results.indices.contains(op.int("code")) {
                note = Self.results[op.int("code")]
            }
        }
        Section(tr("Flasche einstellen")) {
            field(tr("Leergewicht der Flasche (kg)"), "sensoEmpty")
            field(tr("Gasmenge (kg)"), "sensoCapacity")
            Picker(tr("Nutzung"), selection: $usage) {
                Text("BBQ").tag(1)
                Text(tr("Camping")).tag(2)
                // Caravanning kann nur der Senso4s Plus.
                if !heard || x.flag("plus") { Text(tr("Caravanning")).tag(3) }
                Text(tr("Heizung")).tag(4)
                Text(tr("Haushalt")).tag(5)
            }
            Button(tr("Vom Sensor lesen")) { senso(["action": "read"]) }
            Button(tr("Auf Sensor schreiben")) {
                guard let empty = number("sensoEmpty", tr("Leergewicht"), 3...45),
                      let capacity = number("sensoCapacity", tr("Gasmenge"), 0.5...30) else { return }
                senso(["action": "write", "empty_kg": empty, "capacity_kg": capacity, "usage": usage])
            }
            Button(tr("Nullabgleich")) {
                ask(tr("Nullabgleich"), tr("Ist die Flasche von der Waage genommen?"), tr("Abgleichen")) { senso(["action": "zero"]) }
            }
        }
    }

    private func senso(_ body: Answer) {
        send("/api/gas/senso4s", body, done: tr("Wird an den Sensor gesendet …"), reload: false)
    }

    // MARK: Wasser und Waage

    @ViewBuilder private var waterPage: some View {
        let distance = model.telemetry?.number("water", "distance_mm") ?? 0
        Section(tr("Frischwassertank")) {
            LabeledContent(tr("Gemessener Abstand"), value: distance > 0 ? fmt(distance, 0, "mm") : "–")
            field(tr("Abstand bei leerem Tank (mm)"), "empty")
            Button(tr("Aktuellen Abstand als leer eintragen")) { take("empty", distance) }
            field(tr("Abstand bei vollem Tank (mm)"), "full")
            Button(tr("Aktuellen Abstand als voll eintragen")) { take("full", distance) }
            field(tr("Tankvolumen (Liter)"), "capacity")
            Button(tr("Tank speichern")) {
                guard let empty = number("empty", tr("Leer"), 1...5000), let full = number("full", tr("Voll"), 1...5000),
                      let liters = number("capacity", tr("Tankvolumen"), 5...1000) else { return }
                send("/api/config/calibration", ["tank": ["emptyMm": empty, "fullMm": full, "capacityL": liters]])
            }
        }
        Section(tr("Fahrzeugmaße für die Wasserwaage")) {
            field(tr("Spurweite (mm)"), "width")
            field(tr("Achse bis Stützrad (mm)"), "length")
            Button(tr("Maße speichern")) {
                guard let width = number("width", tr("Spurweite"), 1000...4000),
                      let length = number("length", tr("Achse bis Stützrad"), 1000...20000) else { return }
                send("/api/config/calibration", ["level": ["widthMm": width, "lengthMm": length]])
            }
            Button(tr("Aktuelle Position als Nullpunkt")) {
                ask(tr("Nullpunkt setzen"), tr("Die aktuelle Lage des Wagens wird als waagerecht gespeichert."), tr("Speichern")) {
                    send("/api/level/zero", method: "POST", done: tr("Nullpunkt gespeichert"))
                }
            }
        }
    }

    private func take(_ key: String, _ distance: Double) {
        if distance > 0 {
            fields[key] = String(Int(distance.rounded()))
        } else {
            note = tr("Kein Abstand gemessen.")
        }
    }

    // MARK: Batterie und Strom

    @ViewBuilder private var powerPage: some View {
        let shore = model.telemetry?.json.object("shore") ?? [:]
        Section(tr("Batterie")) {
            field(tr("Nennkapazität (Ah), falls das BMS keine liefert"), "ah")
            field(tr("Reserve (%), bei der die Restlaufzeit endet"), "reserve")
            Button(tr("Speichern")) {
                guard let ah = number("ah", tr("Nennkapazität"), 1...2000),
                      let reserve = number("reserve", tr("Reserve"), 0...80) else { return }
                send("/api/config/battery", ["capacity_ah": ah, "reserve_pct": Int(reserve)])
            }
        }
        Section(tr("Strompreis")) {
            field(tr("Euro je kWh"), "price")
            Button(tr("Preis speichern")) {
                if let price = number("price", tr("Strompreis"), 0...10) { send("/api/config/energy", ["price": price]) }
            }
        }
        if model.apiLevel >= 3 {
            Section(tr("Landstrom (Shelly)")) {
                LabeledContent(tr("Status"), value: shore.flag("online") ? fmt(shore.num("power"), 0, "W")
                    : shore.flag("configured") ? tr("nicht erreichbar") : tr("kein Gerät"))
            }
            if let c = model.charge {
                ShellySection(model: model, c: c) { title, text, button, action in ask(title, text, button, action) }
            } else {
                Section { ProgressView(tr("Lade …")) }
            }
        } else {
            // Ältere Firmware kennt nur eine Adresse.
            Section(tr("Landstrom (Shelly)")) {
                LabeledContent(tr("Status"), value: shore.flag("online") ? fmt(shore.num("power"), 0, "W")
                    : shore.flag("configured") ? tr("nicht erreichbar") : tr("kein Gerät"))
                field(tr("Adresse des Shelly"), "shelly", keyboard: .URL)
                Button(searching == "shelly" ? tr("Suche …") : tr("Automatisch suchen")) { detectShelly() }
                    .disabled(searching != nil)
                Button(tr("Adresse speichern")) {
                    send("/api/config/shelly", ["host": (fields["shelly"] ?? "").trimmingCharacters(in: .whitespaces)])
                }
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
                note = tr("Gefunden: {0}", answer.text("host"))
            } else {
                note = tr("Kein Shelly gefunden.")
            }
        }
    }

    // MARK: Verbindungen

    private static let roles: [(role: Int, name: String, selected: String)] = [
        (0, tr("Batterie (BMS)"), "selected_bms"), (1, tr("Victron Solar"), "selected_victron"),
        (3, tr("Mopeka"), "selected_mopeka"), (4, tr("Senso4s"), "selected_senso4s")]

    @ViewBuilder private var linkPage: some View {
        let network = answer("/api/network")
        let devices = answer("/api/device/scan")
        Section(tr("Sensor-Box")) {
            LabeledContent(tr("Gewählt"), value: config.text("sensor_mac").isEmpty ? tr("keine") : config.text("sensor_mac"))
            Button(searching == "box" ? tr("Suche …") : tr("Sensor-Box suchen")) {
                search("box", path: "/api/ble/scan", body: nil) { answer in
                    found["box"] = answer.list("devices")
                    if answer.list("devices").isEmpty { note = tr("Keine Sensor-Box gefunden.") }
                }
            }
            .disabled(searching != nil)
            results("box") { device in
                send("/api/ble/select", ["mac": device.text("mac")], done: tr("Gekoppelt"))
            }
        }
        ForEach(Self.roles, id: \.role) { role in
            let selected = devices.text(role.selected)
            Section(tr(role.name)) {
                LabeledContent(tr("Gewählt"), value: selected.isEmpty ? tr("keiner") : selected)
                Button(searching == role.name ? tr("Suche …") : tr("Suchen")) {
                    search(role.name, path: "/api/device/scan", body: ["role": role.role]) { answer in
                        let list = answer.list("devices").filter { $0.int("role") == role.role }
                        found[role.name] = list
                        if list.isEmpty { note = tr("{0}: nichts gefunden.", tr(role.name)) }
                    }
                }
                .disabled(searching != nil)
                results(role.name) { device in
                    send("/api/device/select", ["role": role.role, "mac": device.text("mac")], done: tr("Gekoppelt"))
                }
                if !selected.isEmpty {
                    Button(tr("Zuordnung entfernen"), role: .destructive) {
                        ask(tr("Zuordnung entfernen"), tr("{0} wird nicht mehr abgefragt.", tr(role.name)), tr("Entfernen")) {
                            send("/api/device/clear", ["role": role.role], done: tr("Entfernt"))
                        }
                    }
                }
            }
        }
        Section(tr("Victron")) {
            choice(tr("Datenquelle"), [tr("Auto"), tr("VE.Direct"), tr("Bluetooth")], config.int("victron_prio")) {
                send("/api/config/victron_prio", ["prio": $0])
            }
            field(tr("Schlüssel (32 Zeichen)"), "key", secret: true)
            Button(tr("Schlüssel speichern")) {
                let key = (fields["key"] ?? "").trimmingCharacters(in: .whitespaces)
                if key.count == 32 && key.allSatisfy(\.isHexDigit) {
                    send("/api/victron", ["key": key], done: tr("Schlüssel gespeichert"))
                } else {
                    model.notice = .init(title: tr("Schlüssel"), text: tr("32 Zeichen, nur 0-9 und a-f."))
                }
            }
        }
        Section(tr("Heim-WLAN des Displays")) {
            LabeledContent(tr("Status"), value: network.flag("sta_connected") ? network.text("sta_ssid") : tr("nicht verbunden"))
            Button(searching == "wifi" ? tr("Suche …") : tr("WLAN suchen")) {
                search("wifi", path: "/api/wifi/scan", body: nil) { answer in
                    found["wifi"] = answer.list("networks")
                    if answer.list("networks").isEmpty { note = tr("Keine Netze gefunden.") }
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
                    LabeledContent(net.text("ssid"), value: "\(net.int("rssi")) dBm" + (net.flag("open") ? " " + tr("· offen") : ""))
                }
            }
            if network.flag("sta_connected") {
                Button(tr("Heim-WLAN trennen"), role: .destructive) {
                    ask(tr("Heim-WLAN entfernen"), tr("Das eigene WLAN des Displays bleibt aktiv."), tr("Entfernen")) {
                        send("/api/wifi/disconnect", [:], done: tr("Entfernt"))
                    }
                }
            }
        }
        Section {
            field(tr("Name"), "ssid", keyboard: .default)
            field(tr("Neues Passwort (leer lässt es unverändert)"), "pass", secret: true)
            Button(tr("WLAN ändern")) { changeAccessPoint() }
        } header: {
            Text(tr("Eigenes WLAN des Displays"))
        } footer: {
            Text(tr("Danach musst du in der App das Caravan-WLAN neu wählen. Bluetooth bleibt verbunden."))
        }
    }

    private func results(_ tag: String, pick: @escaping (Answer) -> Void) -> some View {
        ForEach(Array((found[tag] ?? []).enumerated()), id: \.offset) { _, device in
            Button {
                found[tag] = nil
                pick(device)
            } label: {
                LabeledContent(device.text("name").isEmpty ? tr("(ohne Name)") : device.text("name"),
                               value: device.text("mac"))
            }
        }
    }

    private func connectHome(_ ssid: String, _ password: String) {
        found["wifi"] = nil
        send("/api/wifi/connect", ["ssid": ssid, "password": password], done: tr("Display verbindet sich …"), reload: false)
        Task {
            try? await Task.sleep(for: .seconds(5))
            await load()
        }
    }

    private func changeAccessPoint() {
        let name = (fields["ssid"] ?? "").trimmingCharacters(in: .whitespaces)
        let secret = fields["pass"] ?? ""
        if name.isEmpty || name.count > 32 {
            model.notice = .init(title: tr("Name"), text: tr("1 bis 32 Zeichen."))
        } else if !secret.isEmpty && !(8...63).contains(secret.count) {
            model.notice = .init(title: tr("Passwort"), text: tr("8 bis 63 Zeichen."))
        } else {
            let body: Answer = secret.isEmpty ? ["ssid": name] : ["ssid": name, "password": secret]
            ask(tr("WLAN des Displays ändern"), tr("Alle Geräte im WLAN werden kurz getrennt."), tr("Ändern")) {
                send("/api/config/ap", body)
            }
        }
    }

    // MARK: System

    @ViewBuilder private var systemPage: some View {
        let system = answer("/api/system")
        Section(tr("Display")) {
            LabeledContent(tr("Firmware Display"), value: system.text("firmware"))
            LabeledContent(tr("Firmware Sensor-Box"), value: system.text("sensor_firmware").isEmpty ? "–" : system.text("sensor_firmware"))
            LabeledContent(tr("Läuft seit"), value: "\(system.int("uptime_ms") / 60000) min")
            LabeledContent(tr("Freier Speicher"), value: "\(system.int("heap_free") / 1024) KB")
        }
        Section(tr("Modulstatus")) {
            ForEach(Array(answer("/api/status").list("modules").enumerated()), id: \.offset) { _, module in
                let enabled = module["enabled"] == nil || module.flag("enabled")
                let state = module.text("state")
                let message = module.text("message")
                VStack(alignment: .leading, spacing: 2) {
                    // Die Firmware nennt den zweiten Fuehler hier immer "Vorzelt".
                    LabeledContent(module.text("name") == "Vorzelttemperatur" ? model.awningName : tr(module.text("name")), value: tr(enabled ? state : tr("deaktiviert")))
                    if enabled && message != state && message != "OK" {
                        Text(message).font(.footnote).foregroundStyle(.secondary)
                    }
                }
            }
        }
        Section {
            Button(tr("Uhrzeit vom Handy übernehmen")) {
                send("/api/time", ["epoch": Int(Date().timeIntervalSince1970)], done: tr("Uhr gestellt"), reload: false)
            }
            toggle(tr("Messwerte auf SD-Karte protokollieren"), answer("/api/logging").flag("enabled")) {
                send("/api/logging", ["enabled": $0])
            }
            if let backup {
                ShareLink(item: backup) { Label(tr("Sicherung sichern"), systemImage: "square.and.arrow.down") }
            } else {
                Button(tr("Sicherung der Einstellungen erstellen")) { makeBackup() }
            }
        } header: {
            Text(tr("Werkzeuge"))
        } footer: {
            Text(tr("Das Passwort der Weboberfläche setzt du nur am Display."))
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
