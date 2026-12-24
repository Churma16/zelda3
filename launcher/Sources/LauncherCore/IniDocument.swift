import Foundation

/// A zelda3 `.ini` file that keeps every line, comment and blank line.
///
/// It reads keys the same way the game does (`src/config.c`):
/// a `#` anywhere starts a comment, keys and section names ignore case,
/// and the last assignment of a key wins.
/// Edits change only the line that holds the value, so a saved file stays
/// readable next to the original `zelda3.ini`.
public struct IniDocument: Equatable, Sendable {
    public private(set) var lines: [String]
    private let endsWithNewline: Bool
    /// `"\r"` when the file uses Windows line endings (the shipped `zelda3.ini` does),
    /// so added lines match the rest of the file.
    private let carriageReturn: String

    public init(text: String) {
        var parts = text.components(separatedBy: "\n")
        // Check the byte: in Swift "\r\n" is one Character, so hasSuffix("\n") is false for CRLF text.
        endsWithNewline = text.utf8.last == UInt8(ascii: "\n")
        if endsWithNewline { parts.removeLast() }
        lines = parts
        let crlf = parts.filter { $0.hasSuffix("\r") }.count
        carriageReturn = crlf * 2 > parts.count ? "\r" : ""
    }

    public var text: String {
        lines.joined(separator: "\n") + (endsWithNewline || lines.isEmpty ? "\n" : "")
    }

    // MARK: Reading

    /// The value of the last active `key = value` line in `section`, or nil.
    public func value(section: String, key: String) -> String? {
        guard let index = activeLines(section: section, key: key).last else { return nil }
        return Self.parse(lines[index]).value
    }

    /// True when the file has a `[section]` header.
    public func hasSection(_ section: String) -> Bool {
        lines.contains { Self.parse($0).section?.caseInsensitiveCompare(section) == .orderedSame }
    }

    // MARK: Writing

    /// Sets `key` in `section`.
    ///
    /// - A key that exists gets its value replaced in place.
    /// - A key that is only commented out (`# Language = de`) is uncommented.
    /// - Otherwise the key goes after the last key of the section, and the
    ///   section is added at the end of the file if it is missing.
    /// - `nil` comments the key out. The game treats some empty values as
    ///   errors (it tries to load an empty `LinkGraphics`), so an unset optional
    ///   key must not stay as an empty assignment.
    public mutating func setValue(_ newValue: String?, section: String, key: String) {
        let value = newValue.map(Self.sanitize)
        let active = activeLines(section: section, key: key)

        if let last = active.last {
            if let value {
                lines[last] = Self.replacingValue(in: lines[last], with: value)
            } else {
                for index in active { lines[index] = "#" + lines[index] }
            }
            return
        }
        guard let value else { return }

        let newLine = "\(key) = \(value)" + carriageReturn
        if let commented = commentedLine(section: section, key: key) {
            lines[commented] = newLine
            return
        }
        if let range = sectionRange(section) {
            let insertAt = lastContentLine(in: range).map { $0 + 1 } ?? range.lowerBound + 1
            lines.insert(newLine, at: insertAt)
        } else {
            if let last = lines.last, !last.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty {
                lines.append(carriageReturn)
            }
            lines.append("[\(section)]" + carriageReturn)
            lines.append(newLine)
        }
    }

    // MARK: Line parsing

    struct ParsedLine {
        var section: String?
        var key: String?
        var value: String?
    }

    /// Splits a line like the game's `NextLineStripComments` and `SplitKeyValue`.
    static func parse(_ line: String) -> ParsedLine {
        var content = Substring(line)
        if let hash = content.firstIndex(of: "#") { content = content[..<hash] }
        let stripped = content.trimmingCharacters(in: .whitespacesAndNewlines)
        if stripped.isEmpty { return ParsedLine() }
        if stripped.hasPrefix("[") {
            return ParsedLine(section: String(stripped.dropFirst().prefix { $0 != "]" }))
        }
        if stripped.hasPrefix("!") { return ParsedLine() }
        guard let equals = stripped.firstIndex(of: "=") else { return ParsedLine() }
        let key = stripped[..<equals].trimmingCharacters(in: .whitespaces)
        let value = stripped[stripped.index(after: equals)...].trimmingCharacters(in: .whitespaces)
        return ParsedLine(key: key, value: value)
    }

    /// Values cannot hold `#` (it starts a comment) or line breaks.
    static func sanitize(_ value: String) -> String {
        String(value.filter { $0 != "#" && !$0.isNewline }).trimmingCharacters(in: .whitespaces)
    }

    /// Replaces the value part of `key = value # comment`, keeping the key's
    /// spelling, the spacing after `=` and any trailing comment.
    static func replacingValue(in line: String, with value: String) -> String {
        guard let equals = line.firstIndex(of: "=") else { return line }
        let head = line[...equals]
        let rest = line[line.index(after: equals)...]
        let spacing = rest.prefix { $0 == " " || $0 == "\t" }
        let afterSpacing = rest.dropFirst(spacing.count)
        var comment = ""
        if let hash = afterSpacing.firstIndex(of: "#") {
            comment = " " + String(afterSpacing[hash...])
        }
        let carriageReturn = line.hasSuffix("\r") && !comment.hasSuffix("\r") ? "\r" : ""
        let hadValue = !afterSpacing.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty
        let gap = spacing.isEmpty ? (hadValue ? "" : " ") : String(spacing)
        return String(head) + gap + value + comment + carriageReturn
    }

    // MARK: Line lookup

    private func forEachLine(_ body: (Int, String?, ParsedLine) -> Void) {
        var current: String?
        for (index, line) in lines.enumerated() {
            let parsed = Self.parse(line)
            if let section = parsed.section { current = section }
            body(index, current, parsed)
        }
    }

    private func activeLines(section: String, key: String) -> [Int] {
        var result: [Int] = []
        forEachLine { index, current, parsed in
            guard let current, current.caseInsensitiveCompare(section) == .orderedSame,
                  let lineKey = parsed.key, lineKey.caseInsensitiveCompare(key) == .orderedSame else { return }
            result.append(index)
        }
        return result
    }

    /// The first `# key = value` line in `section`.
    private func commentedLine(section: String, key: String) -> Int? {
        var found: Int?
        forEachLine { index, current, parsed in
            guard found == nil, parsed.section == nil, let current,
                  current.caseInsensitiveCompare(section) == .orderedSame else { return }
            let trimmed = lines[index].trimmingCharacters(in: .whitespaces)
            guard trimmed.hasPrefix("#") else { return }
            let uncommented = String(trimmed.drop { $0 == "#" || $0 == " " || $0 == "\t" })
            if let lineKey = Self.parse(uncommented).key, lineKey.caseInsensitiveCompare(key) == .orderedSame {
                found = index
            }
        }
        return found
    }

    /// The lines of the first `[section]`, from its header to the line before the next header.
    private func sectionRange(_ section: String) -> Range<Int>? {
        guard let start = lines.firstIndex(where: {
            Self.parse($0).section?.caseInsensitiveCompare(section) == .orderedSame
        }) else { return nil }
        let end = lines[(start + 1)...].firstIndex { Self.parse($0).section != nil } ?? lines.endIndex
        return start..<end
    }

    private func lastContentLine(in range: Range<Int>) -> Int? {
        range.dropFirst().last { Self.parse(lines[$0]).key != nil }
    }
}
