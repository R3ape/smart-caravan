import SwiftUI
import UIKit

struct ContentView: View {
    @StateObject private var model = CockpitModel()
    @Environment(\.scenePhase) private var phase

    var body: some View {
        NavigationStack {
            ZStack {
                WebView(webView: model.webView)
                    .ignoresSafeArea(edges: .bottom)
                if let text = model.status {
                    statusView(text)
                }
            }
            .navigationTitle("Caravan Cockpit")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .topBarLeading) {
                    Button("Zurück") { model.webView.goBack() }
                }
                ToolbarItemGroup(placement: .topBarTrailing) {
                    Button("Neu laden") { model.reload() }
                    Button("WLAN") { model.showSetup = true }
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
        VStack(spacing: 20) {
            Text(text).multilineTextAlignment(.center)
            Button("Erneut verbinden") { model.connect() }
                .buttonStyle(.borderedProminent)
        }
        .padding(32)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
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
                Section("WLAN des Displays") {
                    TextField("WLAN-Name", text: $ssid)
                        .textInputAutocapitalization(.never)
                        .autocorrectionDisabled()
                    SecureField("WLAN-Passwort", text: $password)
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
