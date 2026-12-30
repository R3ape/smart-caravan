import Charts
import SwiftUI

private struct Card<Content: View>: View {
    var fill = Color.card
    @ViewBuilder let content: Content

    var body: some View {
        VStack(alignment: .leading, spacing: 4) { content }
            .padding(16)
            .frame(maxWidth: .infinity, alignment: .leading)
            .background(fill, in: RoundedRectangle(cornerRadius: 18, style: .continuous))
    }
}

/// Text mit farbigem Punkt; der Name traegt die Aussage, die Farbe unterstuetzt nur.
private struct Phase: View {
    let phase: (name: String, color: Color?)

    var body: some View {
        HStack(spacing: 5) {
            if let color = phase.color {
                Circle().fill(color).frame(width: 8, height: 8).accessibilityHidden(true)
            }
            Text(phase.name)
        }
    }
}

private struct Row: View {
    let name: String
    let value: String

    init(_ name: String, _ value: String) {
        self.name = name
        self.value = value
    }

    var body: some View {
        LabeledContent(name, value: value).padding(.vertical, 6)
    }
}

private struct Caption: View {
    let text: String
    init(_ text: String) { self.text = text }
    var body: some View { Text(text).font(.footnote).foregroundStyle(.secondary) }
}

private struct Tile: View {
    let name, value, detail: String
    var percent: Double?
    var bar = false
    var phase: (name: String, color: Color?)?

    var body: some View {
        Card {
            Caption(name)
            Text(value).font(.title.weight(.semibold))
            if let phase {
                Phase(phase: phase).font(.footnote).foregroundStyle(.secondary)
            } else {
                Caption(detail)
            }
            if bar {
                ProgressView(value: min(max(percent ?? 0, 0), 100), total: 100).tint(Color.brand)
            }
            Spacer(minLength: 0)
        }
        .accessibilityElement(children: .combine)
    }
}

// MARK: - Uebersicht

struct OverviewScreen: View {
    @ObservedObject var model: CockpitModel
    let openLevel: () -> Void
    @AppStorage("layout") private var layout = 2
    @Environment(\.dynamicTypeSize) private var typeSize

