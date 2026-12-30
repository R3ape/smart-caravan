import NetworkExtension
import Security
import SwiftUI
import WebKit

/// Verbindet mit dem Display, zuerst ueber Bluetooth, sonst ueber dessen WLAN, und liest die Werte.
/// Nur das Funkupdate laeuft ueber die Weboberflaeche und braucht das WLAN.
@MainActor
final class CockpitModel: NSObject, ObservableObject {
    static let host = "192.168.4.1"
    static let start = URL(string: "http://\(host)/")!

    @Published var status: String? = tr("Kopple dein iPhone per Bluetooth mit dem Display. Ohne Bluetooth geht es auch über das WLAN.")
    /// Wie status, nur fuer die Weboberflaeche, die immer ueber das WLAN laeuft.
    @Published var webStatus: String?
    @Published var showPairing = false
    @Published var paired = Keychain.read("ble") != nil
    @Published var overBluetooth = false
    /// Demo-Modus: erfundene Werte statt eines Displays.
    @Published var demo = UserDefaults.standard.bool(forKey: "demo")
    private var display = DemoDisplay()
    private var demoAwning = 1
    @Published var updates: [FirmwarePackage] = []
    private var ble: PhoneBle?
    /// Verwirft Ergebnisse ueberholter Verbindungsversuche.
    private var attempt = 0
    @Published var showSetup = false
    @Published var showWeb = false
    /// Zuletzt empfangene Werte; nil, solange nichts da ist.
    @Published var telemetry: Telemetry?
    @Published var offline = false
    @Published var loggedIn = Keychain.read("admin") != nil
    @Published var showLogin = false
    @Published var notice: Notice?
    /// Wie der zweite Temperaturfuehler am Display heisst: 0 "Innen 2", 1 "Vorzelt".
    @Published var awningLabel = UserDefaults.standard.integer(forKey: "awning_label") {
        didSet { UserDefaults.standard.set(awningLabel, forKey: "awning_label") }
    }
    var awningName: String { (demo ? demoAwning : awningLabel) == 1 ? tr("Vorzelt") : tr("Innen 2") }

    /// Uebernimmt den Namen des zweiten Fuehlers; die Demo aendert den gemerkten nicht.
    func setAwning(_ value: Int) {
        if demo {
            objectWillChange.send()
            demoAwning = value
        } else if value != awningLabel {
            awningLabel = value
        }
    }

    func setDemo(_ on: Bool) {
        guard demo != on else { return }
        disconnect()
        demo = on
        UserDefaults.standard.set(on, forKey: "demo")
        display = DemoDisplay()
        demoAwning = 1
        disabled = []
        victron = nil
        updates = []
        offline = false
        if on {
            enterDemo()
        } else if paired || hasNetwork {
            connect()
        } else {
            status = tr("Kopple dein iPhone per Bluetooth mit dem Display. Ohne Bluetooth geht es auch über das WLAN.")
        }
    }

    private func enterDemo() {
        loggedIn = true
        status = nil
    }

    struct Notice: Identifiable {
        let id = UUID()
        let title: String
        let text: String
    }

    var afterLogin: (() -> Void)?
    private var poller: Task<Void, Never>?
    private var disabled: Set<String> = []
    /// Zustand des Victron-Reglers aus /api/status, nil solange unbekannt.
    private var victron: String?
    private let session: URLSession = {
        let configuration = URLSessionConfiguration.ephemeral
        configuration.allowsCellularAccess = false
        configuration.requestCachePolicy = .reloadIgnoringLocalCacheData
        configuration.timeoutIntervalForRequest = 6
        return URLSession(configuration: configuration)
    }()

    let webView: WKWebView
    private var connecting = false
    var busy: Bool { connecting }

    var ssid: String { UserDefaults.standard.string(forKey: "ssid") ?? "CaravanCockpit" }
    var hasNetwork: Bool { UserDefaults.standard.string(forKey: "ssid") != nil }
    var password: String { Keychain.read("wlan") ?? "" }
    var savedPassword: Bool { Keychain.read("admin") != nil }
    var installedDisplay: String? { UserDefaults.standard.string(forKey: "fw.display") }
    var installedSensor: String? { UserDefaults.standard.string(forKey: "fw.sensor") }

