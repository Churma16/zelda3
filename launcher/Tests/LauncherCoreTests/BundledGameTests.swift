import Foundation
import Testing
@testable import LauncherCore

/// The one-app build: the game inside the app's own program, its files in Application Support.
@Suite("One-app build")
struct BundledGameTests {
    /// A fake app with its program (`Contents/MacOS/Zelda3Launcher`, which holds the game)
    /// and `Contents/Resources/zelda3.ini`, in a new temporary folder.
    private func makeApp(withGame: Bool = true) throws -> (app: Bundle, root: URL) {
        let fm = FileManager.default
        let root = fm.temporaryDirectory.appending(path: "zelda3-bundle-\(UUID().uuidString)", directoryHint: .isDirectory)
        let contents = root.appending(path: "Zelda3 Launcher.app/Contents", directoryHint: .isDirectory)
        try fm.createDirectory(at: contents.appending(path: "MacOS"), withIntermediateDirectories: true)
        try fm.createDirectory(at: contents.appending(path: "Resources"), withIntermediateDirectories: true)
        let plist = """
            <?xml version="1.0" encoding="UTF-8"?>
            <plist version="1.0"><dict>
            <key>CFBundleIdentifier</key><string>test.\(UUID().uuidString)</string>
            <key>CFBundleExecutable</key><string>Zelda3Launcher</string>
            </dict></plist>
            """
        try plist.write(to: contents.appending(path: "Info.plist"), atomically: true, encoding: .utf8)
        try "[General]\r\nAutosave = 0\r\n".write(to: contents.appending(path: "Resources/zelda3.ini"), atomically: true, encoding: .utf8)
        if withGame {
            let game = contents.appending(path: "MacOS/Zelda3Launcher")
            try "#!/bin/sh\n".write(to: game, atomically: true, encoding: .utf8)
            try fm.setAttributes([.posixPermissions: 0o755], ofItemAtPath: game.path(percentEncoded: false))
        }
        return (try #require(Bundle(url: root.appending(path: "Zelda3 Launcher.app"))), root)
    }

    @Test func findsTheGameInsideTheApp() throws {
        let (app, root) = try makeApp()
        defer { try? FileManager.default.removeItem(at: root) }
        let folder = root.appending(path: "Support/Zelda3", directoryHint: .isDirectory)
        let install = try #require(GameInstall.bundled(in: app, folder: folder))
        #expect(install.isBundled)
        #expect(install.binary.lastPathComponent == "Zelda3Launcher")
        #expect(install.arguments == ["--game"])
        #expect(install.binary.path(percentEncoded: false).contains(".app/Contents/MacOS/"))
        #expect(install.templateIni == folder.standardizedFileURL.appending(path: "zelda3.ini"))
        #expect(!GameInstall(folder: folder).isBundled)
        #expect(GameInstall(folder: folder).arguments.isEmpty)
    }

    @Test func anAppWithoutTheGameIsNotBundled() throws {
        let (app, root) = try makeApp(withGame: false)
        defer { try? FileManager.default.removeItem(at: root) }
        #expect(GameInstall.bundled(in: app) == nil)
    }

    @Test func prepareMakesTheFolderAndKeepsTheTemplateCurrent() throws {
        let (app, root) = try makeApp()
        defer { try? FileManager.default.removeItem(at: root) }
        let folder = root.appending(path: "Support/Zelda3", directoryHint: .isDirectory)
        let install = try #require(GameInstall.bundled(in: app, folder: folder))
        let shipped = try Data(contentsOf: try #require(install.bundledIni))

        try install.prepare()
        #expect(try Data(contentsOf: install.templateIni) == shipped)
        var isFolder: ObjCBool = false
        #expect(FileManager.default.fileExists(atPath: install.saves.path(percentEncoded: false), isDirectory: &isFolder))
        #expect(isFolder.boolValue)

        // A template from an older app is replaced. Your settings file is not touched.
        try "old".write(to: install.templateIni, atomically: true, encoding: .utf8)
        try "[General]\r\nAutosave = 1\r\n".write(to: install.userIni, atomically: true, encoding: .utf8)
        try install.prepare()
        #expect(try Data(contentsOf: install.templateIni) == shipped)
        #expect(try String(contentsOf: install.userIni, encoding: .utf8) == "[General]\r\nAutosave = 1\r\n")
    }

    @Test func aSourceFolderAboveTheAppWinsOverTheGameInside() throws {
        let (app, root) = try makeApp()
        defer { try? FileManager.default.removeItem(at: root) }
        let bundled = try #require(GameInstall.bundled(in: app, folder: root.appending(path: "Support")))
        let executable = app.bundleURL.appending(path: "Contents/MacOS/Zelda3Launcher")

        // No game folder above the app: the game inside it wins over a remembered folder.
        let repo = URL(filePath: #filePath).deletingLastPathComponent().deletingLastPathComponent()
            .deletingLastPathComponent().deletingLastPathComponent()
        let found = try #require(GameInstall.locate(from: executable, remembered: repo.path(percentEncoded: false), bundled: bundled))
        #expect(found.isBundled)

        // A source folder above the app (the app in launcher/build) wins.
        let inRepo = repo.appending(path: "launcher/build/Zelda3 Launcher.app/Contents/MacOS/Zelda3Launcher")
        let dev = try #require(GameInstall.locate(from: inRepo, remembered: nil, bundled: bundled))
        #expect(!dev.isBundled)
        #expect(dev.folder == repo.standardizedFileURL)
    }
}
