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
    /// Ersetzt `detail`, wenn ein Teil der Zeile farbig ist.
    var rich: AttributedString?

    var body: some View {
        Card {
            Caption(name)
            Text(value).font(.title.weight(.semibold))
            if let phase {
                Phase(phase: phase).font(.footnote).foregroundStyle(.secondary)
            } else if let rich {
                Text(rich).font(.footnote).foregroundStyle(.secondary)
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

        if t.json["test_mode"] as? Bool == true {
            Text(tr("TEST – die Werte sind simuliert")).font(.subheadline.weight(.bold)).foregroundStyle(.red)
                .frame(maxWidth: .infinity, alignment: .leading)
        }
        WarningCards(model: model)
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
                Caption(tr("Wasserwaage öffnen"))
            }
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)

        if layout != 1 {
            // Bei sehr grosser Schrift nur eine Spalte.
            LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 10),
                                     count: typeSize >= .accessibility1 ? 1 : 2), spacing: 10) {
                if on("water") {
                    Tile(name: tr("Frischwasser"), value: fmt(water, 0, "%"),
                         detail: fmt(t.value("water", "water", "fresh_liters"), 0, "l"), percent: water, bar: true)
                }
                if on("gas") {
                    Tile(name: tr("Gas"), value: fmt(gas, 0, "%"),
                         detail: fmt(t.value("gas", "gas", "kg"), 1, tr("kg Rest")), percent: gas, bar: true)
                }
                if on("battery") {
                    Tile(name: tr("Batterie"), value: fmt(soc, 0, "%"),
                         detail: fmt(t.value("battery", "battery", "voltage"), 1, "V"), percent: soc, bar: true)
                }
                if on("solar") {
                    Tile(name: tr("Solar"), value: t.solar("power", 0, "W"), detail: "", phase: t.solarPhase)
                }
                if on("inside") {
                    Tile(name: tr("Innen 1"), value: fmt(inside, 1, "°C"),
                         detail: fmt(t.number("climate", "humidity"), 0, tr("% Feuchte")))
                }
                if probeUsed(t) {
                    Tile(name: tr("Display-Sensor"), value: probeValue(t), detail: probeDetail(t))
                }
                if on("outside") {
                    Tile(name: tr("Außen"), value: fmt(outside, 1, "°C"), detail: "",
                         rich: t.tinted(tr("Wetter {0}", t.weather)))
                }
                if let co2 = co2(t) {
                    Tile(name: "CO2", value: co2.value, detail: "",
                         phase: co2.note.isEmpty ? nil : (String(co2.note.dropFirst(2)), co2.color))
                }
            }
        }
        if model.apiLevel >= 3 {
            ClimateCard(model: model)
        }

        Card {
            if on("battery") {
                Row(tr("Batterie"), fmt(t.value("battery", "battery", "voltage"), 1, "V") + " · "
                    + fmt(t.value("battery", "battery", "current"), 1, "A"))
            }
            if on("shore") { Row(tr("Landstrom"), fmt(t.value("shore", "shore", "power"), 0, "W")) }
            // In der reinen Wohnwagen-Ansicht gibt es keine Kacheln, dort steht er als Zeile.
            if layout == 1 && probeUsed(t) { Row(tr("Display-Sensor"), probeValue(t)) }
            if on("awning") { Row(model.awningName, fmt(t.value("awning", "climate", "awning"), 1, "°C")) }
            Row(tr("Luftfeuchte innen"), fmt(t.number("climate", "humidity"), 0, "%"))
            Row(tr("Luftdruck"), fmt(t.number("climate", "pressure_sealevel") ?? t.number("climate", "pressure"), 0, "hPa"))
            LabeledContent(tr("Wetter")) { Text(t.weather).foregroundStyle(t.weatherColor ?? Color.secondary) }
                .padding(.vertical, 6)
            if layout == 1, let co2 = co2(t) { Row("CO2", co2.value + " " + co2.note) }
            if t["door", "known"] as? Bool == true { Row(tr("Tür"), t["door", "open"] as? Bool == true ? tr("offen") : tr("zu")) }
            if t["fill2", "known"] as? Bool == true { Row(tr("Zweiter Tank"), fmt(t.number("fill2", "percent"), 0, "%")) }
        }

        // Ganz unten: Laden und Abfahrts-Check.
        if model.apiLevel >= 3 {
            ChargeCards(model: model)
        }
        if model.apiLevel >= 2 {
            NavigationLink {
                ChecklistView(model: model)
            } label: {
                Card {
                    HStack {
                        Text(tr("Abfahrts-Check"))
                        Spacer()
                        if let list = model.checklist {
                            Text("\(list.int("done"))/\(list.int("total"))").foregroundStyle(.secondary)
                        }
                        Image(systemName: "chevron.right").font(.footnote).foregroundStyle(.secondary)
                    }
                    .padding(.vertical, 4)
                }
                .contentShape(Rectangle())   // die ganze Karte antippbar, nicht nur der Text
            }
            .buttonStyle(.plain)
        }
    }

    /// nil: kein Sensor. Die Stufe kommt vom Display und steht immer auch als Wort da.
    private func co2(_ t: Telemetry) -> (value: String, note: String, color: Color)? {
        guard model.apiLevel >= 2, let data = t.json["co2"] as? Answer, data.text("state") != "missing" else { return nil }
        let value: String
        switch data.text("state") {
        case "off": value = tr("Aus")
        case "starting": value = tr("startet")
        case "error": value = tr("Fehler")
        default: value = data.num("ppm").map { "\(Int($0)) ppm" } ?? "--"
        }
        let notes = ["green": tr("● Gute Luft"), "orange": tr("● Lüften empfohlen"), "red": tr("● Jetzt lüften")]
        let level = data.text("level")
        return (value, notes[level] ?? "", level == "green" ? .green : level == "red" ? .red : .warn)
    }

    /// Den Fuehler am Display nennt die Telemetrie nur, wenn er fuer Innen 1 eingeschaltet ist.
    private func probeUsed(_ t: Telemetry) -> Bool { (t.number("climate", "inside_mode") ?? 0) != 0 }

    private func probeFound(_ t: Telemetry) -> Bool { t["climate", "display_ok"] as? Bool == true }

    private func probeValue(_ t: Telemetry) -> String {
        fmt(probeFound(t) ? t.number("climate", "inside_display") : nil, 1, "°C")
    }

    private func probeDetail(_ t: Telemetry) -> String {
        if !probeFound(t) { return tr("Kein Fühler gefunden") }
        if let humidity = t.number("climate", "display_humidity") { return fmt(humidity, 0, tr("% Feuchte")) }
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
        gauge(tr("Quer (Räder), Blick von hinten"), rear: true, value: roll)
        gauge(tr("Längs (Stützrad)"), rear: false, value: pitch)
        Button {
            model.withLogin { confirm = true }
        } label: {
            Text(tr("Nullpunkt setzen")).frame(maxWidth: .infinity)
        }
        .buttonStyle(.borderedProminent)
        .tint(Color.brandFill)
        .controlSize(.large)
        .disabled(model.telemetry == nil)
        .alert(tr("Nullpunkt setzen"), isPresented: $confirm) {
            Button(tr("Speichern")) { model.send("/api/level/zero", done: tr("Nullpunkt gespeichert")) }
            Button(tr("Abbrechen"), role: .cancel) {}
        } message: {
            Text(tr("Die aktuelle Lage des Wagens wird als waagerecht gespeichert."))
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

/// Wie am Display: vor dem Start fragen, ob der Strompreis für diesen Urlaub stimmt.
private struct TripStart: View {
    let price: Double?
    /// Nil: mit dem eingestellten Preis starten.
    let start: (Double?) -> Void
    @Environment(\.dismiss) private var dismiss
    @State private var editing = false
    @State private var text = ""
    @State private var wrong = false
    @FocusState private var focused: Bool

    private func formatted(_ value: Double) -> String {
        String(format: "%.2f", locale: Language.locale, value)
    }

    private var known: Double? { price.flatMap { $0 > 0 ? $0 : nil } }

    var body: some View {
        NavigationStack {
            Form {
                if let known, !editing {
                    Section {
                        Text(tr("Ist der Strompreis für diesen Urlaub in Ordnung?"))
                        Text(tr("{0} € je kWh", formatted(known))).font(.largeTitle.weight(.semibold))
                    } footer: {
                        Text(tr("Damit werden die Stromkosten dieses Urlaubs berechnet. Die Urlaubswerte beginnen wieder bei null."))
                    }
                    Section {
                        Button(tr("Ja, Urlaub starten")) { start(nil) }
                        Button(tr("Preis ändern")) {
                            text = formatted(known)
                            editing = true
                        }
                    }
                } else {
                    Section {
                        TextField(tr("Euro je kWh"), text: $text)
                            .keyboardType(.decimalPad)
                            .focused($focused)
                            .onAppear { focused = true }
                    } header: {
                        Text(tr("Euro je kWh"))
                    } footer: {
                        Text(tr("Erlaubt sind {0} bis {1}.", formatted(0.01), formatted(10)))
                            .foregroundStyle(wrong ? Color.red : Color.secondary)
                    }
                    Section {
                        Button(tr("Speichern und starten")) {
                            let value = Double(text.trimmingCharacters(in: .whitespaces)
                                .replacingOccurrences(of: ",", with: "."))
                            if let value, value >= 0.01, value <= 10 { start(value) } else { wrong = true }
                        }
                    }
                }
            }
            .navigationTitle(tr("Urlaub starten"))
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) { Button(tr("Abbrechen")) { dismiss() } }
            }
        }
        .presentationDetents([.medium, .large])
    }
}