    var body: some View {
        let t = model.telemetry ?? Telemetry(json: [:])
        let water = t.value("water", "water", "fresh_percent")
        let gas = t.value("gas", "gas", "percent")
        let soc = t.value("battery", "battery", "soc")
        let inside = t.value("inside", "climate", "inside")
        let outside = t.value("outside", "climate", "outside")
        let on = { (module: String) in t.valid(module) != nil }

        if layout != 0 {
            Card {
                VanOverview(solar: on("solar") ? t.solar("power", 0, "W") : nil,
                            water: on("water") ? fmt(water, 0, "%") : nil,
                            gas: on("gas") ? fmt(gas, 0, "%") : nil,
                            inside: on("inside") ? fmt(inside, 1, "°C") : nil,
                            outside: on("outside") ? fmt(outside, 1, "°C") : nil,
                            battery: on("battery") ? fmt(soc, 0, "%") : nil,
                            waterPercent: water ?? 0, gasPercent: gas ?? 0)
            }
        }
        Button(action: openLevel) {
            Card(fill: Color.brand.opacity(0.15)) {
                Text(t.advice).font(.headline).multilineTextAlignment(.leading)
                Caption("Wasserwaage öffnen")
            }
        }
        .buttonStyle(.plain)

        if layout != 1 {
            // Bei sehr grosser Schrift nur eine Spalte.
            LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 10),
                                     count: typeSize >= .accessibility1 ? 1 : 2), spacing: 10) {
                if on("water") {
                    Tile(name: "Frischwasser", value: fmt(water, 0, "%"),
                         detail: fmt(t.value("water", "water", "fresh_liters"), 0, "l"), percent: water, bar: true)
                }
                if on("gas") {
                    Tile(name: "Gas", value: fmt(gas, 0, "%"),
                         detail: fmt(t.value("gas", "gas", "kg"), 1, "kg Rest"), percent: gas, bar: true)
                }
                if on("battery") {
                    Tile(name: "Batterie", value: fmt(soc, 0, "%"),
                         detail: fmt(t.value("battery", "battery", "voltage"), 1, "V"), percent: soc, bar: true)
                }
                if on("solar") {
                    Tile(name: "Solar", value: t.solar("power", 0, "W"), detail: "", phase: t.solarPhase)
                }
                if on("inside") {
                    Tile(name: "Innen 1", value: fmt(inside, 1, "°C"),
                         detail: fmt(t.number("climate", "humidity"), 0, "% Feuchte"))
                }
                if probeUsed(t) {
                    Tile(name: "Display-Sensor", value: probeValue(t), detail: probeDetail(t))
                }
                if on("outside") {
                    Tile(name: "Außen", value: fmt(outside, 1, "°C"), detail: "Wetter \(t.weather)")
                }
            }
        }
        Card {
            if on("battery") {
                Row("Batterie", fmt(t.value("battery", "battery", "voltage"), 1, "V") + " · "
                    + fmt(t.value("battery", "battery", "current"), 1, "A"))
            }
            if on("shore") { Row("Landstrom", fmt(t.value("shore", "shore", "power"), 0, "W")) }
            // In der reinen Wohnwagen-Ansicht gibt es keine Kacheln, dort steht er als Zeile.
            if layout == 1 && probeUsed(t) { Row("Display-Sensor", probeValue(t)) }
            if on("awning") { Row(model.awningName, fmt(t.value("awning", "climate", "awning"), 1, "°C")) }
            Row("Luftfeuchte innen", fmt(t.number("climate", "humidity"), 0, "%"))
            Row("Luftdruck", fmt(t.number("climate", "pressure_sealevel") ?? t.number("climate", "pressure"), 0, "hPa"))
            Row("Wetter", t.weather)
            if t["door", "known"] as? Bool == true { Row("Tür", t["door", "open"] as? Bool == true ? "offen" : "zu") }
            if t["fill2", "known"] as? Bool == true { Row("Zweiter Tank", fmt(t.number("fill2", "percent"), 0, "%")) }
        }
    }

    /// Den Fuehler am Display nennt die Telemetrie nur, wenn er fuer Innen 1 eingeschaltet ist.
    private func probeUsed(_ t: Telemetry) -> Bool { (t.number("climate", "inside_mode") ?? 0) != 0 }

    private func probeFound(_ t: Telemetry) -> Bool { t["climate", "display_ok"] as? Bool == true }

    private func probeValue(_ t: Telemetry) -> String {
        fmt(probeFound(t) ? t.number("climate", "inside_display") : nil, 1, "°C")
    }

    private func probeDetail(_ t: Telemetry) -> String {
        if !probeFound(t) { return "Kein Fühler gefunden" }
        if let humidity = t.number("climate", "display_humidity") { return fmt(humidity, 0, "% Feuchte") }
        return fmt(t.number("climate", "display_pressure"), 0, "hPa")
    }
}

// MARK: - Waage

struct LevelScreen: View {
    @ObservedObject var model: CockpitModel
    @State private var confirm = false

    var body: some View {
        let t = model.telemetry ?? Telemetry(json: [:])
        let roll = t.value("level", "level", "roll_mm")
        let pitch = t.value("level", "level", "pitch_mm")

        Card(fill: Color.brand.opacity(0.15)) {
            Text(t.advice).font(.title3.weight(.semibold))
                .multilineTextAlignment(.center).frame(maxWidth: .infinity)
        }
        gauge("Quer (Räder), Blick von hinten", rear: true, value: roll)
        gauge("Längs (Stützrad)", rear: false, value: pitch)
        Button {
            model.withLogin { confirm = true }
        } label: {
            Text("Nullpunkt setzen").frame(maxWidth: .infinity)
        }
        .buttonStyle(.borderedProminent)
        .tint(Color.brandFill)
        .controlSize(.large)
        .disabled(model.telemetry == nil)
        .alert("Nullpunkt setzen", isPresented: $confirm) {
            Button("Speichern") { model.send("/api/level/zero", done: "Nullpunkt gespeichert") }
            Button("Abbrechen", role: .cancel) {}
        } message: {
            Text("Die aktuelle Lage des Wagens wird als waagerecht gespeichert.")
        }
    }

