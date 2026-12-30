import SwiftUI
import UIKit

struct ContentView: View {
    @StateObject private var model = CockpitModel()
    @Environment(\.scenePhase) private var phase
    @State private var tab = 0
    @AppStorage("seen") private var seen = ""
    @State private var showNews = false

    var body: some View {
        TabView(selection: $tab) {
            screen(tr("Mein Caravan")) { OverviewScreen(model: model) { tab = 1 } }
                .tabItem { Label(tr("Übersicht"), systemImage: "house") }.tag(0)
            screen(tr("Wasserwaage")) { LevelScreen(model: model) }
                .tabItem { Label(tr("Waage"), systemImage: "level") }.tag(1)
            screen(tr("Energie")) { EnergyScreen(model: model) }
                .tabItem { Label(tr("Energie"), systemImage: "bolt") }.tag(2)
            screen(tr("Verlauf")) { HistoryScreen(model: model) }
                .tabItem { Label(tr("Verlauf"), systemImage: "chart.xyaxis.line") }.tag(3)
            // Das Setup ist auch ohne Display nutzbar.
            NavigationStack {
                SettingsScreen(model: model).navigationTitle(tr("Setup"))
            }
            .tabItem { Label(tr("Setup"), systemImage: "slider.horizontal.3") }.tag(4)
            .badge(model.updates.count)
        }
        .tint(Color.brand)
        // Ueber der Weboberflaeche zeigt diese das Blatt selbst.
        .sheet(isPresented: Binding(get: { model.showSetup && !model.showWeb },
                                    set: { model.showSetup = $0 })) { SetupView(model: model) }
        .sheet(isPresented: $model.showLogin) { LoginView(model: model) }
        .sheet(isPresented: $model.showPairing) { PairingView(model: model) }
        .sheet(isPresented: $showNews) {
            WhatsNewView {
                seen = WhatsNewView.version
                showNews = false
            }
        }
        .alert(item: $model.notice) { notice in
            Alert(title: Text(notice.title), message: notice.text.isEmpty ? nil : Text(notice.text))
        }
        .onAppear {
            // Die Waage wird beim Ausrichten beobachtet.
            UIApplication.shared.isIdleTimerDisabled = true
            model.start()
            showNews = seen != WhatsNewView.version
        }
        .onChange(of: phase) { _, newPhase in
            if newPhase == .active { model.resume() }
            if newPhase == .background { model.pause() }
            // Ein laufendes Funkupdate darf nicht an der Bildschirmsperre haengen.
            UIApplication.shared.isIdleTimerDisabled = newPhase == .active
        }
    }

    private func screen(_ title: String, @ViewBuilder content: () -> some View) -> some View {
        NavigationStack {
            ScrollView {
                VStack(spacing: 12) {
                    if model.demo {
                        Text(tr("Demo-Modus: Alle Werte sind erfunden."))
                            .font(.footnote.weight(.semibold))
                            .foregroundStyle(Color.warn)
                            .frame(maxWidth: .infinity, alignment: .leading)
                    }
                    if model.offline {
                        Text(tr("Keine Antwort vom Display. Die Werte sind veraltet."))
                            .font(.footnote.weight(.semibold))
                            .foregroundStyle(Color.warn)
                            .frame(maxWidth: .infinity, alignment: .leading)
                    }
                    content()
                }
                .padding(.horizontal)
                .padding(.bottom, 24)
            }
            .background(Color(.systemGroupedBackground))
            .navigationTitle(title)
            .overlay {
                if let text = model.status { ConnectionView(model: model, text: text) }
            }
        }
    }
}

struct ConnectionView: View {
    @ObservedObject var model: CockpitModel
    let text: String
    var web = false

    private var working: Bool { web ? text.hasPrefix(tr("Verbinde")) : model.busy }
    private var known: Bool { web || model.paired || model.hasNetwork }

