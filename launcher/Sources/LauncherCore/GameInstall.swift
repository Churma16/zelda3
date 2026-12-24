import Foundation

/// A zelda3 game folder. It holds `zelda3.ini`, `zelda3_assets.dat`, the saves and
/// your settings, and the game runs with it as its current folder.
///
/// There are two kinds:
/// - A source folder: the repo checkout, where `make` builds the `zelda3` binary.
/// - The one-app build: the game is inside the app's own program, which is the game when
///   its first argument is `--game`. `zelda3.ini` is in `Contents/Resources`, and the
///   game's files live in `~/Library/Application Support/Zelda3`.
public struct GameInstall: Equatable, Sendable {
    public let folder: URL
    /// The game. In a source folder it is `zelda3` in the folder; in the one-app build it is the app's own program.
    public let binary: URL
    /// What `binary` gets before the game's own arguments: `--game` in the one-app build.
    public let arguments: [String]
    public static let gameArgument = "--game"
    /// The one-app build: the app's own `zelda3.ini`, which `prepare()` copies into the folder.
    public let bundledIni: URL?

    public init(folder: URL) {
        self.folder = folder.standardizedFileURL
        binary = self.folder.appending(path: "zelda3")
        arguments = []
        bundledIni = nil
    }

    public init(folder: URL, bundledBinary: URL, bundledIni: URL) {
        self.folder = folder.standardizedFileURL
        binary = bundledBinary.standardizedFileURL
        arguments = [Self.gameArgument]
        self.bundledIni = bundledIni.standardizedFileURL
    }

    /// True when the game ships inside the app, so there is nothing to build.
    public var isBundled: Bool { bundledIni != nil }

    /// Where the one-app build keeps the game's files.
    public static var applicationSupportFolder: URL {
        URL.applicationSupportDirectory.appending(path: "Zelda3", directoryHint: .isDirectory)
    }

    /// The game inside an app: the app's own program and its `zelda3.ini`. Nil when the
    /// bundle has no program or no `zelda3.ini` (the launcher outside an app, `swift run`).
    public static func bundled(in bundle: Bundle, folder: URL = applicationSupportFolder) -> GameInstall? {
        guard let binary = bundle.executableURL,
              FileManager.default.isExecutableFile(atPath: binary.path(percentEncoded: false)),
              let ini = bundle.url(forResource: "zelda3", withExtension: "ini") else { return nil }
        return GameInstall(folder: folder, bundledBinary: binary, bundledIni: ini)
    }

    /// For the one-app build: makes the folder and puts the app's `zelda3.ini` in it,
    /// because the game reads its settings from its current folder. A copy that
    /// differs (from an older app) is replaced; the launcher never writes `zelda3.ini`.
    /// A source folder needs nothing.
    public func prepare() throws {
        guard let bundledIni else { return }
        try FileManager.default.createDirectory(at: saves, withIntermediateDirectories: true)
        let template = try Data(contentsOf: bundledIni)
        if (try? Data(contentsOf: templateIni)) != template {
            try template.write(to: templateIni, options: .atomic)
        }
    }

    /// The default settings that ship with the game. The launcher never writes it.
    public var templateIni: URL { folder.appending(path: "zelda3.ini") }
    /// Your settings. When it exists, the game reads it instead of `zelda3.ini`.
    public var userIni: URL { folder.appending(path: "zelda3.user.ini") }
    public var assets: URL { folder.appending(path: "zelda3_assets.dat") }
    public var saves: URL { folder.appending(path: "saves") }

    public var rom: URL? {
        ["zelda3.sfc", "zelda3.smc"].map { folder.appending(path: $0) }.first {
            FileManager.default.fileExists(atPath: $0.path(percentEncoded: false))
        }
    }

    public static func isGameFolder(_ url: URL) -> Bool {
        let fm = FileManager.default
        let ini = url.appending(path: "zelda3.ini").path(percentEncoded: false)
        let source = url.appending(path: "src/zelda_rtl.c").path(percentEncoded: false)
        let binary = url.appending(path: "zelda3").path(percentEncoded: false)
        return fm.fileExists(atPath: ini) && (fm.fileExists(atPath: source) || fm.isExecutableFile(atPath: binary))
    }

    /// Looks for the game in this order:
    /// 1. the folders above `start` (the app lives in `launcher/build` inside the repo),
    /// 2. the game inside the app (`bundled`),
    /// 3. the folder the person chose before,
    /// 4. `~/code/zelda3`.
    public static func locate(from start: URL?, remembered: String?, bundled: GameInstall? = nil) -> GameInstall? {
        var above: [URL] = []
        if var url = start?.standardizedFileURL {
            for _ in 0..<6 {
                url.deleteLastPathComponent()
                above.append(url)
                if url.path == "/" { break }
            }
        }
        if let found = above.first(where: isGameFolder) { return GameInstall(folder: found) }
        if let bundled { return bundled }
        var others: [URL] = []
        if let remembered { others.append(URL(filePath: remembered, directoryHint: .isDirectory)) }
        others.append(URL.homeDirectory.appending(path: "code/zelda3"))
        return others.first(where: isGameFolder).map(GameInstall.init)
    }

    // MARK: Status

    public struct Status: Equatable, Sendable {
        public var binaryBuilt: Date?
        public var assetsBuilt: Date?
        public var hasRom: Bool
        public var userIniSaved: Date?
        public var saveStateCount: Int

        public var canPlay: Bool { binaryBuilt != nil && assetsBuilt != nil }
    }

    public func status() -> Status {
        let fm = FileManager.default
        func modified(_ url: URL) -> Date? {
            (try? fm.attributesOfItem(atPath: url.path(percentEncoded: false)))?[.modificationDate] as? Date
        }
        let binaryDate = fm.isExecutableFile(atPath: binary.path(percentEncoded: false)) ? modified(binary) : nil
        let saveCount = (try? fm.contentsOfDirectory(atPath: saves.path(percentEncoded: false)))?
            .filter { $0.hasSuffix(".sav") }.count ?? 0
        return Status(binaryBuilt: binaryDate, assetsBuilt: modified(assets), hasRom: rom != nil,
                      userIniSaved: modified(userIni), saveStateCount: saveCount)
    }

    /// Shows a path relative to the game folder when it is inside it.
    public func relativePath(for url: URL) -> String {
        let base = folder.path(percentEncoded: false)
        let path = url.standardizedFileURL.path(percentEncoded: false)
        let prefix = base.hasSuffix("/") ? base : base + "/"
        return path.hasPrefix(prefix) ? String(path.dropFirst(prefix.count)) : path
    }
}