    private func gauge(_ name: String, rear: Bool, value: Double?) -> some View {
        Card {
            Caption(name)
            // Negative Grade drehen gegen den Uhrzeiger: die linke Seite sinkt.
            VanTilt(rear: rear, degrees: -(value ?? 0) / 4)
            Text(fmt(value, 0, "mm")).font(.title.weight(.semibold)).frame(maxWidth: .infinity)
        }
        .accessibilityElement(children: .combine)
    }
}

// MARK: - Energie

struct EnergyScreen: View {
    @ObservedObject var model: CockpitModel
    @State private var confirm = false

    var body: some View {
        let t = model.telemetry ?? Telemetry(json: [:])
        let running = t["trip", "active"] as? Bool == true
        let start = t.number("trip", "start_epoch") ?? 0
        let stop = t.number("trip", "stop_epoch") ?? 0
        let used = t.number("shore", "energy_kwh_trip")
        let price = (t.json["energy_price"] as? NSNumber)?.doubleValue
        let water = t.number("trip", "water_l")
        let gas = t.number("trip", "gas_kg")
        let end = running || stop <= 0 ? Date().timeIntervalSince1970 : stop
        let days = start > 0 ? max(1, (end - start) / 86400) : nil
        let per = { (value: Double?) in value.flatMap { v in days.map { v / $0 } } }

        Card {
            Caption(start <= 0 ? "Urlaub" : (running ? "Urlaub läuft seit " : "Letzter Urlaub ab ")
                    + Date(timeIntervalSince1970: start)
                        .formatted(.dateTime.day(.twoDigits).month(.twoDigits).locale(Locale(identifier: "de_DE"))))
            Text(fmt(used.flatMap { u in price.map { u * $0 } }, 2, "€")).font(.largeTitle.weight(.semibold))
            Caption("Landstromkosten im Urlaub")
            Row("Strom", fmt(used, 2, "kWh"))
            Row("Wasser", fmt(water, 0, "l"))
            Row("Gas", fmt(gas, 1, "kg"))
            Row("Pro Tag", "\(fmt(per(used), 1, "kWh")) · \(fmt(per(water), 0, "l")) · \(fmt(per(gas), 1, "kg"))")
            Button(running ? "Urlaub beenden" : "Urlaub starten") {
                model.withLogin { confirm = true }
            }
            .frame(maxWidth: .infinity, minHeight: 44)
            .disabled(model.telemetry == nil)
        }
        .alert(running ? "Urlaub beenden" : "Urlaub starten", isPresented: $confirm) {
            Button(running ? "Beenden" : "Starten") {
                model.send(running ? "/api/trip/stop" : "/api/trip/start",
                           done: running ? "Urlaub beendet" : "Urlaub gestartet")
            }
            Button("Abbrechen", role: .cancel) {}
        } message: {
            Text(running ? "Die Urlaubswerte bleiben stehen."
                 : "Die Urlaubswerte für Strom, Wasser und Gas beginnen wieder bei null.")
        }

        if t.valid("battery") != nil {
            let value = { (key: String) in t.value("battery", "battery", key) }
            Card {
                Caption("Batterie")
                Text(fmt(value("soc"), 0, "%")).font(.largeTitle.weight(.semibold))
                Row("Restkapazität", "\(fmt(value("remain_ah"), 0, "")) von \(fmt(value("full_ah"), 0, "Ah"))")
                Row("Spannung", fmt(value("voltage"), 2, "V"))
                Row("Strom", fmt(value("current"), 1, "A"))
                Row("Temperatur", fmt(value("temp"), 0, "°C"))
                Row("Zellunterschied", fmt(value("cell_diff").map { $0 * 1000 }, 0, "mV"))
            }
        }
        Card {
            if t.valid("solar") != nil {
                Row("Solar", t.solar("power", 0, "W"))
                LabeledContent("Ladephase") { Phase(phase: t.solarPhase) }.padding(.vertical, 6)
                Row("Ladestrom", t.solar("current", 1, "A"))
                Row("Spannung am Regler", t.solar("battery_voltage", 2, "V"))
                // Erreichbar, aber ohne Spannung: dann laeuft der Regler ueber Bluetooth.
                Row("PV-Spannung", t.valid("solar") == true && t.number("solar", "pv_voltage") == nil
                    ? "nur mit VE.Direct-Kabel" : t.solar("pv_voltage", 1, "V"))
            }
            if t.valid("shore") != nil {
                Row("Landstrom", fmt(t.value("shore", "shore", "power"), 0, "W"))
                Row("Landstrom heute", fmt(t.number("shore", "energy_kwh_today"), 2, "kWh"))
            }
        }
    }
}

