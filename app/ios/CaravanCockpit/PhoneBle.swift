import CoreBluetooth
import Foundation

/// Eine Verbindung zum Display ueber Bluetooth. Braucht kein bezahltes Entwicklerkonto.
@MainActor
final class PhoneBle: NSObject {
    private static let service = CBUUID(string: "5ca7ab20-0001-4b00-8b00-000000000001")
    private static let requestID = CBUUID(string: "5ca7ab20-0002-4b00-8b00-000000000001")
    private static let responseID = CBUUID(string: "5ca7ab20-0003-4b00-8b00-000000000001")

    private static let warningsID = CBUUID(string: "5ca7ab20-0005-4b00-8b00-000000000001")

    var onLost: (() -> Void)?
    /// Läuft bei jeder Warnmeldung des Displays; iOS weckt die App dafür.
    var onWarning: (() -> Void)?
    /// true, sobald die Warnmeldung abonniert ist.
    private(set) var listening = false
    private var warnings: CBCharacteristic?
    private var readingWarnings = false
    private var central: CBCentralManager?
    private var peripheral: CBPeripheral?
    private var request: CBCharacteristic?
    private var response: CBCharacteristic?
    private var wanted: UUID?
    /// Es laeuft immer nur ein Schritt; die Nummer entwertet abgelaufene Fristen.
    private var step: CheckedContinuation<Void, Error>?
    private var stepNumber = 0
    private var assembler: PhoneProto.Assembler?
    private var answer: PhoneReply?
    private var awaitingAnswer = false
    private var busy = false
    private var nextID: UInt8 = 1
    private var ready = false
    private var closed = false

    struct Failure: LocalizedError {
        let errorDescription: String?
    }

    /// Sucht das Display (mit Kennung: nur dieses), verbindet, verschluesselt und abonniert.
    func connect(to identifier: UUID?, patient: Bool = false) async throws -> UUID {
        wanted = identifier
        try await wait(8, tr("Bluetooth ist nicht bereit.")) {
            central = CBCentralManager(delegate: self, queue: .main)
        }
        // Im Hintergrund darf der Verbindungswunsch liegen bleiben, bis das Display wieder da ist;
        // iOS weckt die App dann.
        if patient, let identifier { peripheral = central?.retrievePeripherals(withIdentifiers: [identifier]).first }
        if peripheral == nil {
            try await wait(identifier == nil ? 10 : 7, tr("Kein Display in Reichweite gefunden.")) {
                central?.scanForPeripherals(withServices: [Self.service])
            }
        }
        guard let peripheral else { throw Failure(errorDescription: tr("Kein Display in Reichweite gefunden.")) }
        peripheral.delegate = self
        try await wait(patient ? 86_400 : 12, tr("Das Display nimmt keine Verbindung an.")) { central?.connect(peripheral) }
        try await wait(8, tr("Dienste nicht lesbar.")) { peripheral.discoverServices([Self.service]) }
        guard let found = peripheral.services?.first(where: { $0.uuid == Self.service }) else {
            throw Failure(errorDescription: tr("Dieses Display kennt den Handy-Zugang noch nicht (ab Cockpit 2.2.0)."))
        }
        try await wait(8, tr("Dienste nicht lesbar.")) { peripheral.discoverCharacteristics(nil, for: found) }
        request = found.characteristics?.first { $0.uuid == Self.requestID }
        response = found.characteristics?.first { $0.uuid == Self.responseID }
        warnings = found.characteristics?.first { $0.uuid == Self.warningsID }
        guard request != nil, let response else { throw Failure(errorDescription: tr("Handy-Zugang unvollständig.")) }
        // Das Lesen loest die Kopplung von iOS aus; dafuer zeigt das iPhone einen Dialog.
        try await wait(40, tr("Die Bluetooth-Kopplung wurde nicht bestätigt.")) { peripheral.readValue(for: response) }
        try await wait(8, tr("Antworten ließen sich nicht abonnieren.")) { peripheral.setNotifyValue(true, for: response) }
        ready = true
        return peripheral.identifier
    }

    /// Nach der Anmeldung: Warnmeldung abonnieren und einmal lesen (ab Cockpit 2.3.3).
    /// Bei älterer Firmware bleibt `listening` false, dann muss selbst gefragt werden.
    func listen() async {
        guard ready, !busy, let peripheral, let warnings else { return }
        busy = true
        defer { busy = false }
        do {
            try await wait(8, tr("Antworten ließen sich nicht abonnieren.")) { peripheral.setNotifyValue(true, for: warnings) }
            listening = true
            // Der Wert selbst wird nicht gebraucht: danach wird ohnehin die ganze Liste geholt.
            readingWarnings = true
            defer { readingWarnings = false }
            try await wait(5, tr("Das Display antwortet nicht")) { peripheral.readValue(for: warnings) }
        } catch {
            // Ohne Abonnement wird weiter gefragt.
        }
    }

