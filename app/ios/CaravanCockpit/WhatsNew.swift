import SwiftUI

/// Einmal je Version beim ersten Start. Bei jeder neuen Version die Listen anpassen
/// (und dieselben in android/.../WhatsNew.java).
struct WhatsNewView: View {
    static var version: String { Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "" }

    private static let new = [
        tr("App auf Deutsch, Englisch und Niederländisch, je nach Sprache des Handys"),
        tr("Demo-Modus zum Ansehen der App ohne Display"),
        tr("Alle Einstellungen des Displays direkt in der App, unter Setup nach Themen; die Weboberfläche brauchst du nur noch für Updates"),
        tr("Eigene Anzeige für den Temperaturfühler am Display"),
        tr("Verlauf als CSV und Sicherung der Einstellungen speichern"),
    ]
    private static let fixed = [
        tr("Der zweite Temperaturfühler heißt jetzt wie am Display: Innen 2 oder Vorzelt"),
            tr("Victron: nicht mehr „Offline“, wenn er nur nicht lädt; die PV-Spannung nennt, dass sie das Kabel braucht"),
    ]

    let done: () -> Void

    var body: some View {
        NavigationStack {
            List {
                section(tr("Neu"), Self.new)
                section(tr("Behoben"), Self.fixed)
            }
            .navigationTitle(tr("Neu in Version {0}", Self.version))
            .navigationBarTitleDisplayMode(.inline)
            .safeAreaInset(edge: .bottom) {
                Button(action: done) { Text(tr("Verstanden")).frame(maxWidth: .infinity) }
                    .buttonStyle(.borderedProminent)
                    .tint(Color.brandFill)
                    .controlSize(.large)
                    .padding()
                    .background(.bar)
            }
        }
        // Nur der Knopf schliesst.
        .interactiveDismissDisabled()
    }

    @ViewBuilder
    private func section(_ title: String, _ lines: [String]) -> some View {
        if !lines.isEmpty {
            Section(title) { ForEach(lines, id: \.self) { Text($0) } }
        }
    }
}
