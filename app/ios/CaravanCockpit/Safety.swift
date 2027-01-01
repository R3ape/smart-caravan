import SwiftUI

/// Warnliste und Abfahrts-Checkliste: die Karten der Übersicht und ihre beiden Seiten.
/// Dieselben Ansichten hat Android in Safety.java.
private struct Box<Content: View>: View {
    @ViewBuilder let content: Content
    var body: some View {
        VStack(alignment: .leading, spacing: 4) { content }
            .padding(16)
            .frame(maxWidth: .infinity, alignment: .leading)
            .background(Color.card, in: RoundedRectangle(cornerRadius: 18, style: .continuous))
    }
}

struct WarningCard: View {
    @ObservedObject var model: CockpitModel
    let warning: Answer
    var full = false

    var body: some View {
        let level = warning.int("level", 2)
        Box {
            VStack(alignment: .leading, spacing: 4) {
                // Stufe immer auch als Wort, nicht nur als Farbe.
                Label(level >= 3 ? tr("Alarm") : level == 2 ? tr("Warnung") : tr("Hinweis"),
                      systemImage: "exclamationmark.triangle.fill")
                    .font(.footnote.weight(.semibold))
                    .foregroundStyle(level >= 3 ? Color.red : Color.warn)
                Text(warning.text("title")).font(.headline)
                Text(warning.text("action")).font(.subheadline)
                if full {
                    if !warning.text("detail").isEmpty {
                        Text(warning.text("detail")).font(.footnote).foregroundStyle(.secondary)
                    }
                    Text(since).font(.footnote).foregroundStyle(.secondary)
                    if warning.flag("no_data") {
                        Text(tr("Aktuell keine Messwerte")).font(.footnote).foregroundStyle(.secondary)
                    }
                }
            }
            .accessibilityElement(children: .combine)
            if warning.flag("acknowledged") {
                Label(tr("Quittiert"), systemImage: "checkmark").font(.footnote).foregroundStyle(.secondary)
            } else {
                Button(tr("Quittieren")) { model.acknowledge(warning.text("id")) }
                    .frame(maxWidth: .infinity, minHeight: 44)
            }
        }
    }

    private var since: String {
        let start = warning.num("start_epoch") ?? 0
        if start > 1_700_000_000 {
            let time = DateFormatter()
            time.locale = Language.locale
            time.dateFormat = Language.timePattern
            return tr("Seit {0}", time.string(from: Date(timeIntervalSince1970: start)))
        }
        let seconds = (model.warnings?.num("now_uptime_s") ?? 0) - (warning.num("start_uptime_s") ?? 0)
        return tr("Seit {0} Minuten", max(0, Int(seconds) / 60))
    }
}

/// Karten ganz oben in der Übersicht; nichts, wenn nichts ansteht.
struct WarningCards: View {
    @ObservedObject var model: CockpitModel

    var body: some View {
        let list = model.warnings?.list("warnings") ?? []
        let open = list.filter { !$0.flag("acknowledged") }
        ForEach(open.map { $0.text("id") }, id: \.self) { id in
            if let warning = open.first(where: { $0.text("id") == id }) {
                WarningCard(model: model, warning: warning)
            }
        }
        let quiet = list.count - open.count
        if quiet > 0 || (model.warnings != nil && model.warningsStand != nil) {
            NavigationLink {
                WarningsView(model: model)
            } label: {
                Box {
                    Text(quiet > 0 ? tr("Quittierte Meldungen: {0} ›", quiet) : tr("Warnungen ›"))
                    if let stand = model.warningsStand { Text(tr("Stand von {0}", stand)) }
                }
                .font(.subheadline).foregroundStyle(.secondary)
                .contentShape(Rectangle())
            }
            .buttonStyle(.plain)
        } else if !open.isEmpty {
            NavigationLink(tr("Alle Warnungen")) { WarningsView(model: model) }
                .frame(minHeight: 44)
        }
    }
}

struct WarningsView: View {
    @ObservedObject var model: CockpitModel

    private static func source(_ id: String) -> String {
        switch id {
        case "frost": return tr("Frost")
        case "landstrom_last": return tr("Landstrom")
        case "co2": return "CO2"
        case "feuchte": return tr("Feuchte")
        case "gas_niedrig": return tr("Gas")
        case "gas_sensor_batterie": return tr("Gassensor-Batterie")
        case "batterie_reserve": return tr("Batterie")
        case "sensor_offline": return tr("Sensor-Box")
        default: return id.replacingOccurrences(of: "modul_", with: "")
        }
    }

