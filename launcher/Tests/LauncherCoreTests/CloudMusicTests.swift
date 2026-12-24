import Foundation
import Testing
@testable import LauncherCore

@MainActor @Suite("Custom music")
struct CloudMusicTests {
    private let game = FileManager.default.temporaryDirectory.appending(path: "zelda3-music-\(UUID().uuidString)", directoryHint: .isDirectory)

    /// Makes the files in the game's folder, each with its own name as content.
    private func make(_ names: String...) throws {
        for name in names {
            let file = game.appending(path: name)
            try FileManager.default.createDirectory(at: file.deletingLastPathComponent(), withIntermediateDirectories: true)
            try Data(name.utf8).write(to: file)
        }
    }

    @Test func aPackIsTheTracksAfterThePrefix() throws {
        defer { try? FileManager.default.removeItem(at: game) }
        try make("msu/alttp_msu-1.pcm", "msu/alttp_msu-34.pcm", "msu/alttp_msu-34.opuz", "msu/alttp_msu-x.pcm", "msu/alttp_msu-2.txt", "msu/other-3.pcm")
        let files = MusicFiles(path: "msu/alttp_msu-", in: game)
        #expect(files.all.keys.sorted() == ["1.pcm", "34.opuz", "34.pcm"])
        #expect(files.pack(mode: "true")?.files.keys.sorted() == ["1.pcm", "34.pcm"])
        #expect(files.pack(mode: "deluxe-opuz")?.files.keys.sorted() == ["34.opuz"])
        #expect(MusicFiles(path: "none/x", in: game).pack(mode: "true") == nil)
    }

    @Test func thePrefixCanHaveNoFolderOrAFullPathOrNoName() throws {
        defer { try? FileManager.default.removeItem(at: game) }
        try make("track-5.pcm", "msu/7.pcm")
        #expect(MusicFiles(path: "track-", in: game).all.keys.sorted() == ["5.pcm"])
        #expect(MusicFiles(path: "msu/", in: game).all.keys.sorted() == ["7.pcm"])
        let full = game.appending(path: "track-").path(percentEncoded: false)
        #expect(MusicFiles(path: full, in: URL(filePath: "/nowhere")).all.keys.sorted() == ["5.pcm"])
    }

    @Test func aFileFromICloudTakesThePlaceOfTheOldOneAndKeepsItsDate() throws {
        defer { try? FileManager.default.removeItem(at: game) }
        try make("msu/a-1.pcm", "download")
        let files = MusicFiles(path: "msu/a-", in: game)
        let date = Date(timeIntervalSince1970: 1_600_000_000)
        try files.take(game.appending(path: "download"), as: "1.pcm", date: date)
        try files.take(game.appending(path: "download"), as: "2.pcm", date: date)
        #expect(files.all.keys.sorted() == ["1.pcm", "2.pcm"])
        #expect(try String(contentsOf: files.url("1.pcm"), encoding: .utf8) == "download")
        #expect(files.hasOwn == false)
        try make("msu/a-3.pcm")
        #expect(files.hasOwn)
        try FileManager.default.removeItem(at: files.url("3.pcm"))
        let first = try #require(files.all["1.pcm"])
        let same = [8, 9].map { first.isSame(as: .init(size: $0, date: date)) }
        #expect(same == [true, false])
        #expect(try FileManager.default.contentsOfDirectory(atPath: files.folder.path(percentEncoded: false)).sorted() == ["a-1.pcm", "a-2.pcm"])
    }

    @Test func theSettingsTurnCustomMusicOn() throws {
        defer { try? FileManager.default.removeItem(at: game) }
        try make("zelda3.ini")
        let store = SettingsStore(install: GameInstall(folder: game))
        #expect(store.musicMode == nil)
        store.playMusic(mode: "deluxe-opuz")
        #expect(store.musicMode == "deluxe-opuz")
        #expect(store.value(SettingsSchema.find(.sound, "AudioFreq")!) == "48000")
        store.playMusic(mode: "true")
        #expect(store.musicMode == "true")
        #expect(store.value(SettingsSchema.find(.sound, "AudioFreq")!) == "44100")
    }

    @Test func theSwitchPlaysTheKindOfTracksThatAreHere() throws {
        defer { try? FileManager.default.removeItem(at: game) }
        try make("zelda3.ini", "msu/a-1.opuz")
        let store = SettingsStore(install: GameInstall(folder: game))
        store.set(SettingsSchema.find(.sound, "MSUPath")!, to: "msu/a-")
        let music = CloudMusic()
        music.turn(true, in: store)
        #expect(store.musicMode == "opuz")
        #expect(music.status(store) == "1 tracks are on this device.")
        try make("msu/a-1.pcm")
        music.turn(true, in: store)
        #expect(store.musicMode == "true")
        music.turn(false, in: store)
        #expect(store.musicMode == nil)
    }

    /// CloudKit ends a program with no CloudKit entitlement, as this test run.
    @Test func aBuildWithNoCloudKitSaysSo() async throws {
        await #expect(throws: GameCloud.NoAccount.self) { try await GameCloud.music(zone: "Test") }
    }
}