    override init() {
        let configuration = WKWebViewConfiguration()
        // iOS kennt die Endung .scu nicht und wuerde die Datei in der Auswahl
        // ausgrauen. Die Pruefung macht ohnehin das Display (Signatur).
        configuration.userContentController.addUserScript(WKUserScript(
            source: "document.querySelectorAll('input[type=file]').forEach(function(e){e.removeAttribute('accept')})",
            injectionTime: .atDocumentEnd,
            forMainFrameOnly: true))
        webView = WKWebView(frame: .zero, configuration: configuration)
        super.init()
        webView.navigationDelegate = self
        webView.uiDelegate = self
        webView.allowsBackForwardNavigationGestures = true
    }

    func start() {
        if demo { enterDemo() } else if paired || hasNetwork { connect() }
        poll()
        Task { await checkUpdatesDaily() }
    }

    /// Nach einem App-Wechsel nur neu verbinden, wenn gerade nichts angezeigt wird.
    func resume() {
        if !demo && status != nil && !showSetup && !showPairing && (paired || hasNetwork) { connect() }
        Task { await checkUpdatesDaily() }
    }

    /// Im Hintergrund den Platz am Display freigeben; dort passen nur zwei Handys.
    func pause() {
        guard ble != nil else { return }
        disconnect()
        status = tr("Verbindung pausiert.")
    }

    func save(ssid: String, password: String) {
        setDemo(false)
        UserDefaults.standard.set(ssid, forKey: "ssid")
        Keychain.write("wlan", password)
        if showWeb { openWeb() } else if !overBluetooth { connect() }
    }

    func reload() {
        if webStatus != nil || webView.url == nil {
            openWeb()
        } else {
            webView.reload()
        }
    }

    private func disconnect() {
        attempt += 1
        ble?.close()
        ble = nil
        overBluetooth = false
        loggedIn = savedPassword
        telemetry = nil
        connecting = false
    }

    /// Gekoppelt zuerst ueber Bluetooth; das WLAN ist die Notloesung.
    func connect() {
        if demo { return }
        guard paired || hasNetwork else { return }
        if connecting { return }
        disconnect()
        connecting = true
        let current = attempt
        Task {
            var problem: String?
            if let key = Keychain.read("ble") {
                status = tr("Suche dein Display über Bluetooth …")
                let next = newLink()
                ble = next
                do {
                    let id = UserDefaults.standard.string(forKey: "ble.id").flatMap(UUID.init)
                    _ = try await next.connect(to: id)
                    let reply = try await next.call("POST", "/ble/auth", body: Self.encode(["key": key]))
                    guard current == attempt else { return }
                    if reply.status == 200 {
                        useBluetooth()
                        return
                    }
                    if reply.status == 401 {
                        forgetKey()
                        notice = Notice(title: tr("Neu koppeln"), text: tr("Das Display kennt dieses iPhone nicht mehr."))
                    }
                    problem = tr("Anmeldung fehlgeschlagen (Fehler {0}).", reply.status)
                } catch {
                    problem = error.localizedDescription
                }
                guard current == attempt else { return }
                next.close()
                ble = nil
            }
            if hasNetwork {
                status = tr("Verbinde mit „{0}“ …", ssid)
                problem = await joinIfNeeded() ?? problem
                if await reachable() {
                    guard current == attempt else { return }
                    connecting = false
                    status = nil
                    offline = false
                    await readInstalled()
                    return
                }
            }
            guard current == attempt else { return }
            connecting = false
            status = tr("Keine Verbindung zum Display.") + "\n\n"
                + (problem ?? tr("Ist es eingeschaltet und das WLAN-Passwort richtig?"))
        }
    }

    private func newLink() -> PhoneBle {
        let link = PhoneBle()
        link.onLost = { [weak self, weak link] in
            guard let self, let link, self.ble === link else { return }
            self.disconnect()
            self.status = tr("Verbindung verloren. Neuer Versuch in wenigen Sekunden.")
            Task {
                try? await Task.sleep(for: .seconds(8))
                if self.status != nil, self.ble == nil { self.connect() }
            }
        }
        return link
    }

    private func useBluetooth() {
        connecting = false
        overBluetooth = true
        loggedIn = true   // ein gekoppeltes iPhone braucht kein Webpasswort
        status = nil
        offline = false
        Task {
            // Das Display hat ohne Internet keine richtige Uhr; aeltere Firmware lehnt das ab.
            _ = try? await request("/api/time", method: "PUT", body: ["epoch": Int(Date().timeIntervalSince1970)])
            await readInstalled()
        }
    }

