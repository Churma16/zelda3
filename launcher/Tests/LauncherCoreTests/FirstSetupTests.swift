import Foundation
import Testing
@testable import LauncherCore

private let repo = URL(filePath: #filePath)
    .deletingLastPathComponent().deletingLastPathComponent()
    .deletingLastPathComponent().deletingLastPathComponent()

/// The setup of an app with no launcher screens (the iPad app).
@Suite("Setup without the launcher")
struct FirstSetupTests {
    /// A new game folder that holds only the shipped `zelda3.ini`.
    private func makeFolder() throws -> GameInstall {
        let folder = FileManager.default.temporaryDirectory.appending(path: "zelda3-setup-\(UUID().uuidString)", directoryHint: .isDirectory)
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        try FileManager.default.copyItem(at: repo.appending(path: "zelda3.ini"), to: folder.appending(path: "zelda3.ini"))
        return GameInstall(folder: folder)
    }

    private func exists(_ url: URL) -> Bool { FileManager.default.fileExists(atPath: url.path(percentEncoded: false)) }

    @Test func aWrongRomChangesNothing() throws {
        let install = try makeFolder()
        defer { try? FileManager.default.removeItem(at: install.folder) }
        let other = install.folder.appending(path: "other.sfc")
        try Data("hello".utf8).write(to: other)
        guard case .wrongVersion = try install.install(rom: other) else {
            Issue.record("expected wrongVersion")
            return
        }
        #expect(try install.install(rom: install.folder.appending(path: "missing.sfc")) == .unreadable)
        #expect(!exists(install.folder.appending(path: "zelda3.sfc")))
        #expect(!exists(install.userIni))
    }

    @Test func writesTheFirstSettingsOnce() throws {
        let install = try makeFolder()
        defer { try? FileManager.default.removeItem(at: install.folder) }
        try install.writeFirstSettings()
        let text = try String(contentsOf: install.userIni, encoding: .utf8)
        let written = IniDocument(text: text)
        func value(_ setting: Setting) -> String {
            written.value(section: setting.section.rawValue, key: setting.key) ?? setting.builtInDefault
        }
        #expect(Preset.current(value) == .modern)
        #expect(value(SettingsSchema.setting(.graphics, "Fullscreen")) == "1")
        // The file is the template with values changed: the comments and the CRLF line ends stay.
        let template = try String(contentsOf: install.templateIni, encoding: .utf8)
        #expect(text.components(separatedBy: "\r\n").count == template.components(separatedBy: "\r\n").count)

        // A settings file that is there stays as it is.
        try "[General]\r\nAutosave = 0\r\n".write(to: install.userIni, atomically: true, encoding: .utf8)
        try install.writeFirstSettings()
        #expect(try String(contentsOf: install.userIni, encoding: .utf8) == "[General]\r\nAutosave = 0\r\n")
    }

    /// The Apple TV: tvOS empties the game's folder.
    @Test func theSettingsComeBackAfterTheFolderIsEmptied() throws {
        let install = try makeFolder()
        defer { try? FileManager.default.removeItem(at: install.folder) }
        let suite = "zelda3-test-\(UUID().uuidString)"
        let defaults = try #require(UserDefaults(suiteName: suite))
        defer { defaults.removePersistentDomain(forName: suite) }

        // The first start: there is nothing to bring back.
        install.keepSettings(in: defaults)
        #expect(!exists(install.userIni))

        let settings = "[Graphics]\r\nLinkGraphics = sprites/a.zspr\r\n"
        try settings.write(to: install.userIni, atomically: true, encoding: .utf8)
        install.keepSettings(in: defaults)
        try FileManager.default.removeItem(at: install.userIni)
        install.keepSettings(in: defaults)
        try install.writeFirstSettings()
        #expect(try String(contentsOf: install.userIni, encoding: .utf8) == settings)

        // The file wins while it is there.
        let newer = "[General]\r\nAutosave = 0\r\n"
        try newer.write(to: install.userIni, atomically: true, encoding: .utf8)
        install.keepSettings(in: defaults)
        try FileManager.default.removeItem(at: install.userIni)
        install.keepSettings(in: defaults)
        #expect(try String(contentsOf: install.userIni, encoding: .utf8) == newer)
    }

    /// Runs only where the repo has the player's own ROM.
    @Test(.enabled(if: FileManager.default.fileExists(atPath: repo.appending(path: "zelda3.sfc").path(percentEncoded: false))))
    func installsTheRom() throws {
        let install = try makeFolder()
        defer { try? FileManager.default.removeItem(at: install.folder) }
        // A file with the ROM's name that is not the ROM is replaced.
        try Data("hello".utf8).write(to: install.folder.appending(path: "zelda3.sfc"))
        #expect(try install.install(rom: repo.appending(path: "zelda3.sfc")) == .valid)
        #expect(RomCheck.check(install.folder.appending(path: "zelda3.sfc")) == .valid)
        #expect(exists(install.userIni))
    }
}
