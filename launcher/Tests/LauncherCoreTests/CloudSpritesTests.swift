import Foundation
import Testing
@testable import LauncherCore

@MainActor @Suite("Character sprites")
struct CloudSpritesTests {
    private let game = FileManager.default.temporaryDirectory.appending(path: "zelda3-sprites-\(UUID().uuidString)", directoryHint: .isDirectory)

    private func make(_ names: String...) throws {
        for name in names {
            let file = game.appending(path: name)
            try FileManager.default.createDirectory(at: file.deletingLastPathComponent(), withIntermediateDirectories: true)
            try Data(name.utf8).write(to: file)
        }
    }

    private func store() -> SettingsStore { SettingsStore(install: GameInstall(folder: game)) }

    @Test func theChoicesAreLinkAndTheSpritesHere() throws {
        defer { try? FileManager.default.removeItem(at: game) }
        try make("zelda3.ini", "sprites/zero.1.zspr", "sprites/Megaman X.zspr", "sprites/notes.txt", "sprites/a#b.zspr", "sprites/replaced/old.zspr")
        let store = store()
        #expect(store.spriteChoices == [Choice("", "Link"), Choice("sprites/Megaman X.zspr", "Megaman X"), Choice("sprites/zero.1.zspr", "zero.1")])
        #expect(store.spriteNow == "")
        // A file in another folder stays a choice while it is the one that is on.
        store.spriteNow = "/elsewhere/mario.zspr"
        #expect(store.spriteChoices.last == Choice("/elsewhere/mario.zspr", "mario.zspr"))
        store.spriteNow = ""
        #expect(store.spriteChoices.count == 3)
        #expect(!store.document.text.contains("\nLinkGraphics"))
    }

    @Test func anAddedSpriteIsACopyWithANameThatTheIniAndICloudTake() throws {
        defer { try? FileManager.default.removeItem(at: game) }
        try make("zelda3.ini", "in/_Pokémon #1.zspr", "in/###.zspr", "in/zero.1.zspr")
        let store = store()
        for (name, copy) in [("_Pokémon #1", "Pokemon -1"), ("###", "Sprite"), ("zero.1", "zero.1")] {
            store.addSprite(game.appending(path: "in/\(name).zspr"))
            #expect(store.spriteNow == "sprites/\(copy).zspr")
            #expect(try String(contentsOf: game.appending(path: store.spriteNow), encoding: .utf8) == "in/\(name).zspr")
        }
        #expect(store.spriteChoices.map(\.label) == ["Link", "Pokemon -1", "Sprite", "zero.1"])
        // One that is there already stays as it is, and a file that is not there changes nothing.
        store.addSprite(game.appending(path: "sprites/Sprite.zspr"))
        #expect(store.spriteNow == "sprites/Sprite.zspr")
        store.addSprite(game.appending(path: "in/none.zspr"))
        #expect(store.spriteNow == "sprites/Sprite.zspr")
        #expect(store.lastError != nil)
    }

    @Test func theSyncTakesOnlySprites() {
        let day = Date(timeIntervalSince1970: 1_800_000_000)
        let plan = SaveSync.plan(mine: ["a.zspr": day, "b.zspr": day, "sram.dat": day, ".x.zspr": day], theirs: ["b.zspr": day + 60, "c.zspr": day],
                                 isFile: GameInstall.isSprite)
        #expect(plan.give == ["a.zspr"])
        #expect(plan.take == ["b.zspr", "c.zspr"])
    }

    @Test func theSwitchTakesInASpriteFromAnotherFolder() async throws {
        defer { try? FileManager.default.removeItem(at: game) }
        try make("zelda3.ini", "in/zero.zspr")
        let (store, sprites) = (store(), CloudSprites(zone: "Test"))
        store.spriteNow = game.appending(path: "in/zero.zspr").path(percentEncoded: false)
        sprites.share(true, from: store)
        #expect(store.spriteNow == "sprites/zero.zspr")
        #expect(sprites.isShared)
        while sprites.busy { try await Task.sleep(for: .milliseconds(10)) }
        // `swift test` has no CloudKit, so the switch waits and says why.
        #expect(sprites.isShared)
        #expect(sprites.status(store).contains("not signed in"))
    }
}