    /// Koppelt mit dem sechsstelligen Code, den das Display zeigt.
    func pair(_ code: String) async throws {
        setDemo(false)
        disconnect()
        let current = attempt
        let next = newLink()
        ble = next
        status = tr("Koppeln läuft …")
        do {
            let id = try await next.connect(to: nil)
            let reply = try await next.call("POST", "/ble/pair", body: Self.encode(["code": code]))
            let answer = (try? JSONSerialization.jsonObject(with: reply.body)) as? [String: Any]
            guard reply.status == 200, let key = answer?["key"] as? String else {
                throw Problem(errorDescription: reply.status == 403 ? tr("Der Code ist falsch.")
                    : reply.status == 409 ? tr("Am Display ist kein Kopplungsfenster offen.")
                    : reply.status == 429 ? tr("Zu viele Fehlversuche. Öffne die Kopplung am Display neu.")
                    : tr("Das Display antwortet mit Fehler {0}", reply.status))
            }
            Keychain.write("ble", key)
            UserDefaults.standard.set(id.uuidString, forKey: "ble.id")
            paired = true
            guard current == attempt else { return }
            useBluetooth()
        } catch {
            if current == attempt {
                disconnect()
                status = tr("Nicht gekoppelt.") + "\n\n\(error.localizedDescription)"
            }
            throw error
        }
    }

    private func forgetKey() {
        Keychain.delete("ble")
        UserDefaults.standard.removeObject(forKey: "ble.id")
        paired = false
    }

    func unpair() {
        Task {
            _ = try? await ble?.call("POST", "/ble/unpair", body: "{}")
            disconnect()
            forgetKey()
            status = tr("Die Kopplung ist entfernt.")
            if hasNetwork { connect() }
        }
    }

    // MARK: Weboberflaeche

    /// Laeuft ueber das WLAN; eine Bluetooth-Verbindung fuer die Werte bleibt daneben bestehen.
    func openWeb() {
        if demo {
            notice = Notice(title: tr("Funkupdate"), text: tr("In der Demo gibt es kein Display, das aktualisiert werden kann."))
            return
        }
        showWeb = true
        webStatus = tr("Verbinde mit dem Caravan-WLAN …")
        Task {
            let problem = await joinIfNeeded()
            if await reachable() {
                webStatus = nil
                if webView.url == nil { webView.load(URLRequest(url: Self.start)) } else { webView.reload() }
            } else {
                webStatus = tr("Die Weboberfläche braucht das WLAN des Displays.") + "\n\n"
                    + (problem ?? tr("Wähle es unter Einstellungen → WLAN und tippe dann auf „Neu laden“."))
            }
        }
    }

    private func joinIfNeeded() async -> String? {
        if await reachable() { return nil }
        guard hasNetwork else { return tr("Wähle das WLAN unter Einstellungen → WLAN.") }
        let problem = await joinWifi()
        // Nach dem Beitritt braucht das Handy kurz fuer seine Adresse.
        var tries = 0
        while tries < 6, await !reachable() {
            tries += 1
            try? await Task.sleep(for: .seconds(1))
        }
        return problem
    }

    // MARK: Updates

    /// Welche Versionen laufen auf Display und Sensor?
    private func readInstalled() async {
        guard let system = try? await json("/api/system") else { return }
        for (key, field) in [("fw.display", "firmware"), ("fw.sensor", "sensor_firmware")] {
            if let value = system[field] as? String, Versions.parts(value) != nil {
                UserDefaults.standard.set(value, forKey: key)
            }
        }
    }

    func checkUpdates() async throws {
        if demo { throw Problem(errorDescription: tr("In der Demo wird nicht nach Updates gesucht.")) }
        updates = try await Updates.check(display: installedDisplay, sensor: installedSensor)
        UserDefaults.standard.set(Date(), forKey: "updates.checked")
    }

    /// Hoechstens einmal am Tag von selbst; Fehler zeigt nur die Suche von Hand.
    private func checkUpdatesDaily() async {
        let last = UserDefaults.standard.object(forKey: "updates.checked") as? Date
        guard !demo, installedDisplay != nil, updates.isEmpty,
              last == nil || Date().timeIntervalSince(last!) > 24 * 3600 else { return }
        try? await checkUpdates()
    }

    private static func encode(_ object: [String: String]) -> String {
        String(decoding: (try? JSONSerialization.data(withJSONObject: object)) ?? Data(), as: UTF8.self)
    }