// MARK: - Verlauf

struct HistoryScreen: View {
    @ObservedObject var model: CockpitModel
    @State private var days = 1
    @State private var series = Series.pressure
    @State private var data: [String: Any]?
    @State private var note = ""
    @State private var csv: URL?

    enum Series: String, CaseIterable {
        case pressure = "Luftdruck", inside = "Temperatur", battery = "Batterie", solar = "Solar", water = "Wasser"
        var key: String { "\(self)" }
        var unit: String {
            switch self {
            case .pressure: return "hPa"
            case .inside: return "°C"
            case .battery: return "%"
            case .solar: return "W"
            case .water: return "l"
            }
        }
    }

    private struct Point: Identifiable {
        let id: Int
        let x: Int
        let y: Double
        /// Nach einer Luecke beginnt eine neue Linie.
        let line: String
        let second: Bool
    }

    private func points(_ key: String, second: Bool) -> [Point] {
        var run = 0
        var gap = false
        return (data?[key] as? [Any] ?? []).enumerated().compactMap { index, value in
            guard let number = value as? NSNumber else {
                gap = true
                return nil
            }
            if gap { run += 1; gap = false }
            return Point(id: index + (second ? 100_000 : 0), x: index, y: number.doubleValue,
                         line: "\(key)-\(run)", second: second)
        }
    }

    var body: some View {
        Picker("Zeitraum", selection: $days) {
            Text("24 Stunden").tag(1)
            Text("7 Tage").tag(7)
        }
        .pickerStyle(.segmented)
        // Alle fuenf muessen sichtbar sein, sonst findet niemand die letzte Reihe.
        Picker("Messwert", selection: $series) {
            ForEach(Series.allCases, id: \.self) {
                // "Temperatur" passt nicht in ein Fuenftel der Breite.
                Text($0 == .inside ? "Temp." : $0.rawValue).accessibilityLabel($0.rawValue).tag($0)
            }
        }
        .pickerStyle(.segmented)

        let first = points(series.key, second: false)
        let digits = series == .inside ? 1 : 0
        let range = first.map(\.y)
        Card {
            Caption(series.rawValue + (series == .pressure && data?["pressure_sealevel"] as? Bool == true
                ? " (Meereshöhe)" : series == .inside ? " (Innen 1, orange \(model.awningName))" : ""))
            Text(fmt(first.last?.y, digits, series.unit)).font(.largeTitle.weight(.semibold))
            Caption(data == nil ? note : range.isEmpty ? "Für diesen Wert liegt nichts im Protokoll."
                    : "Von \(fmt(range.min(), digits, "")) bis \(fmt(range.max(), digits, series.unit))")
            if data != nil {
                Chart(first + (series == .inside ? points("awning", second: true) : [])) { point in
                    LineMark(x: .value("Zeit", point.x), y: .value(series.rawValue, point.y),
                             series: .value("Reihe", point.line))
                        .foregroundStyle(point.second ? Color.warn : Color.brand)
                }
                .chartYScale(domain: .automatic(includesZero: false))
                .chartXAxis(.hidden)
                .chartYAxis {
                    // Ohne Tausenderpunkt, wie die grosse Zahl darueber.
                    AxisMarks { value in
                        AxisGridLine()
                        AxisValueLabel {
                            if let number = value.as(Double.self) { Text(fmt(number, 0, "")) }
                        }
                    }
                }
                .frame(height: 200)
                Caption(days == 1 ? "Letzte 24 Stunden" : "Letzte 7 Tage")
                if let csv {
                    ShareLink(item: csv) { Label("Als CSV sichern", systemImage: "square.and.arrow.down") }
                        .frame(maxWidth: .infinity, minHeight: 44)
                }
            }
        }
        if !model.loggedIn {
            Button {
                model.withLogin {}
            } label: {
                Text("Anmelden").frame(maxWidth: .infinity)
            }
            .buttonStyle(.borderedProminent)
            .tint(Color.brandFill)
            .controlSize(.large)
        }
        Color.clear.frame(height: 0)
            .task(id: "\(days) \(model.loggedIn) \(model.status == nil)") { await load() }
    }

