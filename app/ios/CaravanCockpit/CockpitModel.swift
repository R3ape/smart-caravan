import NetworkExtension
import Security
import SwiftUI
import WebKit

/// Verbindet mit dem Display, zuerst ueber Bluetooth, sonst ueber dessen WLAN, und liest die Werte.
/// Einstellungen und Funkupdate laufen ueber die Weboberflaeche und brauchen das WLAN.
@MainActor
final class CockpitModel: NSObject, ObservableObject {
    static let host = "192.168.4.1"
    static let start = URL(string: "http://\(host)/")!

    @Published var status: String? = "Kopple dein iPhone per Bluetooth mit dem Display. Ohne Bluetooth geht es auch über das WLAN."
    /// Wie status, nur fuer die Weboberflaeche, die immer ueber das WLAN laeuft.
    @Published var webStatus: String?
    @Published var showPairing = false
    @Published var paired = Keychain.read("ble") != nil
    @Published var overBluetooth = false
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

    struct Notice: Identifiable {
        let id = UUID()
        let title: String
        let text: String
    }

    var afterLogin: (() -> Void)?
    private var poller: Task<Void, Never>?
    private var disabled: Set<String> = []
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
        if paired || hasNetwork { connect() }
        poll()
        Task { await checkUpdatesDaily() }
    }

    /// Nach einem App-Wechsel nur neu verbinden, wenn gerade nichts angezeigt wird.
    func resume() {
        if status != nil && !showSetup && !showPairing && (paired || hasNetwork) { connect() }
        Task { await checkUpdatesDaily() }
    }

    /// Im Hintergrund den Platz am Display freigeben; dort passen nur zwei Handys.
    func pause() {
        guard ble != nil else { return }
        disconnect()
        status = "Verbindung pausiert."
    }

    func save(ssid: String, password: String) {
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
        guard paired || hasNetwork else { return }
        if connecting { return }
        disconnect()
        connecting = true
        let current = attempt
        Task {
            var problem: String?
            if let key = Keychain.read("ble") {
                status = "Suche dein Display über Bluetooth …"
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
                        notice = Notice(title: "Neu koppeln", text: "Das Display kennt dieses iPhone nicht mehr.")
                    }
                    problem = "Anmeldung fehlgeschlagen (Fehler \(reply.status))."
                } catch {
                    problem = error.localizedDescription
                }
                guard current == attempt else { return }
                next.close()
                ble = nil
            }
            if hasNetwork {
                status = "Verbinde mit „\(ssid)“ …"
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
            status = "Keine Verbindung zum Display.\n\n"
                + (problem ?? "Ist es eingeschaltet und das WLAN-Passwort richtig?")
        }
    }

    private func newLink() -> PhoneBle {
        let link = PhoneBle()
        link.onLost = { [weak self, weak link] in
            guard let self, let link, self.ble === link else { return }
            self.disconnect()
            self.status = "Verbindung verloren. Neuer Versuch in wenigen Sekunden."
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
        Task { await readInstalled() }
    }

    /// Koppelt mit dem sechsstelligen Code, den das Display zeigt.
    func pair(_ code: String) async throws {
        disconnect()
        let current = attempt
        let next = newLink()
        ble = next
        status = "Koppeln läuft …"
        do {
            let id = try await next.connect(to: nil)
            let reply = try await next.call("POST", "/ble/pair", body: Self.encode(["code": code]))
            let answer = (try? JSONSerialization.jsonObject(with: reply.body)) as? [String: Any]
            guard reply.status == 200, let key = answer?["key"] as? String else {
                throw Problem(errorDescription: reply.status == 403 ? "Der Code ist falsch."
                    : reply.status == 409 ? "Am Display ist kein Kopplungsfenster offen."
                    : reply.status == 429 ? "Zu viele Fehlversuche. Öffne die Kopplung am Display neu."
                    : "Das Display antwortet mit Fehler \(reply.status)")
            }
            Keychain.write("ble", key)
            UserDefaults.standard.set(id.uuidString, forKey: "ble.id")
            paired = true
            guard current == attempt else { return }
            useBluetooth()
        } catch {
            if current == attempt {
                disconnect()
                status = "Nicht gekoppelt.\n\n\(error.localizedDescription)"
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
            status = "Die Kopplung ist entfernt."
            if hasNetwork { connect() }
        }
    }

    // MARK: Weboberflaeche

    /// Laeuft ueber das WLAN; eine Bluetooth-Verbindung fuer die Werte bleibt daneben bestehen.
    func openWeb() {
        showWeb = true
        webStatus = "Verbinde mit dem Caravan-WLAN …"
        Task {
            let problem = await joinIfNeeded()
            if await reachable() {
                webStatus = nil
                if webView.url == nil { webView.load(URLRequest(url: Self.start)) } else { webView.reload() }
            } else {
                webStatus = "Die Weboberfläche braucht das WLAN des Displays.\n\n"
                    + (problem ?? "Wähle es unter Einstellungen → WLAN und tippe dann auf „Neu laden“.")
            }
        }
    }

    private func joinIfNeeded() async -> String? {
        if await reachable() { return nil }
        guard hasNetwork else { return "Wähle das WLAN unter Einstellungen → WLAN." }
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
        updates = try await Updates.check(display: installedDisplay, sensor: installedSensor)
        UserDefaults.standard.set(Date(), forKey: "updates.checked")
    }

    /// Hoechstens einmal am Tag von selbst; Fehler zeigt nur die Suche von Hand.
    private func checkUpdatesDaily() async {
        let last = UserDefaults.standard.object(forKey: "updates.checked") as? Date
        guard installedDisplay != nil, updates.isEmpty,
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
            return "Automatisch verbinden ging nicht. Wähle „\(ssid)“ unter Einstellungen → WLAN "
                + "und tippe dann auf „Erneut verbinden“.\n(\(error.localizedDescription))"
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
                        if round % 10 == 0 { self.disabled = try await self.disabledModules() }
                        round += 1
                        var json = try await self.json("/api/telemetry")
                        var valid = json["valid"] as? [String: Any] ?? [:]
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
    private func disabledModules() async throws -> Set<String> {
        let names = ["Innentemperatur": "inside", "Außentemperatur": "outside", "Vorzelttemperatur": "awning",
                     "Frischwassertank": "water", "Wasserwaage": "level", "JBD-BMS": "battery",
                     "Victron Solar": "solar", "Landstrom": "shore", "Gas": "gas"]
        let modules = try await json("/api/status")["modules"] as? [[String: Any]] ?? []
        return Set(modules.filter { $0["state"] as? String == "Deaktiviert" }
            .compactMap { names[$0["name"] as? String ?? ""] })
    }

    struct Problem: LocalizedError {
        let errorDescription: String?
        var unauthorized = false
    }

    func json(_ path: String, method: String = "GET", password: String? = nil) async throws -> [String: Any] {
        if overBluetooth, let ble {
            let reply = try await ble.call(method, path, body: method == "POST" ? "{}" : nil)
            guard reply.status == 200 else {
                throw Problem(errorDescription: reply.status == 401
                    ? "Dieses iPhone ist am Display nicht mehr angemeldet. Kopple es neu."
                    : "Das Display antwortet mit Fehler \(reply.status)", unauthorized: reply.status == 401)
            }
            return try JSONSerialization.jsonObject(with: reply.body) as? [String: Any] ?? [:]
        }
        var request = URLRequest(url: URL(string: "http://\(Self.host)\(path)")!)
        request.httpMethod = method
        if let password {
            let login = Data("admin:\(password)".utf8).base64EncodedString()
            request.setValue("Basic \(login)", forHTTPHeaderField: "Authorization")
        }
        if method == "POST" {
            request.setValue("application/json", forHTTPHeaderField: "Content-Type")
            request.httpBody = Data("{}".utf8)
        }
        let (data, response) = try await session.data(for: request)
        switch (response as? HTTPURLResponse)?.statusCode {
        case 200: break
        case 401: throw Problem(errorDescription: "Passwort falsch oder kurz gesperrt", unauthorized: true)
        case 403: throw Problem(errorDescription: "Das Display lehnt ab. Ist dort ein Passwort für die Einstellungen gesetzt?")
        case let code: throw Problem(errorDescription: "Das Display antwortet mit Fehler \(code ?? 0)")
        }
        return try JSONSerialization.jsonObject(with: data) as? [String: Any] ?? [:]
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
    func secured(_ path: String, method: String = "GET") async throws -> [String: Any] {
        do {
            return try await json(path, method: method, password: Keychain.read("admin") ?? "")
        } catch let problem as Problem where problem.unauthorized {
            if !overBluetooth { logOut() }
            throw problem
        }
    }

    func send(_ path: String, done: String) {
        Task {
            do {
                _ = try await secured(path, method: "POST")
                notice = Notice(title: done, text: "")
            } catch {
                notice = Notice(title: "Hat nicht geklappt", text: error.localizedDescription)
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
        webStatus = "Die Seite ist nicht erreichbar.\n\(error.localizedDescription)"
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
        let alert = UIAlertController(title: "Einstellungen entsperren",
                                      message: "Passwort, das am Display gesetzt wurde", preferredStyle: .alert)
        alert.addTextField { $0.text = "admin"; $0.autocapitalizationType = .none }
        alert.addTextField { $0.isSecureTextEntry = true; $0.placeholder = "Passwort" }
        func answer(remember: Bool) {
            let user = alert.textFields?[0].text ?? ""
            let password = alert.textFields?[1].text ?? ""
            if remember { Keychain.write("admin", password); self.loggedIn = true }
            completionHandler(.useCredential, URLCredential(user: user, password: password, persistence: .forSession))
        }
        alert.addAction(UIAlertAction(title: "Anmelden", style: .default) { _ in answer(remember: false) })
        alert.addAction(UIAlertAction(title: "Anmelden und merken", style: .default) { _ in answer(remember: true) })
        alert.addAction(UIAlertAction(title: "Abbrechen", style: .cancel) { [weak self] _ in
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
        alert.addAction(UIAlertAction(title: "OK", style: .default) { _ in completionHandler() })
        if !present(alert) { completionHandler() }
    }

    func webView(_ webView: WKWebView, runJavaScriptConfirmPanelWithMessage message: String,
                 initiatedByFrame frame: WKFrameInfo, completionHandler: @escaping @MainActor (Bool) -> Void) {
        let alert = UIAlertController(title: nil, message: message, preferredStyle: .alert)
        alert.addAction(UIAlertAction(title: "Abbrechen", style: .cancel) { _ in completionHandler(false) })
        alert.addAction(UIAlertAction(title: "OK", style: .default) { _ in completionHandler(true) })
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
        alert.addAction(UIAlertAction(title: "Abbrechen", style: .cancel) { _ in completionHandler(nil) })
        alert.addAction(UIAlertAction(title: "OK", style: .default) { _ in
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
