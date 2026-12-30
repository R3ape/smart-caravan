import Foundation

/// Handy-Protokoll ueber Bluetooth (docs/HANDY-PROTOKOLL.md, Version 1): Rahmen und Antworten.
/// Ohne CoreBluetooth, damit es sich am Rechner pruefen laesst.
struct PhoneReply {
    let status: Int
    let body: Data
}

enum PhoneProto {
    static let start: UInt8 = 0x80
    static let end: UInt8 = 0x40

    /// Nutzbytes je Rahmen: 3 Byte ATT-Kopf und 2 Byte Rahmenkopf gehen von der MTU ab.
    static func frameData(mtu: Int) -> Int { min(mtu > 3 ? mtu - 3 : 20, 244) - 2 }

    static func request(_ method: String, _ path: String, _ body: String?) -> Data {
        var text = "\(method) \(path)"
        if let body, !body.isEmpty { text += "\n" + body }
        return Data(text.utf8)
    }

    static func frames(id: UInt8, payload: Data, mtu: Int) -> [Data] {
        let per = frameData(mtu: mtu)
        let bytes = [UInt8](payload)
        var out: [Data] = []
        var position = 0
        repeat {
            let count = min(per, bytes.count - position)
            var flags: UInt8 = position == 0 ? start : 0
            if position + count >= bytes.count { flags |= end }
            out.append(Data([flags, id] + bytes[position..<position + count]))
            position += count
        } while position < bytes.count
        return out
    }

    /// Setzt die Antwort zur Anfrage mit dieser Kennung zusammen.
    struct Assembler {
        let id: UInt8
        private var data: [UInt8]?

        init(id: UInt8) { self.id = id }

        mutating func feed(_ frame: Data) -> PhoneReply? {
            let bytes = [UInt8](frame)
            guard bytes.count >= 2, bytes[1] == id else { return nil }
            if bytes[0] & PhoneProto.start != 0 { data = [] }
            guard data != nil else { return nil }
            data! += bytes.dropFirst(2)
            guard data!.count <= 24576 + 2 else { data = nil; return nil }
            guard bytes[0] & PhoneProto.end != 0, let all = data, all.count >= 2 else { return nil }
            data = nil
            return PhoneReply(status: Int(all[0]) << 8 | Int(all[1]), body: Data(all.dropFirst(2)))
        }
    }
}