    var body: some View {
        ScrollView {
            VStack(spacing: 12) {
                let stand = model.warningsStand
                if let stand {
                    Box { Text(tr("Keine Verbindung. Stand von {0}", stand)).font(.subheadline.weight(.semibold)) }
                }
                if let data = model.warnings {
                    let list = data.list("warnings")
                    if list.isEmpty && stand == nil { Box { Text(tr("Zurzeit steht nichts an.")) } }
                    ForEach(list.map { $0.text("id") }, id: \.self) { id in
                        if let warning = list.first(where: { $0.text("id") == id }) {
                            WarningCard(model: model, warning: warning, full: true)
                        }
                    }
                    let missing = data["no_data"] as? [String] ?? []
                    if !missing.isEmpty {
                        Box {
                            Text(tr("Keine Daten, deshalb nicht geprüft: {0}",
                                    missing.map(Self.source).joined(separator: ", ")))
                                .font(.subheadline).foregroundStyle(.secondary)
                        }
                    }
                } else {
                    Box { Text(tr("Warte auf das Display …")).foregroundStyle(.secondary) }
                }
            }
            .padding(.horizontal)
        }
        .background(Color(.systemGroupedBackground))
        .navigationTitle(tr("Warnungen"))
    }
}

struct ChecklistView: View {
    @ObservedObject var model: CockpitModel
    @State private var editing = false
    @State private var adding = false
    @State private var name = ""
    @State private var confirmReset = false

    var body: some View {
        List {
            if !model.loggedIn {
                Section {
                    Text(tr("Für die Checkliste brauchst du das Einstellungs-Passwort."))
                    Button(tr("Anmelden")) { model.withLogin {} }
                }
            } else if let list = model.checklist {
                let items = list.list("items").filter { editing || !$0.flag("hidden") }
                Section {
                    ForEach(items.map { $0.text("id") }, id: \.self) { id in
                        if let item = items.first(where: { $0.text("id") == id }) { row(item) }
                    }
                } header: {
                    Text(tr("{0} von {1} erledigt", list.int("done"), list.int("total")))
                }
                Section {
                    if editing { Button(tr("Eigenen Punkt hinzufügen")) { name = ""; adding = true } }
                    Button(editing ? tr("Fertig") : tr("Liste bearbeiten")) { editing.toggle() }
                    if !editing { Button(tr("Alle Haken lösen"), role: .destructive) { confirmReset = true } }
                }
            } else {
                Section { ProgressView(tr("Lade …")) }
            }
        }
        .navigationTitle(tr("Abfahrts-Check"))
        .task(id: model.loggedIn) { await model.loadChecklist() }
        .confirmationDialog(tr("Alle Haken lösen?"), isPresented: $confirmReset, titleVisibility: .visible) {
            Button(tr("Lösen"), role: .destructive) { model.changeChecklist("reset", [:]) }
        } message: {
            Text(tr("Die Liste beginnt von vorn."))
        }
        .alert(tr("Eigener Punkt"), isPresented: $adding) {
            TextField(tr("Bezeichnung"), text: $name)
            Button(tr("Hinzufügen")) {
                // Das Display nimmt höchstens 47 Byte.
                var text = name.trimmingCharacters(in: .whitespaces)
                while text.utf8.count > 47 { text.removeLast() }
                if !text.isEmpty { model.changeChecklist("add", ["title": text]) }
            }
            Button(tr("Abbrechen"), role: .cancel) {}
        }
    }

    private func row(_ item: Answer) -> some View {
        let id = item.text("id"), hidden = item.flag("hidden"), locked = item.flag("locked")
        let checked = item.flag("checked")
        return HStack {
            Button {
                if !locked && !editing { model.changeChecklist("item", ["id": id, "checked": !checked]) }
            } label: {
                HStack(alignment: .firstTextBaseline, spacing: 12) {
                    Image(systemName: checked ? "checkmark.circle.fill" : locked ? "lock.circle" : "circle")
                        .foregroundStyle(checked ? Color.brand : Color.secondary)
                    VStack(alignment: .leading) {
                        Text(item.text("title")).foregroundStyle(hidden || locked ? Color.secondary : Color.primary)
                        if locked && !item.text("hint").isEmpty {
                            Text(item.text("hint")).font(.footnote).foregroundStyle(.secondary)
                        }
                    }
                    Spacer(minLength: 0)
                }
                .contentShape(Rectangle())   // die ganze Zeile antippbar
            }
            .buttonStyle(.plain)
            // Nicht ausgegraut: der Grund für die Sperre muss lesbar bleiben.
            .accessibilityHint(locked ? item.text("hint") : "")
            .accessibilityAddTraits(checked ? .isSelected : [])
            if editing {
                let custom = item.flag("custom")
                Button(custom ? tr("Löschen") : hidden ? tr("Einblenden") : tr("Ausblenden")) {
                    if custom { model.changeChecklist("remove", ["id": id]) }
                    else { model.changeChecklist("item", ["id": id, "hidden": !hidden]) }
                }
                .buttonStyle(.borderless)
            }
        }
        .frame(minHeight: 36)
    }
}