    private func reachable() async -> Bool {
        var request = URLRequest(url: Self.start, cachePolicy: .reloadIgnoringLocalCacheData, timeoutInterval: 2.5)
        request.allowsCellularAccess = false
        let response = try? await URLSession.shared.data(for: request).1
        return (response as? HTTPURLResponse)?.statusCode == 200
    }

    /// Liefert bei Misserfolg einen Hinweis. Braucht die Berechtigung
    /// "Hotspot Configuration" (nur mit bezahltem Apple-Entwicklerkonto).
    private func joinWifi() async -> String? {
        let configuration = NEHotspotConfiguration(ssid: ssid, passphrase: password, isWEP: false)
        configuration.joinOnce = false
        do {
            try await NEHotspotConfigurationManager.shared.apply(configuration)
            return nil
        } catch let error as NSError {
            if error.domain == NEHotspotConfigurationErrorDomain,
               error.code == NEHotspotConfigurationError.alreadyAssociated.rawValue {
                return nil
            }
            return tr("Automatisch verbinden ging nicht. Wähle „{0}“ unter Einstellungen → WLAN und tippe dann auf „Erneut verbinden“.", ssid) + "\n(\(error.localizedDescription))"
        }
    }

    // MARK: Werte

    /// Fragt alle zwei Sekunden nach, solange die App verbunden ist.
    private func poll() {
        guard poller == nil else { return }
        poller = Task { [weak self] in
            var round = 0
            var failures = 0
            while !Task.isCancelled {
                guard let self else { return }
                if self.status == nil, UIApplication.shared.applicationState == .active {
                    do {
                        if round % 5 == 0 {
                            (self.disabled, self.victron) = try await self.moduleStates()
                            if self.loggedIn, let label = try? await self.request("/api/config")["awning_label"] as? Int {
                                self.setAwning(label)
                            }
                        }
                        round += 1
                        var json = try await self.json("/api/telemetry")
                        var valid = json["valid"] as? [String: Any] ?? [:]
                        // Ob die Solarwerte aktuell sind, entscheidet der Modulzustand, nicht die Ladephase.
                        if let state = self.victron, valid["solar"] != nil {
                            valid["solar"] = (valid["link"] as? Bool ?? true)
                                && state != "Offline" && state != "Ungültig"
                        }
                        self.disabled.forEach { valid[$0] = nil }
                        json["valid"] = valid
                        failures = 0
                        self.telemetry = Telemetry(json: json)
                    } catch {
                        failures += 1
                    }
                    self.offline = failures >= 3
                }
                try? await Task.sleep(for: .seconds(2))
            }
        }
    }

    /// /api/status nennt die Module mit ihren deutschen Namen.
    private func moduleStates() async throws -> (Set<String>, String?) {
        let names = ["Innentemperatur": "inside", "Außentemperatur": "outside", "Vorzelttemperatur": "awning",
                     "Frischwassertank": "water", "Wasserwaage": "level", "JBD-BMS": "battery",
                     "Victron Solar": "solar", "Landstrom": "shore", tr("Gas"): "gas"]
        let modules = try await json("/api/status")["modules"] as? [[String: Any]] ?? []
        let disabled = Set(modules.filter { $0["state"] as? String == "Deaktiviert" }
            .compactMap { names[$0["name"] as? String ?? ""] })
        let victron = modules.first { $0["name"] as? String == "Victron Solar" }?["state"] as? String
        return (disabled, victron)
    }

    struct Problem: LocalizedError {
        let errorDescription: String?
        var unauthorized = false
    }

    func json(_ path: String, method: String = "GET", body: [String: Any]? = nil,
              password: String? = nil) async throws -> [String: Any] {
        if demo {
            guard let answer = display.answer(method, path, body ?? [:]) else {
                throw Problem(errorDescription: Self.explain(404))
            }
            return answer
        }
        let payload = method == "GET" ? nil : try JSONSerialization.data(withJSONObject: body ?? [:])
        if overBluetooth, let ble {
            let reply = try await ble.call(method, path, body: payload.map { String(decoding: $0, as: UTF8.self) })
            guard reply.status == 200 || reply.status == 202 else {
                throw Problem(errorDescription: reply.status == 401
                    ? tr("Dieses iPhone ist am Display nicht mehr angemeldet. Kopple es neu.")
                    : Self.explain(reply.status), unauthorized: reply.status == 401)
            }
            return try JSONSerialization.jsonObject(with: reply.body) as? [String: Any] ?? [:]
        }
        var request = URLRequest(url: URL(string: "http://\(Self.host)\(path)")!)
        request.httpMethod = method
        if let password {
            let login = Data("admin:\(password)".utf8).base64EncodedString()
            request.setValue("Basic \(login)", forHTTPHeaderField: "Authorization")
        }
        if let payload {
            request.setValue("application/json", forHTTPHeaderField: "Content-Type")
            request.httpBody = payload
        }
        let (data, response) = try await session.data(for: request)
        switch (response as? HTTPURLResponse)?.statusCode {
        case 200, 202: break
        case 401: throw Problem(errorDescription: tr("Passwort falsch oder kurz gesperrt"), unauthorized: true)
        case let code: throw Problem(errorDescription: Self.explain(code ?? 0))
        }
        return try JSONSerialization.jsonObject(with: data) as? [String: Any] ?? [:]
    }

