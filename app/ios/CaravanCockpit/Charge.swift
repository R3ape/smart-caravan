import SwiftUI

/// Ladesteuerung und Klima-Automatik (ab api_level 3): zwei Karten der Übersicht und ihre Seiten.
/// Die App stellt nur ein; geschaltet und geregelt wird am Display.
/// Dieselben Ansichten hat Android in Charge.java.
private enum ChargeText {
    static let profiles = ["Aus", "Standzeit", "Reisebereit", "Winter", "Eigenes"]
    static let about = ["Das Ladegerät bleibt immer an.", "Hält den Ladestand zwischen 40 und 70 %.",
                        "Hält den Ladestand zwischen 70 und 100 %.", "Hält den Ladestand zwischen 40 und 60 %.",
                        "Eigene Grenzen."]
    static let reasons = ["Automatik aus", "Keine Werte vom BMS, zur Sicherheit wird geladen",
                          "Notladung: Batterie fast leer", "Lädt voll auf Wunsch", "Regelmäßige Vollladung",
                          "Lädt bis zum oberen Ziel", "Ladestand im Fenster", "Ziel erreicht",
                          "Solar liefert, Netzladen wartet", "Batterie zu kalt zum Laden", "Bereit zur Abfahrt"]
    static let findings = ["", "", "Ladegerät arbeitet", "Verbrauch frisst den Ladestrom auf",
                           "Batterie voll", "Ladegerät lädt nicht. Bitte prüfen."]
    static let commands = ["Aus", "Kühlen 1", "Kühlen 2", "Kühlen 3", "Heizen", "Kühlen 4", "Lüften"]
    static let states = ["Automatik aus",
                         "Der IR-Anschluss steht nicht auf „Senden“. Das änderst du am Display.",
                         "Noch nicht angelernt. Lerne am Display mindestens „Aus“ und eine Kühlstufe an.",
                         "Wartet: kein Landstrom", "Wartet: keine Temperatur", "Automatik regelt",
                         "Wartet: Landstrom zu knapp"]

    static func name(_ table: [String], _ i: Int, _ other: String) -> String {
        tr(table.indices.contains(i) ? table[i] : other)
    }

    /// "heute 09:00", "morgen 09:00" oder "23.01. 03:45"; auf Wunsch auf Viertelstunden gerundet.
    static func when(_ epoch: Double, rounded: Bool) -> String {
        let date = Date(timeIntervalSince1970: rounded ? ((epoch + 450) / 900).rounded(.down) * 900 : epoch)
        let format = DateFormatter()
        format.locale = Language.locale
        format.dateFormat = "HH:mm"
        let time = format.string(from: date)
        if Calendar.current.isDateInToday(date) { return tr("heute {0}", time) }
        if Calendar.current.isDateInTomorrow(date) { return tr("morgen {0}", time) }
        format.dateFormat = Language.code == "de" ? "dd.MM." : Language.code == "nl" ? "dd-MM" : "dd/MM"
        return format.string(from: date) + " " + time
    }

    /// Untere Grenze des Profils, ab der wieder geladen wird.
    static func lower(_ c: Answer) -> Int {
        let profile = c.int("profile")
        return profile == 2 ? 70 : profile == 4 ? c.int("min") : 40
    }

    /// "lädt", "pausiert, bis ca. morgen 09:00" oder warum nichts bekannt ist.
    static func state(_ c: Answer) -> String {
        if !c.flag("configured") { return tr("Noch nicht eingerichtet") }
        if c.flag("wrong_device") { return tr("Unter der Adresse antwortet ein anderes Gerät") }
        if c.flag("auth") { return tr("Der Plug ist passwortgeschützt") }
        if !c.flag("online") { return tr("Plug nicht erreichbar") }
        if !c.flag("confirmed") { return tr("Schalttest fehlt noch") }
        if c.flag("on") { return tr("lädt") }
        let text = tr("pausiert")
        if let expected = c.num("charge_expected"), expected > 0 {
            return text + ", " + tr("bis ca. {0}", when(expected, rounded: true))
        }
        if c.int("profile") != 0 && c.int("reason") != 9 { return text + ", " + tr("bis unter {0} %", lower(c)) }
        return text
    }

    static func bad(_ c: Answer) -> Bool {
        c.flag("configured") && (!c.flag("online") || c.flag("wrong_device") || c.flag("auth") || c.int("finding") == 5)
    }

    static func degrees(_ o: Answer, _ key: String) -> String {
        guard let value = o.num(key) else { return "--" }
        return String(format: "%.1f °C", locale: Language.locale, value)
    }