    var body: some View {
        ContentUnavailableView {
            Label(working ? tr("Verbinde") : known ? tr("Nicht verbunden") : tr("Willkommen"),
                  systemImage: working ? "dot.radiowaves.left.and.right" : known ? "wifi.slash"
                      : "dot.radiowaves.left.and.right")
        } description: {
            Text(text)
        } actions: {
            if working {
                ProgressView()
            } else {
                if known {
                    prominent(tr("Erneut verbinden")) { if web { model.openWeb() } else { model.connect() } }
                } else {
                    prominent(tr("Mit Bluetooth koppeln")) { model.showPairing = true }
                }
                Button(model.hasNetwork ? tr("Anderes WLAN wählen") : tr("WLAN einrichten")) { model.showSetup = true }
                if known && !web && !model.paired {
                    Button(tr("Mit Bluetooth koppeln")) { model.showPairing = true }
                }
                if !web { Button(tr("Demo ansehen")) { model.setDemo(true) } }
            }
        }
        .background(Color(.systemBackground))
    }

    private func prominent(_ title: String, action: @escaping () -> Void) -> some View {
        Button(title, action: action)
            .buttonStyle(.borderedProminent)
            .tint(Color.brandFill)
            .controlSize(.large)
    }
}

struct PairingView: View {
    @ObservedObject var model: CockpitModel
    @Environment(\.dismiss) private var dismiss
    @State private var code = ""
    @State private var problem: String?
    @State private var working = false

    var body: some View {
        NavigationStack {
            Form {
                Section {
                    TextField(tr("Code vom Display"), text: $code)
                        .keyboardType(.numberPad)
                        .textContentType(.oneTimeCode)
                } footer: {
                    Text(problem ?? tr("Am Display: Einstellungen → WLAN und Handy → Koppeln. Der Code gilt 2 Minuten."))
                        .foregroundStyle(problem == nil ? Color.secondary : Color.red)
                }
                Section {
                    Button(working ? tr("Koppeln läuft …") : tr("Koppeln"), action: submit)
                        .disabled(code.count != 6 || working)
                }
            }
            .navigationTitle(tr("Handy koppeln"))
            .navigationBarTitleDisplayMode(.inline)
            .toolbar { Button(tr("Abbrechen")) { dismiss() } }
        }
        .presentationDetents([.medium, .large])
    }

    private func submit() {
        working = true
        problem = nil
        Task {
            do {
                try await model.pair(code)
                dismiss()
            } catch {
                problem = error.localizedDescription
            }
            working = false
        }
    }
}

struct LoginView: View {
    @ObservedObject var model: CockpitModel
    @Environment(\.dismiss) private var dismiss
    @State private var password = ""
    @State private var problem: String?
    @State private var working = false

    var body: some View {
        NavigationStack {
            Form {
                Section {
                    SecureField(tr("Passwort"), text: $password)
                        .textContentType(.password)
                        .onSubmit(submit)
                } footer: {
                    Text(problem ?? tr("Das Passwort für die Einstellungen, das am Display gesetzt wurde."))
                        .foregroundStyle(problem == nil ? Color.secondary : Color.red)
                }
                Section {
                    Button(tr("Anmelden"), action: submit)
                        .disabled(password.isEmpty || working)
                }
            }
            .navigationTitle(tr("Anmelden"))
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                Button(tr("Abbrechen")) { dismiss() }
            }
        }
        .presentationDetents([.medium, .large])
    }

    private func submit() {
        guard !password.isEmpty, !working else { return }
        working = true
        Task {
            do {
                try await model.logIn(password)
                dismiss()
                model.afterLogin?()
            } catch {
                problem = error.localizedDescription
            }
            working = false
        }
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
                    TextField(tr("WLAN-Name"), text: $ssid)
                        .textInputAutocapitalization(.never)
                        .autocorrectionDisabled()
                    SecureField(tr("WLAN-Passwort"), text: $password)
                } header: {
                    Text(tr("WLAN des Displays"))
                } footer: {
                    Text(tr("Das WLAN-Passwort hat mindestens 8 Zeichen."))
                }
                Section {
                    Button(tr("Speichern und verbinden")) {
                        model.save(ssid: ssid.trimmingCharacters(in: .whitespaces), password: password)
                        dismiss()
                    }
                    .disabled(ssid.trimmingCharacters(in: .whitespaces).isEmpty
                              || !(8...63).contains(password.count))
                }
            }
            .navigationTitle(tr("Caravan-WLAN"))
            .toolbar {
                Button(tr("Abbrechen")) { dismiss() }
            }
        }
        .onAppear {
            ssid = model.ssid
            password = model.password
        }
    }
}
