import SwiftUI

/// Einmal je Version beim ersten Start. Bei jeder neuen Version die Listen anpassen
/// (und dieselben in android/.../WhatsNew.java).
struct WhatsNewView: View {
    static var version: String { Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "" }

    private static let new = [
        "Demo-Modus zum Ansehen der App ohne Display",
        "Alle Einstellungen des Displays direkt in der App, unter Setup nach Themen; die Weboberfläche brauchst du nur noch für Updates",
        "Eigene Anzeige für den Temperaturfühler am Display",
        "Verlauf als CSV und Sicherung der Einstellungen speichern",
    ]
    private static let fixed = [
        "Der zweite Temperaturfühler heißt jetzt wie am Display: Innen 2 oder Vorzelt",
            "Victron: nicht mehr „Offline“, wenn er nur nicht lädt; die PV-Spannung nennt, dass sie das Kabel braucht",
    ]

    let done: () -> Void

    var body: some View {
        NavigationStack {
            List {
                section("Neu", Self.new)
                section("Behoben", Self.fixed)
            }
            .navigationTitle("Neu in Version \(Self.version)")
            .navigationBarTitleDisplayMode(.inline)
            .safeAreaInset(edge: .bottom) {
                Button(action: done) { Text("Verstanden").frame(maxWidth: .infinity) }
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