    private static func explain(_ status: Int) -> String {
        switch status {
        case 400, 422: return tr("Das Display nimmt diesen Wert nicht an.")
        case 403: return tr("Das Display lehnt ab. Ist dort ein Passwort für die Einstellungen gesetzt, und läuft die neueste Firmware?")
        case 404: return tr("Das kennt diese Display-Firmware noch nicht.")
        case 502: return tr("Die Sensor-Box oder der Sensor ist gerade nicht erreichbar.")
        default: return tr("Das Display antwortet mit Fehler {0}", status)
        }
    }

    // MARK: Anmeldung

    /// Fuehrt etwas aus, wofuer das Display eine Anmeldung verlangt.
    func withLogin(_ action: @escaping () -> Void) {
        if loggedIn {
            action()
        } else {
            afterLogin = action
            showLogin = true
        }
    }

    /// Jede geschuetzte Seite taugt zum Pruefen; diese aendert nichts.
    func logIn(_ secret: String) async throws {
        _ = try await json("/api/config", password: secret)
        Keychain.write("admin", secret)
        loggedIn = true
    }

    func logOut() {
        Keychain.delete("admin")
        loggedIn = false
    }

    /// Geschuetzter Abruf mit dem gemerkten Passwort.
    func request(_ path: String, method: String = "GET", body: [String: Any]? = nil) async throws -> [String: Any] {
        do {
            return try await json(path, method: method, body: body, password: Keychain.read("admin") ?? "")
        } catch let problem as Problem where problem.unauthorized {
            if !overBluetooth { logOut() }
            throw problem
        }
    }

    func send(_ path: String, done: String) {
        Task {
            do {
                _ = try await request(path, method: "POST")
                notice = Notice(title: done, text: "")
            } catch {
                notice = Notice(title: tr("Hat nicht geklappt"), text: error.localizedDescription)
            }
        }
    }

    // MARK: Dialoge

    private func present(_ alert: UIAlertController) -> Bool {
        let scene = UIApplication.shared.connectedScenes.first as? UIWindowScene
        var controller = scene?.keyWindow?.rootViewController
        while let next = controller?.presentedViewController { controller = next }
        guard let controller else { return false }
        controller.present(alert, animated: true)
        return true
    }
}

// MARK: - Navigation und Anmeldung

extension CockpitModel: WKNavigationDelegate {
    func webView(_ webView: WKWebView, decidePolicyFor action: WKNavigationAction) async -> WKNavigationActionPolicy {
        action.request.url?.host == Self.host ? .allow : .cancel
    }

    func webView(_ webView: WKWebView, didFailProvisionalNavigation navigation: WKNavigation!, withError error: Error) {
        if (error as NSError).code == NSURLErrorCancelled { return }
        webStatus = tr("Die Seite ist nicht erreichbar.") + "\n\(error.localizedDescription)"
    }

