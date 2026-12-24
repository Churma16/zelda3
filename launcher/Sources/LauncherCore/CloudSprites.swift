import CloudKit
import Foundation
import Observation

/// The character sprites are the .zspr files in `sprites`, in the game's folder. Each device
/// plays with the one that its own settings name (`LinkGraphics`), or with none.
extension GameInstall {
    public var sprites: URL { folder.appending(path: "sprites", directoryHint: .isDirectory) }

    /// True for a file that the list shows and that the sync takes: the ini and a record's name
    /// in CloudKit both limit the characters.
    static func isSprite(_ name: String) -> Bool {
        name.count < 256 && name.wholeMatch(of: /[A-Za-z0-9][A-Za-z0-9 ._()-]*\.zspr/) != nil
    }

    var spriteNames: [String] {
        ((try? FileManager.default.contentsOfDirectory(atPath: sprites.path(percentEncoded: false))) ?? [])
            .filter(Self.isSprite).sorted { $0.localizedStandardCompare($1) == .orderedAscending }
    }

    /// Puts a copy of the file in `sprites`, with a name that `isSprite` takes. Returns that name.
    func addSprite(_ file: URL) throws -> String {
        let plain = file.deletingPathExtension().lastPathComponent.folding(options: .diacriticInsensitive, locale: nil)
            .replacing(/[^A-Za-z0-9 ._()-]/, with: "-").drop { !$0.isLetter && !$0.isNumber }.prefix(200)
        let name = (plain.isEmpty ? "Sprite" : String(plain)) + ".zspr"
        let copy = sprites.appending(path: name)
        guard copy.standardizedFileURL != file.standardizedFileURL else { return name }
        try FileManager.default.createDirectory(at: sprites, withIntermediateDirectories: true)
        try Data(contentsOf: file).write(to: copy, options: .atomic)
        return name
    }
}

extension GameCloud {
    /// Syncs the folder of the character sprites with a zone of their own, by the rule of the
    /// saves. The zone is the switch, the same one for every device: with no zone nothing goes
    /// or comes. `turn` makes the zone or removes it. Returns whether iCloud has the zone.
    static func syncSprites(_ sprites: URL, zone: String, turn: Bool?) async throws -> Bool {
        guard let database = try await database() else { throw NoAccount() }
        if turn == false { try await forget(zone: zone) }
        if turn == true { _ = try await database.save(CKRecordZone(zoneName: zone)) }
        return try await sync(sprites, with: database, zone: zone, makesZone: false, isFile: GameInstall.isSprite) != nil
    }
}

/// The switch that syncs the character sprites. It lives as long as the app.
@MainActor @Observable
public final class CloudSprites {
    public static let shared = CloudSprites()
    /// Whether iCloud has the sprites. Nil before iCloud answered.
    private var isOn: Bool?
    /// What the player last asked of the switch, until it is done.
    private var wanted: Bool?
    public private(set) var busy = false
    private var problem: String?
    @ObservationIgnored private var again = false
    private let zone: String

    /// `zone` is for a test.
    public init(zone: String = "Sprites") { self.zone = zone }

    public var isShared: Bool { wanted ?? isOn ?? false }

    /// Turns the sync on or off, for every device. On also takes in the sprite that the
    /// settings name in another folder.
    public func share(_ on: Bool, from store: SettingsStore) {
        let path = store.value(SettingsStore.sprite)
        if on, !path.isEmpty, !path.hasPrefix("sprites/") {
            store.addSprite(URL(filePath: path, relativeTo: store.install.folder))
        }
        wanted = on
        update(store.install)
    }

    /// Syncs when the switch is on. A call during a sync makes it run once more.
    public func update(_ install: GameInstall) {
        again = busy
        guard !busy else { return }
        busy = true
        Task {
            repeat {
                (again, problem) = (false, nil)
                let turn = wanted
                do {
                    isOn = try await GameCloud.syncSprites(install.sprites, zone: zone, turn: turn)
                    if wanted == turn { wanted = nil }
                } catch {
                    problem = error.localizedDescription
                }
            } while again
            busy = false
        }
    }

    /// What the switch says below its name.
    public func status(_ store: SettingsStore) -> String {
        if let problem { return problem }
        if busy, wanted != nil || isOn == nil { return "Asking iCloud…" }
        let count = store.install.spriteNames.count
        if isShared { return count == 0 ? "On, with no sprites yet. Add one on your Mac." : "On. Sprites on this device: \(count)." }
        return "Keeps the same sprites on your Mac, iPad and Apple TV. This switch is one for all of them."
    }
}

extension SettingsStore {
    public static let sprite = SettingsSchema.find(.graphics, "LinkGraphics")!

    /// The value of `LinkGraphics` for Link's own look and for each sprite here, and the names to show.
    public var spriteChoices: [Choice] {
        let choices = [Choice("", "Link")] + install.spriteNames.map { Choice("sprites/" + $0, String($0.dropLast(".zspr".count))) }
        let now = spriteNow
        return choices.contains { $0.value == now } ? choices : choices + [Choice(now, URL(filePath: now).lastPathComponent)]
    }

    public var spriteNow: String {
        get { value(Self.sprite) }
        set { set(Self.sprite, to: newValue) }
    }
}