    static func capital(_ text: String) -> String {
        text.prefix(1).uppercased() + text.dropFirst()
    }
}

/// Fragt alle 5 s nach, solange die Ansicht sichtbar ist.
struct Watching: ViewModifier {
    let model: CockpitModel
    var active = true

    func body(content: Content) -> some View {
        content.task(id: model.loggedIn) {
            while active && !Task.isCancelled {
                await model.loadCharge()
                try? await Task.sleep(for: .seconds(5))
            }
        }
    }
}

/// Karte "Laden" weit unten in der Übersicht; sie fragt auch für die Klima-Karte nach.
struct ChargeCards: View {
    @ObservedObject var model: CockpitModel

    /// Überschrift, zweite Zeile und ob etwas nicht stimmt.
    private var summary: (String, String, Bool) {
        let c = model.charge, online = model.online
        var title = tr("Laden")
        var line = !online ? tr("Keine Verbindung") : !model.loggedIn ? tr("Zum Anzeigen anmelden")
            : c.map(ChargeText.state) ?? tr("Lade …")
        var alarm = false
        if online, let c {
            if c.flag("configured") {
                title = tr("Laden: {0}", ChargeText.name(ChargeText.profiles, c.int("profile"), "Eigenes"))
            }
            if c.int("finding") == 5 { line = tr(ChargeText.findings[5]) }
            alarm = ChargeText.bad(c)
        }
        return (title, line, alarm)
    }

    var body: some View {
        let (title, line, alarm) = summary
        NavigationLink { ChargeView(model: model) } label: { OverviewCard(title: title, line: line, alarm: alarm) }
            .buttonStyle(.plain)
            .modifier(Watching(model: model))
    }
}

/// Karte "Klima" unter den Kacheln; nur, wenn die Steuerung am Display eingeschaltet ist.
struct ClimateCard: View {
    @ObservedObject var model: CockpitModel

    var body: some View {
        if let k = model.climate, k.flag("used") {
            let detail = !model.online ? tr("Keine Verbindung")
                : ChargeText.name(ChargeText.states, k.int("state"), "Unbekannt") + "\n"
                + tr("Innen {0}, Wunsch {1} °C", ChargeText.degrees(k, "inside"), k.int("target"))
            NavigationLink { ClimateView(model: model) } label: {
                OverviewCard(title: tr("Klima"), line: detail, alarm: false)
            }
            .buttonStyle(.plain)
        }
    }
}

private struct OverviewCard: View {
    let title: String
    let line: String
    let alarm: Bool

    var body: some View {
        HStack {
            VStack(alignment: .leading, spacing: 4) {
                Text(title).font(.headline)
                if alarm {
                    Label(line, systemImage: "exclamationmark.triangle.fill")
                        .font(.subheadline.weight(.semibold)).foregroundStyle(.red)
                } else {
                    Text(line).font(.subheadline).foregroundStyle(.secondary)
                }
            }
            Spacer(minLength: 8)
            Image(systemName: "chevron.right").font(.footnote).foregroundStyle(.secondary)
        }
        .multilineTextAlignment(.leading)
        .padding(16)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(Color.card, in: RoundedRectangle(cornerRadius: 18, style: .continuous))
        .contentShape(Rectangle())
    }
}

/// Gemeinsamer Rahmen beider Seiten: ohne Verbindung oder Anmeldung keine Werte.
private struct ControlPage<Content: View>: View {
    @ObservedObject var model: CockpitModel
    let title: String
    let data: Answer?
    @ViewBuilder let content: (Answer) -> Content

    var body: some View {
        Form {
            if !model.online {
                Section { Text(tr("Keine Verbindung")) }
            } else if !model.loggedIn {
                Section {
                    Text(tr("Dafür brauchst du das Einstellungs-Passwort."))
                    Button(tr("Anmelden")) { model.withLogin {} }
                }
            } else if let data {
                content(data)
            } else {
                Section { ProgressView(tr("Lade …")) }
            }
        }
        .navigationTitle(title)
        .modifier(Watching(model: model))
    }
}

struct ChargeView: View {
    @ObservedObject var model: CockpitModel
    @State private var question: Question?
    @State private var picking = false
    @State private var departure = Date()

    private struct Question {
        let title: String
        let text: String
        let button: String
        let action: () -> Void
    }