    func webView(_ webView: WKWebView, didReceive challenge: URLAuthenticationChallenge,
                 completionHandler: @escaping @MainActor (URLSession.AuthChallengeDisposition, URLCredential?) -> Void) {
        guard challenge.protectionSpace.authenticationMethod == NSURLAuthenticationMethodHTTPBasic,
              challenge.protectionSpace.host == Self.host else {
            completionHandler(.performDefaultHandling, nil)
            return
        }
        if challenge.previousFailureCount == 0, let saved = Keychain.read("admin") {
            completionHandler(.useCredential, URLCredential(user: "admin", password: saved, persistence: .forSession))
            return
        }
        let alert = UIAlertController(title: tr("Einstellungen entsperren"),
                                      message: tr("Passwort, das am Display gesetzt wurde"), preferredStyle: .alert)
        alert.addTextField { $0.text = "admin"; $0.autocapitalizationType = .none }
        alert.addTextField { $0.isSecureTextEntry = true; $0.placeholder = tr("Passwort") }
        func answer(remember: Bool) {
            let user = alert.textFields?[0].text ?? ""
            let password = alert.textFields?[1].text ?? ""
            if remember { Keychain.write("admin", password); self.loggedIn = true }
            completionHandler(.useCredential, URLCredential(user: user, password: password, persistence: .forSession))
        }
        alert.addAction(UIAlertAction(title: tr("Anmelden"), style: .default) { _ in answer(remember: false) })
        alert.addAction(UIAlertAction(title: tr("Anmelden und merken"), style: .default) { _ in answer(remember: true) })
        alert.addAction(UIAlertAction(title: tr("Abbrechen"), style: .cancel) { [weak self] _ in
            completionHandler(.cancelAuthenticationChallenge, nil)
            self?.webView.load(URLRequest(url: Self.start))
        })
        if !present(alert) { completionHandler(.cancelAuthenticationChallenge, nil) }
    }
}

// MARK: - alert(), confirm() und prompt() der Seite (ohne diese liefert confirm() immer "nein")

extension CockpitModel: WKUIDelegate {
    func webView(_ webView: WKWebView, runJavaScriptAlertPanelWithMessage message: String,
                 initiatedByFrame frame: WKFrameInfo, completionHandler: @escaping @MainActor () -> Void) {
        let alert = UIAlertController(title: nil, message: message, preferredStyle: .alert)
        alert.addAction(UIAlertAction(title: tr("OK"), style: .default) { _ in completionHandler() })
        if !present(alert) { completionHandler() }
    }

    func webView(_ webView: WKWebView, runJavaScriptConfirmPanelWithMessage message: String,
                 initiatedByFrame frame: WKFrameInfo, completionHandler: @escaping @MainActor (Bool) -> Void) {
        let alert = UIAlertController(title: nil, message: message, preferredStyle: .alert)
        alert.addAction(UIAlertAction(title: tr("Abbrechen"), style: .cancel) { _ in completionHandler(false) })
        alert.addAction(UIAlertAction(title: tr("OK"), style: .default) { _ in completionHandler(true) })
        if !present(alert) { completionHandler(false) }
    }

    /// Die Seite fragt so das Passwort eines externen WLANs ab.
    func webView(_ webView: WKWebView, runJavaScriptTextInputPanelWithPrompt prompt: String,
                 defaultText: String?, initiatedByFrame frame: WKFrameInfo,
                 completionHandler: @escaping @MainActor (String?) -> Void) {
        let alert = UIAlertController(title: nil, message: prompt, preferredStyle: .alert)
        alert.addTextField {
            $0.text = defaultText
            $0.autocapitalizationType = .none
            $0.autocorrectionType = .no
        }
        alert.addAction(UIAlertAction(title: tr("Abbrechen"), style: .cancel) { _ in completionHandler(nil) })
        alert.addAction(UIAlertAction(title: tr("OK"), style: .default) { _ in
            completionHandler(alert.textFields?.first?.text ?? "")
        })
        if !present(alert) { completionHandler(nil) }
    }
}

// MARK: - Hilfen

struct WebView: UIViewRepresentable {
    let webView: WKWebView
    func makeUIView(context: Context) -> WKWebView { webView }
    func updateUIView(_ view: WKWebView, context: Context) {}
}

/// Passwoerter gehoeren in den Schluesselbund, nicht in die UserDefaults.
enum Keychain {
    private static func query(_ account: String) -> [CFString: Any] {
        [kSecClass: kSecClassGenericPassword,
         kSecAttrService: "de.smartcaravan.cockpit",
         kSecAttrAccount: account]
    }

    static func write(_ account: String, _ value: String) {
        SecItemDelete(query(account) as CFDictionary)
        var item = query(account)
        item[kSecValueData] = Data(value.utf8)
        item[kSecAttrAccessible] = kSecAttrAccessibleWhenUnlockedThisDeviceOnly
        SecItemAdd(item as CFDictionary, nil)
    }

    static func delete(_ account: String) {
        SecItemDelete(query(account) as CFDictionary)
    }

    static func read(_ account: String) -> String? {
        var item = query(account)
        item[kSecReturnData] = true
        var result: CFTypeRef?
        guard SecItemCopyMatching(item as CFDictionary, &result) == errSecSuccess,
              let data = result as? Data else { return nil }
        return String(data: data, encoding: .utf8)
    }
}
