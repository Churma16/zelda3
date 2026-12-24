import CryptoKit
import Foundation

/// Checks that a file is the ROM the game's asset tools accept:
/// "Legend of Zelda, The - A Link to the Past (USA)".
public enum RomCheck: Equatable, Sendable {
    case valid
    case wrongVersion(sha1: String)
    case unreadable

    /// `ZELDA3_SHA1_US` in `assets/util.py`.
    public static let usSHA1 = "6D4F10A8B10E10DBE624CB23CF03B88BB8252973"
    public static let title = "The Legend of Zelda: A Link to the Past (USA)"

    public static func check(_ url: URL) -> RomCheck {
        guard let data = try? Data(contentsOf: url) else { return .unreadable }
        let hash = sha1(of: data)
        return hash == usSHA1 ? .valid : .wrongVersion(sha1: hash)
    }

    /// The SHA-1 without a 512-byte copier header, as `assets/util.py` computes it.
    public static func sha1(of data: Data) -> String {
        let rom = data.count & 0xFFFFF == 0x200 ? data.dropFirst(0x200) : data[...]
        return Insecure.SHA1.hash(data: rom).map { String(format: "%02X", $0) }.joined()
    }
}

extension SettingsSchema {
    public static func setting(_ section: IniSection, _ key: String) -> Setting {
        guard let setting = all.first(where: { $0.section == section && $0.key == key }) else {
            preconditionFailure("No setting \(section.rawValue).\(key) in the schema")
        }
        return setting
    }
}