    var body: some View {
        ControlPage(model: model, title: tr("Ladesteuerung"), data: model.charge) { c in
            let configured = c.flag("configured"), confirmed = c.flag("confirmed")
            status(c)
            if configured && !confirmed { test(c) }
            if configured && confirmed {
                profiles(c)
                if c.int("profile") != 0 { planning(c) }
            }
            ShellySection(model: model, c: c) { title, text, button, action in
            question = Question(title: title, text: text, button: button, action: action)
        }
        }
        .alert(question?.title ?? "", isPresented: Binding(get: { question != nil }, set: { if !$0 { question = nil } }),
               presenting: question) { asked in
            Button(asked.button) { asked.action() }
            Button(tr("Abbrechen"), role: .cancel) {}
        } message: { asked in
            Text(asked.text)
        }
        .sheet(isPresented: $picking) { picker }
    }

    private func status(_ c: Answer) -> some View {
        Section {
            if c.flag("configured") {
                Text(ChargeText.capital(ChargeText.state(c))).font(.headline)
                if c.flag("online") && !c.flag("wrong_device"), let power = c.num("power") {
                    Text(tr(c.flag("on") ? "Ladegerät ein, {0} W" : "Ladegerät aus, {0} W", Int(power.rounded())))
                }
                if c.flag("auth") { Text(tr("Entferne das Passwort am Shelly.")).foregroundStyle(.secondary) }
                if c.flag("wrong_device") {
                    Text(tr("Prüfe die feste IP-Adresse des Shelly.")).foregroundStyle(.secondary)
                }
                let finding = c.int("finding")
                if finding == 5 {
                    Label(tr(ChargeText.findings[5]), systemImage: "exclamationmark.triangle.fill")
                        .foregroundStyle(.red)
                } else if finding > 1 && finding < 5 {
                    Text(tr(ChargeText.findings[finding])).foregroundStyle(.secondary)
                }
                if c.flag("confirmed") {
                    Text(ChargeText.name(ChargeText.reasons, c.int("reason"), "Unbekannt")).foregroundStyle(.secondary)
                    Text(c.num("soc").map { tr("Ladestand {0} %", Int($0.rounded())) } ?? tr("Ladestand unbekannt"))
                        .foregroundStyle(.secondary)
                }
            } else {
                Text(tr("Noch kein Plug eingerichtet"))
                Text(tr("Bring den Shelly-Plug am Ladegerät in das WLAN des Displays und suche ihn. Beide Shellys brauchen dort eine feste IP-Adresse."))
                    .foregroundStyle(.secondary)
            }
        }
    }

    private func test(_ c: Answer) -> some View {
        Section {
            if c.flag("testing") {
                ProgressView(tr("Test läuft …"))
            } else {
                Button(tr("Schalttest starten")) {
                    question = Question(title: tr("Schalttest starten?"),
                                        text: tr("Das Ladegerät geht 8 Sekunden aus und wieder an."),
                                        button: tr("Starten")) { action("test") }
                }
                if c.flag("test_done") {
                    Text(tr("Hat das Ladegerät aus- und wieder eingeschaltet?"))
                    Button(tr("Ja, es hat reagiert")) { action("confirm") }
                }
            }
        } header: {
            Text(tr("Schalttest"))
        } footer: {
            Text(tr("Das Ladegerät geht 8 Sekunden aus und wieder an. Erst danach kannst du ein Profil wählen."))
        }
    }

    @ViewBuilder private func profiles(_ c: Answer) -> some View {
        let profile = c.int("profile")
        Section(tr("Profil")) {
            ForEach(ChargeText.profiles.indices, id: \.self) { i in
                Button { put("profile", i) } label: {
                    HStack {
                        VStack(alignment: .leading) {
                            Text(tr(ChargeText.profiles[i])).foregroundStyle(.primary)
                            Text(tr(ChargeText.about[i])).font(.footnote).foregroundStyle(.secondary)
                        }
                        Spacer(minLength: 8)
                        if i == profile { Image(systemName: "checkmark").foregroundStyle(Color.brand) }
                    }
                    .contentShape(Rectangle())
                }
                .buttonStyle(.plain)
                .accessibilityAddTraits(i == profile ? .isSelected : [])
            }
            if profile == 4 {
                let min = c.int("min"), max = c.int("max")
                stepper(tr("Laden unter") + ": \(min) %", min > 10, min < Swift.min(90, max - 10)) {
                    put("min", min + 5 * $0)
                }
                stepper(tr("Abschalten bei") + ": \(max) %", max > min + 10, max < 100) { put("max", max + 5 * $0) }
            }
        }
        Section {
            if profile != 3 { toggle(c, "full_auto", tr("Alle 3 Wochen voll laden")) }
            toggle(c, "full_now", tr("Jetzt voll laden"))
        } header: {
            Text(tr("Vollladung"))
        } footer: {
            Text(tr("Letzte Vollladung vor {0} Tagen", c.int("days_since_full")))
        }
    }

