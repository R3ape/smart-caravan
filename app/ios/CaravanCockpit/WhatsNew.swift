import SwiftUI

/// Einmal je Version beim ersten Start. Bei jeder neuen Version die Listen anpassen
/// (und dieselben in android/.../WhatsNew.java).
struct WhatsNewView: View {
    static var version: String { Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "" }

    private static let new = [
        "Eigene Ansichten: Übersicht, Waage, Energie, Verlauf und Setup",
        "Verbindung über Bluetooth, ohne das WLAN zu wechseln (Display ab Cockpit 2.2.0, unter Setup koppeln)",
        "Übersicht als Kacheln, Wohnwagen oder beides",
        "Urlaub mit Kosten, Strom, Wasser und Gas; Verlauf mit Luftdruck (ab Cockpit 2.1.0)",
        "Prüfung auf neue Firmware für Display und Sensor",
    ]
    private static let fixed: [String] = []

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
