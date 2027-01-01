import UserNotifications

/// Meldet Warnungen des Displays am iPhone, jede genau einmal: gemerkt wird je Warnung ihre
/// laufende Nummer (seq) zur Liste (list_id).
@MainActor
final class Alerts: NSObject, UNUserNotificationCenterDelegate {
    static let shared = Alerts()
    var acknowledge: ((String) -> Void)?

    func prepare() {
        let center = UNUserNotificationCenter.current()
        center.delegate = self
        let button = UNNotificationAction(identifier: "ack", title: tr("Quittieren"), options: [.foreground])
        center.setNotificationCategories([UNNotificationCategory(identifier: "warning", actions: [button],
                                                                 intentIdentifiers: [])])
    }

    /// Fragt nur beim ersten Mal; danach ist es ein Ja oder Nein ohne Dialog.
    func ask() async {
        _ = try? await UNUserNotificationCenter.current().requestAuthorization(options: [.alert, .sound])
    }

    func announce(_ list: Answer) async {
        let center = UNUserNotificationCenter.current()
        let store = UserDefaults.standard
        let listID = String(list.int("list_id"))
        var seen = store.string(forKey: "alerts.list") == listID ? store.dictionary(forKey: "alerts.seen") as? [String: Int] ?? [:] : [:]
        let allowed = await center.notificationSettings().authorizationStatus == .authorized
        var open: Set<String> = []
        for warning in list.list("warnings") where !warning.flag("acknowledged") {
            let id = warning.text("id")
            open.insert("warn-" + id)
            let seq = warning.int("seq")
            if seen[id] == seq || !allowed { continue }
            let content = UNMutableNotificationContent()
            content.title = warning.text("title")
            content.body = [warning.text("action"), warning.text("detail")].filter { !$0.isEmpty }.joined(separator: "\n")
            // Ein Hinweis kommt ohne Ton.
            content.sound = warning.int("level", 2) >= 2 ? .default : nil
            content.categoryIdentifier = "warning"
            content.userInfo = ["id": id]
            try? await center.add(UNNotificationRequest(identifier: "warn-" + id, content: content, trigger: nil))
            seen[id] = seq
        }
        store.set(listID, forKey: "alerts.list")
        store.set(seen, forKey: "alerts.seen")
        // Beendete und quittierte Meldungen verschwinden auch aus der Mitteilungszentrale.
        let gone = await center.deliveredNotifications().map(\.request.identifier)
            .filter { $0.hasPrefix("warn-") && !open.contains($0) }
        center.removeDeliveredNotifications(withIdentifiers: gone)
    }

    nonisolated func userNotificationCenter(_ center: UNUserNotificationCenter,
                                            willPresent notification: UNNotification) async -> UNNotificationPresentationOptions {
        [.banner, .list, .sound]
    }

    nonisolated func userNotificationCenter(_ center: UNUserNotificationCenter,
                                            didReceive response: UNNotificationResponse) async {
        guard response.actionIdentifier == "ack",
              let id = response.notification.request.content.userInfo["id"] as? String else { return }
        await MainActor.run { Alerts.shared.acknowledge?(id) }
    }
}