    private func load() async {
        data = nil
        csv = nil
        guard model.status == nil else { note = "Warte auf das Display …"; return }
        guard model.loggedIn else { note = "Für den Verlauf brauchst du das Einstellungs-Passwort."; return }
        note = "Lade …"
        do {
            // Das Display rechnet im Hintergrund und antwortet erst mit "loading".
            for _ in 0..<10 {
                let result = try await model.request("/api/history?days=\(days)")
                if result["available"] as? Bool == true {
                    data = result
                    csv = writeCsv(result)
                    return
                }
                if result["loading"] as? Bool != true { break }
                try await Task.sleep(for: .seconds(2))
            }
            note = "Das Display hat noch keinen Verlauf."
        } catch is CancellationError {
        } catch {
            note = error.localizedDescription
        }
    }

    /// Die Verlaufsdaten als Tabelle fuer deutsches Excel: Semikolon und Dezimalkomma.
    private func writeCsv(_ data: Answer) -> URL? {
        let keys = ["inside", "awning", "outside", "battery", "solar", "shore", "water", "pressure"]
        var text = "\u{FEFF}Zeit;Innen 1 (°C);\(model.awningName) (°C);Außen (°C);Batterie (%);Solar (W);"
            + "Landstrom (W);Wasser (l);Luftdruck (hPa)\n"
        let count = (data["inside"] as? [Any])?.count ?? 0
        let from = data.num("chart_start") ?? 0, to = data.num("window_end") ?? 0
        let time = DateFormatter()
        time.locale = Locale(identifier: "de_DE")
        time.dateFormat = "dd.MM.yyyy HH:mm"
        for i in 0..<count {
            // Ohne gestellte Uhr gibt es keine Zeit, nur die Nummer des Messpunkts.
            if from > 1_700_000_000 && to > from {
                text += time.string(from: Date(timeIntervalSince1970: from + (to - from) * Double(i) / Double(max(1, count - 1))))
            } else {
                text += String(i + 1)
            }
            for key in keys {
                let values = data[key] as? [Any] ?? []
                let number = i < values.count ? values[i] as? NSNumber : nil
                text += ";" + (number.map { String($0.doubleValue).replacingOccurrences(of: ".", with: ",") } ?? "")
            }
            text += "\n"
        }
        let file = FileManager.default.temporaryDirectory
            .appendingPathComponent("caravan-verlauf-\(days == 1 ? "24h" : "7-tage").csv")
        return (try? Data(text.utf8).write(to: file)) == nil ? nil : file
    }
}

// MARK: - Setup

struct SettingsScreen: View {
    @ObservedObject var model: CockpitModel
    @AppStorage("layout") private var layout = 2
    @State private var confirmUnpair = false
    @State private var checking = false
    @State private var note: String?
    @State private var files: [String: URL] = [:]

