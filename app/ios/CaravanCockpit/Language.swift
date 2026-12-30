import Foundation

/// Sprache der App: folgt dem iPhone (Deutsch, Niederländisch, sonst Englisch).
/// Schlüssel ist der deutsche Text; lang.json teilen sich beide Apps.
enum Language {
    static let code: String = {
        let code = String((Locale.preferredLanguages.first ?? "en").prefix(2))
        return code == "de" || code == "nl" ? code : "en"
    }()

    /// Für Zahlen und Datum: Komma auf Deutsch und Niederländisch, Punkt auf Englisch.
    static let locale = Locale(identifier: code == "de" ? "de_DE" : code == "nl" ? "nl_NL" : "en_GB")

    static let timePattern = code == "de" ? "dd.MM.yyyy HH:mm" : code == "nl" ? "dd-MM-yyyy HH:mm" : "dd/MM/yyyy HH:mm"
    /// Trennzeichen der CSV-Datei, passend zum Excel der Sprache.
    static let column = code == "en" ? "," : ";"
    static let decimal = code == "en" ? "." : ","

    static let table: [String: [String]] = Bundle.main.url(forResource: "lang", withExtension: "json")
        .flatMap { try? Data(contentsOf: $0) }
        .flatMap { try? JSONDecoder().decode([String: [String]].self, from: $0) } ?? [:]
}

/// Übersetzt und setzt {0}, {1} ein. Unbekannte Texte bleiben, wie sie sind.
func tr(_ german: String, _ values: Any...) -> String {
    var text = german
    if Language.code != "de", let row = Language.table[german] { text = row[Language.code == "nl" ? 1 : 0] }
    for (index, value) in values.enumerated() {
        text = text.replacingOccurrences(of: "{\(index)}", with: "\(value)")
    }
    return text
}
