import NetworkExtension
import Security
import SwiftUI
import WebKit

/// Verbindet mit dem WLAN des Displays und zeigt dessen Weboberflaeche.
@MainActor
final class CockpitModel: NSObject, ObservableObject {
    static let host = "192.168.4.1"
    private static let start = URL(string: "http://\(host)/")!

    @Published var status: String? = "Wähle das WLAN deines Caravan-Displays."
    @Published var showSetup = false

    let webView: WKWebView
    private var connecting = false
    var busy: Bool { connecting }

    var ssid: String { UserDefaults.standard.string(forKey: "ssid") ?? "CaravanCockpit" }
    var hasNetwork: Bool { UserDefaults.standard.string(forKey: "ssid") != nil }
    var password: String { Keychain.read("wlan") ?? "" }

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
        if hasNetwork {
            connect()
        } else {
            showSetup = true
        }
    }

    /// Nach einem App-Wechsel nur neu verbinden, wenn gerade nichts angezeigt wird.
    func resume() {
        if status != nil && !showSetup && hasNetwork { connect() }
    }

    func save(ssid: String, password: String) {
        UserDefaults.standard.set(ssid, forKey: "ssid")
        Keychain.write("wlan", password)
        connect()
    }

    func reload() {
        if webView.url == nil || status != nil {
            connect()
        } else {
            webView.reload()
        }
    }

    func connect() {
        guard hasNetwork else {
            showSetup = true
            return
        }
        if connecting { return }
        connecting = true
        status = "Verbinde mit „\(ssid)“ …"
        Task {
            var problem: String?
            if await !reachable() {
                problem = await joinWifi()
                // Nach dem Beitritt braucht das Handy kurz fuer seine Adresse.
                var tries = 0
                while tries < 6, await !reachable() {
                    tries += 1
                    try? await Task.sleep(for: .seconds(1))
                }
            }
            connecting = false
            if await reachable() {
                status = nil
                webView.load(URLRequest(url: Self.start))
            } else {
                status = "Keine Verbindung zum Display.\n\n"
                    + (problem ?? "Ist es eingeschaltet und das WLAN-Passwort richtig?")
            }
        }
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
        status = "Die Seite ist nicht erreichbar.\n\(error.localizedDescription)"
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
            if remember { Keychain.write("admin", password) }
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

    static func read(_ account: String) -> String? {
        var item = query(account)
        item[kSecReturnData] = true
        var result: CFTypeRef?
        guard SecItemCopyMatching(item as CFDictionary, &result) == errSecSuccess,
              let data = result as? Data else { return nil }
        return String(data: data, encoding: .utf8)
    }
}