    private func planning(_ c: Answer) -> some View {
        let at = c.num("departure") ?? 0, target = c.int("departure_target", 90)
        return Section {
            if at == 0 {
                Button(tr("Abfahrt festlegen")) {
                    let tomorrow = Calendar.current.date(byAdding: .day, value: 1, to: Date()) ?? Date()
                    departure = Calendar.current.date(bySettingHour: 9, minute: 0, second: 0, of: tomorrow) ?? tomorrow
                    picking = true
                }
            } else {
                Text(ChargeText.capital(ChargeText.when(at, rounded: false))).font(.headline)
                stepper(tr("Mindestens") + ": \(target) %", target > 50, target < 100) {
                    put("departure_target", target + 5 * $0)
                }
                Button(tr("Zeitpunkt ändern")) {
                    departure = Date(timeIntervalSince1970: at)
                    picking = true
                }
                Button(tr("Abfahrt löschen"), role: .destructive) { put("departure", 0) }
            }
        } header: {
            Text(tr("Abfahrt planen"))
        } footer: {
            Text(tr("Bis zur Abfahrt ist die Batterie dann auf dem gewünschten Stand."))
        }
    }

    private var picker: some View {
        NavigationStack {
            Form {
                DatePicker(tr("Abfahrt"), selection: $departure, in: Date()...Date().addingTimeInterval(365 * 86400))
                    .datePickerStyle(.graphical)
                    .environment(\.locale, Language.locale)
            }
            .navigationTitle(tr("Abfahrt planen"))
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) { Button(tr("Abbrechen")) { picking = false } }
                ToolbarItem(placement: .confirmationAction) {
                    Button(tr("Speichern")) {
                        picking = false
                        put("departure", Int(departure.timeIntervalSince1970))
                    }
                }
            }
        }
    }

    private func toggle(_ c: Answer, _ key: String, _ label: String) -> some View {
        Toggle(label, isOn: Binding(get: { c.flag(key) }, set: { put(key, $0) }))
    }

    private func put(_ key: String, _ value: Any) {
        model.command("/api/charge", "PUT", [key: value])
    }

    private func action(_ name: String, _ more: Answer = [:]) {
        model.command("/api/charge/action", "POST", more.merging(["action": name]) { _, new in new })
    }
}

/// Shellys suchen und zuordnen; auf der Ladeseite und in den Einstellungen.
struct ShellySection: View {
    let model: CockpitModel
    let c: Answer
    /// Titel, Text, Knopf, Aktion: die Rückfrage zeigt die umgebende Seite.
    let ask: (String, String, String, @escaping () -> Void) -> Void

    var body: some View {
        let found = c.list("found")
        let configured = c.flag("configured")
        return Section(tr("Shellys")) {
            if configured { Text(tr("Ladegerät: {0}", c.text("model") + ", " + c.text("host"))) }
            if c.flag("searching") {
                ProgressView(tr("Suche läuft …"))
            } else {
                Button(tr("Shellys suchen")) { action("search") }
            }
            ForEach(found.map { $0.text("id") }, id: \.self) { id in
                if let f = found.first(where: { $0.text("id") == id }) {
                    row(f, charger: configured && id == c.text("id"))
                }
            }
            if found.contains(where: { $0.flag("shore") }) {
                Button(tr("Landstromzähler entfernen"), role: .destructive) {
                    ask(tr("Landstromzähler entfernen?"),
                                        tr("Der Verbrauch wird dann nicht mehr gemessen."),
                                        tr("Entfernen")) { action("shore", ["host": ""]) }
                }
            }
            if configured {
                Button(tr("Ladegerät-Plug entfernen"), role: .destructive) {
                    ask(tr("Ladegerät-Plug entfernen?"),
                                        tr("Der Plug wird vorher eingeschaltet. Die Ladesteuerung ist dann aus."),
                                        tr("Entfernen")) { action("remove") }
                }
            }
        }
    }

