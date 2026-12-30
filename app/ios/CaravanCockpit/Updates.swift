import Foundation

/// Versionsvergleich und Release-Abfrage wie in der Android-App (Versions.java, Updates.java).
/// Die iPhone-App selbst wird nicht ueber die Releases verteilt, deshalb nur Display und Sensor.
enum Versions {
    static func parts(_ version: String?) -> [Int]? {
        guard let version, version.wholeMatch(of: #/\d{1,5}\.\d{1,5}\.\d{1,5}/#) != nil else { return nil }
        return version.split(separator: ".").compactMap { Int($0) }
    }

    /// true nur, wenn beide bekannt sind und "latest" hoeher ist.
    static func newer(_ latest: String?, than installed: String?) -> Bool {
        guard let a = parts(latest), let b = parts(installed) else { return false }
        return b.lexicographicallyPrecedes(a)
    }

    /// Ab 2.1.0 versteht das Display eine Datei mit beiden Firmwares.
    static func useBundle(_ bundle: String, installedDisplay: String?) -> Bool {
        newer(bundle, than: installedDisplay) && !newer("2.1.0", than: installedDisplay)
    }

    /// Art ("display", "sensor", "bundle") und Version zu einem Dateinamen aus einem Release.
    static func package(_ file: String) -> (kind: String, version: String)? {
        let pattern = #/Caravan(Display-Cockpit|Cockpit|Sensor|Update)-(\d{1,5}\.\d{1,5}\.\d{1,5})\.scu/#
        guard let match = file.wholeMatch(of: pattern) else { return nil }
        let kind = match.1 == "Sensor" ? "sensor" : match.1 == "Update" ? "bundle" : "display"
        return (kind, String(match.2))
    }
}

struct FirmwarePackage: Identifiable, Equatable {
    let kind: String
    let version: String
    let file: String
    let url: URL
    var id: String { file }
    var label: String {
        tr(kind == "sensor" ? tr("Sensor {0}") : kind == "bundle" ? tr("Display und Sensor (eine Datei) {0}") : tr("Display {0}"), version)
    }
}

enum Updates {
    private static let releases = URL(string: "https://api.github.com/repos/R3ape/smart-caravan/releases?per_page=100")!
    private static let downloads = "https://github.com/R3ape/smart-caravan/releases/download/"

    struct Failure: LocalizedError {
        let errorDescription: String?
    }

    static func select(_ releases: [[String: Any]], display: String?, sensor: String?) -> [FirmwarePackage] {
        var newest: [String: FirmwarePackage] = [:]
        for release in releases where release["draft"] as? Bool != true && release["prerelease"] as? Bool != true {
            for asset in release["assets"] as? [[String: Any]] ?? [] {
                guard let file = asset["name"] as? String, let parsed = Versions.package(file),
                      let address = asset["browser_download_url"] as? String, address.hasPrefix(downloads),
                      let url = URL(string: address) else { continue }
                let installed = newest[parsed.kind]?.version ?? (parsed.kind == "sensor" ? sensor : display)
                if Versions.newer(parsed.version, than: installed) {
                    newest[parsed.kind] = FirmwarePackage(kind: parsed.kind, version: parsed.version, file: file, url: url)
                }
            }
        }
        if let bundle = newest["bundle"], Versions.useBundle(bundle.version, installedDisplay: display) {
            newest["display"] = nil
            newest["sensor"] = nil
        } else {
            newest["bundle"] = nil
        }
        return newest.values.sorted { $0.kind < $1.kind }
    }

    static func check(display: String?, sensor: String?) async throws -> [FirmwarePackage] {
        var request = URLRequest(url: releases, timeoutInterval: 20)
        request.setValue("CaravanCockpit-App", forHTTPHeaderField: "User-Agent")
        let (data, response) = try await URLSession.shared.data(for: request)
        let code = (response as? HTTPURLResponse)?.statusCode ?? 0
        guard code == 200, let list = try JSONSerialization.jsonObject(with: data) as? [[String: Any]] else {
            throw Failure(errorDescription: tr("GitHub antwortet gerade nicht (Code {0}).", code))
        }
        return select(list, display: display, sensor: sensor)
    }

    /// Legt die Datei voruebergehend ab; gesichert wird sie ueber "Teilen" in der App Dateien.
    static func download(_ package: FirmwarePackage) async throws -> URL {
        let (temporary, response) = try await URLSession.shared.download(from: package.url)
        let size = (try? temporary.resourceValues(forKeys: [.fileSizeKey]).fileSize) ?? 0
        guard (response as? HTTPURLResponse)?.statusCode == 200, size > 0, size <= 16 * 1024 * 1024,
              response.expectedContentLength < 0 || Int(response.expectedContentLength) == size else {
            throw Failure(errorDescription: tr("Die Datei ist unvollständig."))
        }
        let target = FileManager.default.temporaryDirectory.appendingPathComponent(package.file)
        try? FileManager.default.removeItem(at: target)
        try FileManager.default.moveItem(at: temporary, to: target)
        return target
    }
}