    /// Anfrage wie an die Weboberflaeche, plus die Befehle unter /ble/.
    func call(_ method: String, _ path: String, body: String? = nil) async throws -> PhoneReply {
        while busy { try await Task.sleep(for: .milliseconds(50)) }
        busy = true
        defer { busy = false }
        var attempt = 0
        while true {
            let reply = try await once(method, path, body)
            // 429 "beschaeftigt": das Display bearbeitet gerade eine andere Anfrage.
            let occupied = reply.status == 429 && String(decoding: reply.body, as: UTF8.self).contains("beschaeftigt")
            if !occupied || attempt >= 10 { return reply }
            attempt += 1
            try await Task.sleep(for: .milliseconds(200))
        }
    }

    private func once(_ method: String, _ path: String, _ body: String?) async throws -> PhoneReply {
        guard ready, let peripheral, let request else { throw Failure(errorDescription: tr("Bluetooth-Verbindung getrennt")) }
        let id = nextID
        nextID = nextID % 255 + 1
        assembler = PhoneProto.Assembler(id: id)
        answer = nil
        // Ohne Antwort passt genau ein Paket (MTU - 3); mit Antwort meldet iOS mehr.
        let mtu = peripheral.maximumWriteValueLength(for: .withoutResponse) + 3
        do {
            for frame in PhoneProto.frames(id: id, payload: PhoneProto.request(method, path, body), mtu: mtu) {
                try await wait(5, tr("Senden fehlgeschlagen")) {
                    peripheral.writeValue(frame, for: request, type: .withResponse)
                }
            }
            if answer == nil {
                awaitingAnswer = true
                defer { awaitingAnswer = false }
                try await wait(15, tr("Das Display antwortet nicht")) {}
            }
        } catch {
            // Nach einer ausgebliebenen Antwort neu aufbauen, wie es die Anleitung verlangt.
            drop()
            throw error
        }
        guard let answer else { throw Failure(errorDescription: tr("Antwort unlesbar")) }
        return answer
    }

    private func wait(_ seconds: Double, _ problem: String, start: () -> Void) async throws {
        if closed { throw Failure(errorDescription: tr("Bluetooth-Verbindung getrennt")) }
        stepNumber += 1
        let number = stepNumber
        try await withCheckedThrowingContinuation { (continuation: CheckedContinuation<Void, Error>) in
            step = continuation
            start()
            Task { [weak self] in
                try? await Task.sleep(for: .seconds(seconds))
                guard let self, self.stepNumber == number else { return }
                self.finish(Failure(errorDescription: problem))
            }
        }
    }

    private func finish(_ error: Error? = nil) {
        let continuation = step
        step = nil
        if let error { continuation?.resume(throwing: error) } else { continuation?.resume() }
    }

    private func drop() {
        guard !closed else { return }
        let was = ready
        close()
        if was { onLost?() }
    }

    /// Gibt den Platz am Display frei.
    func close() {
        closed = true
        ready = false
        listening = false
        central?.stopScan()
        if let peripheral { central?.cancelPeripheralConnection(peripheral) }
        finish(Failure(errorDescription: tr("Bluetooth-Verbindung getrennt")))
    }
}

extension PhoneBle: @preconcurrency CBCentralManagerDelegate {
    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        switch central.state {
        case .poweredOn: finish()
        case .poweredOff: finish(Failure(errorDescription: tr("Bluetooth ist ausgeschaltet."))); drop()
        case .unauthorized: finish(Failure(errorDescription: tr("Erlaube Bluetooth unter Einstellungen → Caravan Cockpit.")))
        case .unsupported: finish(Failure(errorDescription: tr("Dieses Gerät hat kein Bluetooth.")))
        default: break
        }
    }

    func centralManager(_ central: CBCentralManager, didDiscover found: CBPeripheral,
                        advertisementData: [String: Any], rssi: NSNumber) {
        guard peripheral == nil, wanted == nil || found.identifier == wanted else { return }
        peripheral = found
        central.stopScan()
        finish()
    }

    func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) { finish() }

    func centralManager(_ central: CBCentralManager, didFailToConnect peripheral: CBPeripheral, error: Error?) {
        finish(Failure(errorDescription: tr("Das Display nimmt keine Verbindung an.")))
    }

    func centralManager(_ central: CBCentralManager, didDisconnectPeripheral peripheral: CBPeripheral, error: Error?) {
        drop()
    }
}

extension PhoneBle: @preconcurrency CBPeripheralDelegate {
    func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) { finish(error) }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        finish(error)
    }

    func peripheral(_ peripheral: CBPeripheral, didWriteValueFor characteristic: CBCharacteristic, error: Error?) {
        finish(error)
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateNotificationStateFor characteristic: CBCharacteristic,
                    error: Error?) {
        finish(error)
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        if characteristic.uuid == Self.warningsID {
            if readingWarnings {
                readingWarnings = false
                finish(error)
            } else if listening && error == nil {
                onWarning?()
            }
            return
        }
        // Vor dem Abonnieren ist das der Lesezugriff, der die Kopplung ausloest.
        if !ready {
            finish(error.map { _ in Failure(errorDescription:
                tr("Verschlüsselung abgelehnt. Entferne „CaravanDisplay“ unter Einstellungen → Bluetooth.")) })
            return
        }
        guard let value = characteristic.value, let reply = assembler?.feed(value) else { return }
        answer = reply
        if awaitingAnswer { finish() }
    }
}