    private func row(_ f: Answer, charger: Bool) -> some View {
        let ip = f.text("host"), shore = f.flag("shore"), switchable = f.flag("switchable")
        return VStack(alignment: .leading, spacing: 4) {
            Text(f.text("model") + ", " + ip).font(.headline)
            Text(charger ? tr("Schaltet das Ladegerät") : shore ? tr("Landstromzähler")
                    : switchable ? tr("Noch nicht zugeordnet") : tr("Kann nicht schalten"))
                .font(.subheadline).foregroundStyle(.secondary)
            if !charger && switchable {
                Button(tr("Als Ladegerät verwenden")) {
                    ask(tr("Als Ladegerät verwenden?"),
                                        tr(shore
                                            ? "Dieser Shelly ist als Landstromzähler eingetragen. Er ist es dann nicht mehr und wird geschaltet."
                                            : "Das Display schaltet diesen Shelly künftig ein und aus."),
                                        tr("Verwenden")) { action("assign", ["host": ip, "from_shore": shore]) }
                }
                .frame(minHeight: 44)
            }
            if !shore {
                Button(tr("Als Landstromzähler verwenden")) {
                    ask(tr("Als Landstromzähler verwenden?"),
                                        tr(charger ? "Dieser Shelly schaltet dann nicht mehr das Ladegerät."
                                            : "Er misst dann den Gesamtverbrauch und wird nie geschaltet."),
                                        tr("Verwenden")) { action("shore", ["host": ip]) }
                }
                .frame(minHeight: 44)
            }
        }
        // Zwei Knöpfe in einer Zeile der Liste: jeder nur für sich antippbar.
        .buttonStyle(.borderless)
    }

    private func action(_ name: String, _ more: Answer = [:]) {
        model.command("/api/charge/action", "POST", more.merging(["action": name]) { _, new in new })
    }
}

struct ClimateView: View {
    @ObservedObject var model: CockpitModel
    @State private var confirming = false

    var body: some View {
        ControlPage(model: model, title: tr("Klima"), data: model.climate) { k in
            if !k.flag("used") {
                Section { Text(tr("Die Klimasteuerung ist am Display nicht eingeschaltet.")) }
            } else {
                content(k)
            }
        }
        .alert(tr("Klima-Automatik einschalten?"), isPresented: $confirming) {
            Button(tr("Einschalten")) { put("on", true) }
            Button(tr("Abbrechen"), role: .cancel) {}
        } message: {
            Text(tr("Die Klimaanlage kann dann starten, auch wenn niemand im Wagen ist."))
        }
    }

    @ViewBuilder private func content(_ k: Answer) -> some View {
        let last = k.int("last_command", -1)
        Section {
            Text(ChargeText.name(ChargeText.states, k.int("state"), "Unbekannt")).font(.headline)
            Text(last < 0 ? tr("Noch nichts gesendet")
                    : tr("Zuletzt gesendet: {0}", ChargeText.name(ChargeText.commands, last, "Unbekannt")))
            Text(tr("Innen {0}, außen {1}", ChargeText.degrees(k, "inside"), ChargeText.degrees(k, "outside"))
                    + (k.flag("night") ? ", " + tr("Nachtruhe") : ""))
                .foregroundStyle(.secondary)
        } footer: {
            Text(tr("Die Anlage meldet nichts zurück. Ob sie läuft, siehst du nur an ihr selbst."))
        }
        let target = k.int("target"), recommended = k.int("recommended")
        Section {
            Toggle(tr("Automatik"), isOn: Binding(get: { k.flag("on") }, set: {
                // Einschalten erst nach Rückfrage; der Schalter folgt der Antwort des Displays.
                if $0 { confirming = true } else { put("on", false) }
            }))
            stepper(tr("Wunschtemperatur") + ": \(target) °C", target > 19, target < 28) { put("target", target + $0) }
        } footer: {
            if recommended > 0 { Text(tr("Bei der Hitze sind {0} °C empfohlen.", recommended)) }
        }
        let quiet = k.int("night_level"), day = k.int("day_level")
        Section(tr("Nachtruhe und Lüfter")) {
            hour(tr("Nacht von"), k.int("night_from"), "night_from")
            hour(tr("Nacht bis"), k.int("night_to"), "night_to")
            stepper(tr("Höchste Stufe nachts") + ": \(quiet)", quiet > 1, quiet < 4) { put("night_level", quiet + $0) }
            stepper(tr("Höchste Stufe tags") + ": \(day)", day > 1, day < 4) { put("day_level", day + $0) }
            Toggle(tr("Anlage hat eine Heizung"), isOn: Binding(get: { k.flag("heating") }, set: { put("heating", $0) }))
        }
    }

    private func hour(_ label: String, _ value: Int, _ key: String) -> some View {
        stepper(label + ": " + tr("{0} Uhr", value), true, true) { put(key, (value + $0 + 24) % 24) }
    }

    private func put(_ key: String, _ value: Any) {
        model.command("/api/climate", "PUT", [key: value])
    }
}

/// Der Stepper des Systems; am Ende des Bereichs ist die jeweilige Richtung gesperrt.
private func stepper(_ label: String, _ less: Bool, _ more: Bool, _ step: @escaping (Int) -> Void) -> some View {
    Stepper(label, onIncrement: more ? { step(1) } : nil, onDecrement: less ? { step(-1) } : nil)
}
