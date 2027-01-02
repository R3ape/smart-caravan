import SwiftUI

/// Einmal je Version beim ersten Start. Bei jeder neuen Version die Listen anpassen
/// (und dieselben in android/.../WhatsNew.java).
struct WhatsNewView: View {
    static var version: String { Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "" }

    private static let new = [
        tr("Ladesteuerung: Profile, Abfahrt, Vollladung und Einrichtung der Shellys"),
        tr("Klima-Automatik einstellen und einschalten"),
        tr("Beides als Karten in der Übersicht, ab Cockpit 2.7.0"),
        tr("Beim Urlaubsstart wird der Strompreis abgefragt"),
    ]
    private static let fixed: [String] = []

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