    var body: some View {
        Form {
            if model.demo {
                Section {
                    Text("Demo-Modus: Alle Werte sind erfunden.")
                        .font(.footnote.weight(.semibold)).foregroundStyle(Color.warn)
                }
            }
            Section("Ansicht der Übersicht") {
                Picker("Ansicht", selection: $layout) {
                    Text("Kacheln").tag(0)
                    Text("Wohnwagen").tag(1)
                    Text("Wohnwagen und Kacheln").tag(2)
                }
                .pickerStyle(.inline)
                .labelsHidden()
            }
            Section("Einstellungen des Displays") {
                ForEach(Topic.allCases) { topic in
                    NavigationLink(topic.rawValue) { TopicView(model: model, topic: topic) }
                }
                Button("Funkupdate (Weboberfläche)") { model.openWeb() }
            }
            Section {
                Toggle("Demo-Modus", isOn: Binding(get: { model.demo }, set: { model.setDemo($0) }))
            } footer: {
                Text("Erfundene Werte zum Ansehen, ohne Display.")
            }
            Section("Verbindung dieses iPhones") {
                if model.paired {
                    LabeledContent("Bluetooth", value: model.overBluetooth ? "Verbunden" : "Gekoppelt")
                    Button("Kopplung entfernen", role: .destructive) { confirmUnpair = true }
                } else {
                    Button("Mit Bluetooth koppeln") { model.showPairing = true }
                }
                Button("Caravan-WLAN: \(model.hasNetwork ? model.ssid : "noch keins")") { model.showSetup = true }
            }
            if model.savedPassword {
                Section {
                    Button("Abmelden", role: .destructive) { model.logOut() }
                }
            }
            Section {
                Button(checking ? "Suche …" : "Nach Firmware-Updates suchen") { search() }
                    .disabled(checking)
                ForEach(model.updates) { item in
                    if let file = files[item.file] {
                        ShareLink(item: file) { Label("\(item.label) sichern", systemImage: "square.and.arrow.down") }
                    } else {
                        Button("\(item.label) herunterladen") { load(item) }
                    }
                }
                LabeledContent("App-Version", value: WhatsNewView.version)
            } header: {
                Text("Updates")
            } footer: {
                Text(updateNote)
            }
        }
        .confirmationDialog("Kopplung entfernen?", isPresented: $confirmUnpair, titleVisibility: .visible) {
            Button("Entfernen", role: .destructive) { model.unpair() }
        } message: {
            Text("Danach verbindet sich das iPhone nur noch über das WLAN.")
        }
        .fullScreenCover(isPresented: $model.showWeb) {
            NavigationStack {
                ZStack {
                    WebView(webView: model.webView)
                    if let text = model.webStatus { ConnectionView(model: model, text: text, web: true) }
                }
                .navigationTitle("Display")
                .navigationBarTitleDisplayMode(.inline)
                .toolbar {
                    ToolbarItem(placement: .cancellationAction) { Button("Fertig") { model.showWeb = false } }
                    ToolbarItem(placement: .primaryAction) {
                        Button("Neu laden", systemImage: "arrow.clockwise") { model.reload() }
                    }
                }
            }
            .tint(Color.brand)
            .sheet(isPresented: $model.showSetup) { SetupView(model: model) }
        }
    }

    private var updateNote: String {
        if let note { return note }
        guard let display = model.installedDisplay else {
            return "Die Versionen deiner Geräte sind noch nicht bekannt. Verbinde dich einmal mit dem Display."
        }
        return "Installiert: Display \(display)" + (model.installedSensor.map { ", Sensor \($0)" } ?? "")
    }

    private func search() {
        checking = true
        note = nil
        Task {
            do {
                try await model.checkUpdates()
                if model.installedDisplay != nil {
                    note = model.updates.isEmpty ? "Display und Sensor sind auf dem neuesten Stand."
                        : "Lade die Datei, sichere sie in „Dateien“ und wähle sie dann beim Funkupdate aus."
                }
            } catch {
                note = error.localizedDescription
            }
            checking = false
        }
    }

    private func load(_ item: FirmwarePackage) {
        note = "Lade \(item.file) …"
        Task {
            do {
                files[item.file] = try await Updates.download(item)
                note = "Jetzt auf „sichern“ tippen und „In Dateien sichern“ wählen."
            } catch {
                note = error.localizedDescription
            }
        }
    }
}
