import SwiftUI
import UIKit

struct ContentView: View {
    @StateObject private var model = CockpitModel()
    @Environment(\.scenePhase) private var phase

    var body: some View {
        NavigationStack {
            ZStack {
                WebView(webView: model.webView)
                if let text = model.status {
                    statusView(text)
                }
            }
            // Die Weboberflaeche bringt ihre eigene Kopfzeile mit.
            .toolbar(.hidden, for: .navigationBar)
            .toolbar {
                ToolbarItemGroup(placement: .bottomBar) {
                    Button("Zurück", systemImage: "chevron.backward") { model.webView.goBack() }
                    Spacer()
                    Button("Neu laden", systemImage: "arrow.clockwise") { model.reload() }
                    Spacer()
                    Button("WLAN", systemImage: "wifi") { model.showSetup = true }
                }
            }
        }
        .sheet(isPresented: $model.showSetup) { SetupView(model: model) }
        .onAppear {
            UIApplication.shared.isIdleTimerDisabled = true
            model.start()
        }
        .onChange(of: phase) { _, newPhase in
            if newPhase == .active { model.resume() }
            // Ein laufendes Funkupdate darf nicht an der Bildschirmsperre haengen.
            UIApplication.shared.isIdleTimerDisabled = newPhase == .active
        }
    }

    private func statusView(_ text: String) -> some View {
        ContentUnavailableView {
            Label(model.busy ? "Verbinde" : model.hasNetwork ? "Nicht verbunden" : "Willkommen",
                  systemImage: model.busy || !model.hasNetwork ? "wifi" : "wifi.slash")
        } description: {
            Text(text)
        } actions: {
            if model.busy {
                ProgressView()
            } else if !model.hasNetwork {
                Button("WLAN einrichten") { model.showSetup = true }
                    .buttonStyle(.borderedProminent)
                    .controlSize(.large)
            } else {
                Button("Erneut verbinden") { model.connect() }
                    .buttonStyle(.borderedProminent)
                    .controlSize(.large)
                Button("Anderes WLAN wählen") { model.showSetup = true }
            }
        }
        .background(Color(.systemBackground))
    }
}

struct SetupView: View {
    @ObservedObject var model: CockpitModel
    @Environment(\.dismiss) private var dismiss
    @State private var ssid = ""
    @State private var password = ""

    var body: some View {
        NavigationStack {
            Form {
                Section {
                    TextField("WLAN-Name", text: $ssid)
                        .textInputAutocapitalization(.never)
                        .autocorrectionDisabled()
                    SecureField("WLAN-Passwort", text: $password)
                } header: {
                    Text("WLAN des Displays")
                } footer: {
                    Text("Das WLAN-Passwort hat mindestens 8 Zeichen.")
                }
                Section {
                    Button("Speichern und verbinden") {
                        model.save(ssid: ssid.trimmingCharacters(in: .whitespaces), password: password)
                        dismiss()
                    }
                    .disabled(ssid.trimmingCharacters(in: .whitespaces).isEmpty
                              || !(8...63).contains(password.count))
                }
            }
            .navigationTitle("Caravan-WLAN")
            .toolbar {
                Button("Abbrechen") { dismiss() }
            }
        }
        .onAppear {
            ssid = model.ssid
            password = model.password
        }
    }
}