struct EnergyScreen: View {
    @ObservedObject var model: CockpitModel
    @State private var confirm = false
    @State private var askingPrice = false
    /// Nil: nicht starten. Sonst starten, mit neuem Preis oder ohne.
    @State private var startWith: Double??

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
            Caption(start <= 0 ? tr("Urlaub") : tr(running ? tr("Urlaub läuft seit {0}") : tr("Letzter Urlaub ab {0}"), Date(timeIntervalSince1970: start)
                        .formatted(.dateTime.day(.twoDigits).month(.twoDigits).locale(Language.locale))))
            Text(fmt(used.flatMap { u in price.map { u * $0 } }, 2, "€")).font(.largeTitle.weight(.semibold))
            Caption(tr("Landstromkosten im Urlaub"))
            Row(tr("Strom"), fmt(used, 2, "kWh"))
            Row(tr("Wasser"), fmt(water, 0, "l"))
            Row(tr("Gas"), fmt(gas, 1, "kg"))
            Row(tr("Pro Tag"), "\(fmt(per(used), 1, "kWh")) · \(fmt(per(water), 0, "l")) · \(fmt(per(gas), 1, "kg"))")
            Button(running ? tr("Urlaub beenden") : tr("Urlaub starten")) {
                model.withLogin { if running { confirm = true } else { askingPrice = true } }
            }
            .frame(maxWidth: .infinity, minHeight: 44)
            .disabled(model.telemetry == nil)
        }
        .alert(tr("Urlaub beenden"), isPresented: $confirm) {
            Button(tr("Beenden")) { model.send("/api/trip/stop", done: tr("Urlaub beendet")) }
            Button(tr("Abbrechen"), role: .cancel) {}
        } message: {
            Text(tr("Die Urlaubswerte bleiben stehen."))
        }
        // Erst nach dem Schließen senden, damit die Rückmeldung sichtbar wird.
        .sheet(isPresented: $askingPrice, onDismiss: {
            if let chosen = startWith { model.startTrip(price: chosen) }
            startWith = nil
        }) {
            TripStart(price: price) { chosen in
                startWith = .some(chosen)
                askingPrice = false
            }
        }

        if t.valid("battery") != nil {
            let value = { (key: String) in t.value("battery", "battery", key) }
            Card {
                Caption(tr("Batterie"))
                Text(fmt(value("soc"), 0, "%")).font(.largeTitle.weight(.semibold))
                Row(tr("Restkapazität"), tr("{0} von {1}", fmt(value("remain_ah"), 0, ""), fmt(value("full_ah"), 0, "Ah")))
                Row(tr("Spannung"), fmt(value("voltage"), 2, "V"))
                Row(Language.code == "en" ? "Current" : tr("Strom"), fmt(value("current"), 1, "A"))
                Row(tr("Temperatur"), fmt(value("temp"), 0, "°C"))
                Row(tr("Zellunterschied"), fmt(value("cell_diff").map { $0 * 1000 }, 0, "mV"))
            }
        }
        Card {
            if t.valid("solar") != nil {
                Row(tr("Solar"), t.solar("power", 0, "W"))
                LabeledContent(tr("Ladephase")) { Phase(phase: t.solarPhase) }.padding(.vertical, 6)
                Row(tr("Ladestrom"), t.solar("current", 1, "A"))
                Row(tr("Spannung am Regler"), t.solar("battery_voltage", 2, "V"))
                // Erreichbar, aber ohne Spannung: dann laeuft der Regler ueber Bluetooth.
                Row(tr("PV-Spannung"), t.valid("solar") == true && t.number("solar", "pv_voltage") == nil
                    ? tr("nur mit VE.Direct-Kabel") : t.solar("pv_voltage", 1, "V"))
            }
            if t.valid("shore") != nil {
                Row(tr("Landstrom"), fmt(t.value("shore", "shore", "power"), 0, "W"))
                Row(tr("Landstrom heute"), fmt(t.number("shore", "energy_kwh_today"), 2, "kWh"))
                if let fuse = t.number("shore", "fuse_a") {
                    let load = t.number("shore", "load_a"), free = t.number("shore", "free_w")
                    Row(tr("Strom am Anschluss"), tr("{0} von {1}", load.map { fmt($0, 1, "A") } ?? "--", fmt(fuse, 0, "A")))
                    Row(tr("Noch frei"), free.map { fmt($0, 0, "W") } ?? "--")
                }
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
        case pressure = "Luftdruck", inside = "Temperatur", battery = "Batterie", solar = "Solar", water = "Wasser", co2 = "CO2"
        var key: String { "\(self)" }
        var unit: String {
            switch self {
            case .pressure: return "hPa"
            case .inside: return "°C"
            case .battery: return "%"
            case .solar: return "W"
            case .water: return "l"
            case .co2: return "ppm"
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
        Picker(tr("Zeitraum"), selection: $days) {
            Text(tr("24 Stunden")).tag(1)
            Text(tr("7 Tage")).tag(7)
        }
        .pickerStyle(.segmented)
        // Alle fuenf muessen sichtbar sein, sonst findet niemand die letzte Reihe.
        Picker(tr("Messwert"), selection: $series) {
            ForEach(Series.allCases.filter { $0 != .co2 || model.hasCo2 }, id: \.self) {
                // "Temperatur" passt nicht in ein Fuenftel der Breite.
                Text($0 == .inside ? tr("Temp.") : $0 == .pressure && (Language.code != "de" || model.hasCo2) ? tr("Druck") : tr($0.rawValue)).accessibilityLabel(tr($0.rawValue)).tag($0)
            }
        }
        .pickerStyle(.segmented)

        let first = points(series.key, second: false)
        let digits = series == .inside ? 1 : 0
        let range = first.map(\.y)
        // Zeit der ersten und letzten Messung; ohne gestellte Uhr gibt es keine Skala.
        let from = (data?["chart_start"] as? NSNumber)?.doubleValue ?? 0
        let to = (data?["window_end"] as? NSNumber)?.doubleValue ?? 0
        let timed = from > 1_700_000_000 && to > from
        let count = (data?[series.key] as? [Any])?.count ?? 0
        let begin = Date(timeIntervalSince1970: timed ? from : 0)
        let end = timed ? Date(timeIntervalSince1970: to) : Date(timeIntervalSince1970: Double(max(1, count - 1)))
        let time = { (index: Int) -> Date in
            timed ? begin.addingTimeInterval((to - from) * Double(index) / Double(max(1, count - 1)))
                  : Date(timeIntervalSince1970: Double(index))
        }
        Card {
            Caption(tr(series.rawValue) + (series == .pressure && data?["pressure_sealevel"] as? Bool == true
                ? " " + tr("(Meereshöhe)") : series == .inside ? " " + tr("(Innen 1, orange {0})", model.awningName) : ""))
            Text(fmt(first.last?.y, digits, series.unit)).font(.largeTitle.weight(.semibold))
            Caption(data == nil ? note : range.isEmpty ? tr("Für diesen Wert liegt nichts im Protokoll.")
                    : tr("Von {0} bis {1}", fmt(range.min(), digits, ""), fmt(range.max(), digits, series.unit)))
            if data != nil {
                Chart(first + (series == .inside ? points("awning", second: true) : [])) { point in
                    LineMark(x: .value(tr("Zeit"), time(point.x)), y: .value(series.rawValue, point.y),
                             series: .value(tr("Reihe"), point.line))
                        .foregroundStyle(point.second ? Color.warn : Color.brand)
                }
                .chartYScale(domain: .automatic(includesZero: false))
                .chartXScale(domain: begin...end)
                .chartXAxis {
                    if timed {
                        // 0, 6, 12 und 18 Uhr oder jeder Tagesbeginn, wie auf Android.
                        AxisMarks(values: ticks(from: begin, to: end)) { _ in
                            AxisGridLine()
                            AxisValueLabel(format: (days == 1 ? Date.FormatStyle.dateTime.hour().minute()
                                                              : .dateTime.weekday(.abbreviated)).locale(Language.locale))
                        }
                    }
                }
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
                Caption(days == 1 ? tr("Letzte 24 Stunden") : tr("Letzte 7 Tage"))
                if let csv {
                    ShareLink(item: csv) { Label(tr("Als CSV sichern"), systemImage: "square.and.arrow.down") }
                        .frame(maxWidth: .infinity, minHeight: 44)
                }
            }
        }
        if !model.loggedIn {
            Button {
                model.withLogin {}
            } label: {
                Text(tr("Anmelden")).frame(maxWidth: .infinity)
            }
            .buttonStyle(.borderedProminent)
            .tint(Color.brandFill)
            .controlSize(.large)
        }
        Color.clear.frame(height: 0)
            .task(id: "\(days) \(model.loggedIn) \(model.status == nil)") { await load() }
    }

    private func ticks(from: Date, to: Date) -> [Date] {
        let calendar = Calendar.current
        let hours = DateComponents(minute: 0)
        var result: [Date] = []
        calendar.enumerateDates(startingAfter: from, matching: hours, matchingPolicy: .nextTime) { date, _, stop in
            guard let date, date <= to else { stop = true; return }
            if calendar.component(.hour, from: date) % (days == 1 ? 6 : 24) == 0 { result.append(date) }
        }
        return result
    }

    private func load() async {
        data = nil
        csv = nil
        guard model.status == nil else { note = tr("Warte auf das Display …"); return }
        guard model.loggedIn else { note = tr("Für den Verlauf brauchst du das Einstellungs-Passwort."); return }
        note = tr("Lade …")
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
            note = tr("Das Display hat noch keinen Verlauf.")
        } catch is CancellationError {
        } catch {
            note = error.localizedDescription
        }
    }

    /// Die Verlaufsdaten als Tabelle fuer deutsches Excel: Semikolon und Dezimalkomma.
    private func writeCsv(_ data: Answer) -> URL? {
        var keys = ["inside", "awning", "outside", "battery", "solar", "shore", "water", "pressure"]
        var text = "\u{FEFF}" + tr("Zeit;Innen 1 (°C);{0} (°C);Außen (°C);Batterie (%);Solar (W);Landstrom (W);Wasser (l);Luftdruck (hPa)", model.awningName)
        if data["co2"] != nil {
            keys.append("co2")
            text += Language.column + "CO2 (ppm)"
        }
        text += "\n"
        let count = (data["inside"] as? [Any])?.count ?? 0
        let from = data.num("chart_start") ?? 0, to = data.num("window_end") ?? 0
        let time = DateFormatter()
        time.locale = Language.locale
        time.dateFormat = Language.timePattern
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
                text += Language.column + (number.map { String($0.doubleValue).replacingOccurrences(of: ".", with: Language.decimal) } ?? "")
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
    @State private var files: [URL: URL] = [:]
    @AppStorage("updates.prerelease") private var preview = false
    @State private var reading: FirmwarePackage?

    var body: some View {
        Form {
            if model.demo {
                Section {
                    Text(tr("Demo-Modus: Alle Werte sind erfunden."))
                        .font(.footnote.weight(.semibold)).foregroundStyle(Color.warn)
                }
            }
            Section(tr("Ansicht der Übersicht")) {
                Picker(tr("Ansicht"), selection: $layout) {
                    Text(tr("Kacheln")).tag(0)
                    Text(tr("Wohnwagen")).tag(1)
                    Text(tr("Wohnwagen und Kacheln")).tag(2)
                }
                .pickerStyle(.inline)
                .labelsHidden()
            }
            Section(tr("Einstellungen des Displays")) {
                ForEach(Topic.allCases.filter { $0 != .warnings || model.apiLevel >= 2 }) { topic in
                    NavigationLink(tr(topic.rawValue)) { TopicView(model: model, topic: topic) }
                }
                Button(tr("Funkupdate (Weboberfläche)")) { model.openWeb() }
            }
            Section {
                Toggle(tr("Demo-Modus"), isOn: Binding(get: { model.demo }, set: { model.setDemo($0) }))
            } footer: {
                Text(tr("Erfundene Werte zum Ansehen, ohne Display."))
            }
            Section {
                Toggle(tr("Warnungen im Hintergrund"), isOn: Binding(get: { model.background }, set: { model.setBackground($0) }))
            } footer: {
                Text(tr("Nur mit Bluetooth-Kopplung und in Reichweite. iOS kann die App trotzdem anhalten; nach dem Wegwischen kommt nichts mehr."))
            }
            Section(tr("Verbindung dieses iPhones")) {
                if model.paired {
                    LabeledContent(tr("Bluetooth"), value: model.overBluetooth ? tr("Verbunden") : tr("Gekoppelt"))
                    Button(tr("Kopplung entfernen"), role: .destructive) { confirmUnpair = true }
                } else {
                    Button(tr("Mit Bluetooth koppeln")) { model.showPairing = true }
                }
                Button(tr("Caravan-WLAN: {0}", model.hasNetwork ? model.ssid : tr("noch keins"))) { model.showSetup = true }
            }
            if model.savedPassword {
                Section {
                    Button(tr("Abmelden"), role: .destructive) { model.logOut() }
                }
            }
            Section {
                Button(checking ? tr("Suche …") : tr("Nach Firmware-Updates suchen")) { search() }
                    .disabled(checking)
                Toggle(tr("Vorabversionen der Firmware"), isOn: $preview)
                if preview {
                    ForEach(model.stableFirmware) { firmwareRow($0, tr("Stabil: {0}", $0.label)) }
                    notesRows(model.stableFirmware)
                    ForEach(model.previewFirmware) { firmwareRow($0, tr("Vorabversion: {0}", $0.label)) }
                    notesRows(model.previewFirmware)
                } else {
                    ForEach(model.updates) { firmwareRow($0, $0.label) }
                    notesRows(model.updates)
                }
                LabeledContent(tr("App-Version"), value: WhatsNewView.version)
            } header: {
                Text(tr("Updates"))
            } footer: {
                Text(updateNote)
            }
        }
        .sheet(item: $reading) { item in
            NavigationStack {
                ScrollView {
                    VStack(alignment: .leading, spacing: 10) {
                        ForEach(Array(Versions.notes(item.notes).enumerated()), id: \.offset) { _, line in
                            Text(line.text).font(line.heading ? .headline : .body).padding(.top, line.heading ? 10 : 0)
                        }
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding()
                }
                .navigationTitle(tr("Neu in Version {0}", item.version))
                .navigationBarTitleDisplayMode(.inline)
                .toolbar {
                    ToolbarItem(placement: .confirmationAction) { Button(tr("Fertig")) { reading = nil } }
                }
            }
            .tint(Color.brand)
        }
        .confirmationDialog(tr("Kopplung entfernen?"), isPresented: $confirmUnpair, titleVisibility: .visible) {
            Button(tr("Entfernen"), role: .destructive) { model.unpair() }
        } message: {
            Text(tr("Danach verbindet sich das iPhone nur noch über das WLAN."))
        }
        .fullScreenCover(isPresented: $model.showWeb) {
            NavigationStack {
                ZStack {
                    WebView(webView: model.webView)
                    if let text = model.webStatus { ConnectionView(model: model, text: text, web: true) }
                }
                .navigationTitle(tr("Display"))
                .navigationBarTitleDisplayMode(.inline)
                .toolbar {
                    ToolbarItem(placement: .cancellationAction) { Button(tr("Fertig")) { model.showWeb = false } }
                    ToolbarItem(placement: .primaryAction) {
                        Button(tr("Neu laden"), systemImage: "arrow.clockwise") { model.reload() }
                    }
                }
            }
            .tint(Color.brand)
            .sheet(isPresented: $model.showSetup) { SetupView(model: model) }
        }
    }

    /// Je Release eine Zeile, die dessen Text zeigt.
    private func notesRows(_ items: [FirmwarePackage]) -> some View {
        var seen: Set<String> = []
        let releases = items.filter { !$0.notes.isEmpty && seen.insert($0.notes).inserted }
        return ForEach(releases) { item in
            Button { reading = item } label: {
                HStack {
                    Text(tr("Was ist neu in {0}", item.version)).foregroundStyle(.primary)
                    Spacer()
                    Image(systemName: "chevron.right").font(.footnote.weight(.semibold)).foregroundStyle(.tertiary)
                }
                .contentShape(Rectangle())
            }
        }
    }

    @ViewBuilder
    private func firmwareRow(_ item: FirmwarePackage, _ name: String) -> some View {
        if let file = files[item.url] {
            ShareLink(item: file) { Label(tr("{0} sichern", name), systemImage: "square.and.arrow.down") }
        } else {
            Button(tr("{0} herunterladen", name)) { load(item) }
        }
    }

    private var updateNote: String {
        if preview, note == nil || !model.stableFirmware.isEmpty {
            var text = note.map { $0 + "\n" } ?? ""
            if !model.stableFirmware.isEmpty && model.previewFirmware.isEmpty { text += tr("Keine neuere Vorabversion.") + "\n" }
            return text + tr("Vorabversionen sind zum Testen und können Fehler enthalten.")
        }
        if let note { return note }
        guard let display = model.installedDisplay else {
            return tr("Die Versionen deiner Geräte sind noch nicht bekannt. Verbinde dich einmal mit dem Display.")
        }
        return tr("Installiert: Display {0}", display) + (model.installedSensor.map { tr(", Sensor {0}", $0) } ?? "")
    }

    private func search() {
        checking = true
        note = nil
        Task {
            do {
                try await model.checkUpdates()
                if model.installedDisplay != nil {
                    note = preview ? tr("Installiert: Display {0}", model.installedDisplay ?? "")
                            + (model.installedSensor.map { tr(", Sensor {0}", $0) } ?? "")
                        : model.updates.isEmpty ? tr("Display und Sensor sind auf dem neuesten Stand.")
                        : tr("Lade die Datei, sichere sie in „Dateien“ und wähle sie dann beim Funkupdate aus.")
                }
            } catch {
                note = error.localizedDescription
            }
            checking = false
        }
    }

    private func load(_ item: FirmwarePackage) {
        note = tr("Lade {0} …", item.file)
        Task {
            do {
                files[item.url] = try await Updates.download(item)
                note = tr("Jetzt auf „sichern“ tippen und „In Dateien sichern“ wählen.")
            } catch {
                note = error.localizedDescription
            }
        }
    }
}
