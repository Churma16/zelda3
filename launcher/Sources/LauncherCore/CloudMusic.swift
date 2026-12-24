import CloudKit
import Foundation
import Observation

/// The files of a custom music pack (MSU-1). The game plays `<MSUPath><track>.pcm`, or `.opuz`,
/// in place of its own song. A track with no file keeps the game's own song.
public struct MusicFiles: Sendable {
    /// A file, without its content.
    public struct File: Sendable {
        public let size: Int
        public let date: Date
        /// The player put it here. False for a file that `take` got from iCloud.
        var isOwn = false

        /// A copy in iCloud keeps the date, but not always all of it.
        public func isSame(as other: File?) -> Bool {
            other.map { size == $0.size && abs(date.timeIntervalSince($0.date)) < 1 } ?? false
        }
    }

    let folder: URL
    /// How the name of each file starts, before the track number.
    let stem: String

    /// `path` is the value of `MSUPath`, from the game's folder.
    public init(path: String, in game: URL) {
        let cut = path.lastIndex(of: "/").map(path.index(after:)) ?? path.startIndex
        folder = cut == path.startIndex ? game : URL(filePath: String(path[..<cut]), directoryHint: .isDirectory, relativeTo: game).absoluteURL
        stem = String(path[cut...])
    }

    /// The files here by the rest of their name, as `21.pcm`.
    public var all: [String: File] {
        let keys: Set<URLResourceKey> = [.fileSizeKey, .contentModificationDateKey, .isExcludedFromBackupKey]
        let urls = (try? FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: Array(keys))) ?? []
        return Dictionary(uniqueKeysWithValues: urls.compactMap { url in
            guard url.lastPathComponent.hasPrefix(stem) else { return nil }
            let name = String(url.lastPathComponent.dropFirst(stem.count))
            guard name.wholeMatch(of: /\d+\.(pcm|opuz)/) != nil, let values = try? url.resourceValues(forKeys: keys),
                  let size = values.fileSize, let date = values.contentModificationDate else { return nil }
            #if os(tvOS)
            // No player can put a file here.
            return (name, File(size: size, date: date))
            #else
            return (name, File(size: size, date: date, isOwn: values.isExcludedFromBackup != true))
            #endif
        })
    }

    /// The player put tracks here. They stay as they are, and none come from iCloud.
    var hasOwn: Bool { all.values.contains { $0.isOwn } }

    /// The pack that `mode` plays from the files here, or nil with no file for it.
    public func pack(mode: String) -> MusicPack? {
        let files = all.filter { $0.key.hasSuffix(mode.hasSuffix("opuz") ? ".opuz" : ".pcm") }
        return files.isEmpty ? nil : MusicPack(mode: mode, files: files)
    }

    func url(_ name: String) -> URL { folder.appending(path: stem + name) }

    /// Puts a copy of the file at `source` here in one step: the game can open it at any moment.
    /// The device's backup leaves the copy out: iCloud has the file already. This also marks it
    /// as a file from iCloud (`File.isOwn`).
    func take(_ source: URL, as name: String, date: Date) throws {
        let fm = FileManager.default
        try fm.createDirectory(at: folder, withIntermediateDirectories: true)
        var part = folder.appending(path: "music.part")
        try? fm.removeItem(at: part)
        try fm.copyItem(at: source, to: part)
        var values = URLResourceValues()
        values.contentModificationDate = date
        values.isExcludedFromBackup = true
        try part.setResourceValues(values)
        guard rename(part.path(percentEncoded: false), url(name).path(percentEncoded: false)) == 0 else {
            throw CocoaError(.fileWriteUnknown)
        }
    }
}

/// A music pack: in iCloud, or on this device.
public struct MusicPack: Sendable {
    /// The value of `EnableMSU` that plays the pack.
    public let mode: String
    public let files: [String: MusicFiles.File]
    /// The size in words, as `429 MB`.
    public var size: String { files.values.reduce(0) { $0 + $1.size }.formatted(.byteCount(style: .file)) }
}

/// The player's music pack in their own CloudKit database, so that the iPad and the Apple TV can
/// have the pack of the Mac. It goes there only when the player turns sharing on: a pack can be
/// hundreds of megabytes of their iCloud storage. One zone holds a record for each file, and the record `pack` with
/// the mode. That one comes last, so half a first upload is no pack.
extension GameCloud {
    struct NoAccount: LocalizedError {
        var errorDescription: String? { "This device is not signed in to iCloud, or this build of the app has no iCloud." }
    }

    private static let packName = "pack"
    private static let modeKey = "mode"
    private static let sizeKey = "size"

    /// The pack in iCloud, or nil when iCloud has none.
    static func music(zone: String) async throws -> MusicPack? {
        try await inMusic(zone) { database, zoneID in
            guard let theirs = try await records(in: database, zone: zoneID, keys: [dateKey, sizeKey, modeKey]),
                  let mode = theirs[packName]?[modeKey] as? String else { return nil }
            return MusicPack(mode: mode, files: theirs.compactMapValues(file))
        }
    }

    /// Makes iCloud's pack the same as `pack`, which `here` has. `progress` gets the number of
    /// files that went, and of all files that must go.
    static func putMusic(_ pack: MusicPack, from here: MusicFiles, zone: String,
                         progress: @MainActor (Int, Int) throws -> Void) async throws {
        try await inMusic(zone) { database, zoneID in
            let theirs = try await records(in: database, zone: zoneID, keys: [dateKey, sizeKey])
            if theirs == nil { _ = try await database.save(CKRecordZone(zoneID: zoneID)) }
            func save(_ name: String, type: String, deleting: [String] = [], fields: (CKRecord) -> Void) async throws {
                let id = { CKRecord.ID(recordName: $0, zoneID: zoneID) }
                let record = CKRecord(recordType: type, recordID: id(name))
                fields(record)
                let results = try await database.modifyRecords(saving: [record], deleting: deleting.map(id), savePolicy: .allKeys)
                for result in results.saveResults.values { _ = try result.get() }
                for result in results.deleteResults.values { try result.get() }
            }
            let new = pack.files.filter { !$0.value.isSame(as: theirs?[$0.key].flatMap(file)) }
            for (index, (name, file)) in new.sorted(by: { $0.key < $1.key }).enumerated() {
                try await progress(index, new.count)
                try await save(name, type: "MusicFile") {
                    $0[dateKey] = file.date
                    $0[sizeKey] = file.size
                    $0[fileKey] = CKAsset(fileURL: here.url(name))
                }
            }
            let old = Set(theirs?.keys ?? [:].keys).subtracting(pack.files.keys).subtracting([packName])
            try await save(packName, type: "MusicPack", deleting: old.sorted()) { $0[modeKey] = pack.mode }
        }
    }

    /// Makes the files here the same as iCloud's `pack`. A file that is here already does not
    /// come again, so a new call goes on where a stopped one was. `progress` can throw to stop
    /// between two files.
    static func getMusic(_ pack: MusicPack, to here: MusicFiles, zone: String,
                         progress: @MainActor (Int, Int) throws -> Void) async throws {
        try await inMusic(zone) { database, zoneID in
            let mine = here.all
            let new = pack.files.filter { !$0.value.isSame(as: mine[$0.key]) }.keys.sorted()
            for (index, name) in new.enumerated() {
                try await progress(index, new.count)
                let id = CKRecord.ID(recordName: name, zoneID: zoneID)
                guard let record = try await database.records(for: [id])[id]?.get(), let date = record[dateKey] as? Date,
                      let source = (record[fileKey] as? CKAsset)?.fileURL else { continue }
                try here.take(source, as: name, date: date)
            }
            for name in mine.keys where pack.files[name] == nil { try FileManager.default.removeItem(at: here.url(name)) }
        }
    }

    private static func file(_ record: CKRecord) -> MusicFiles.File? {
        guard let size = record[sizeKey] as? Int, let date = record[dateKey] as? Date else { return nil }
        return MusicFiles.File(size: size, date: date)
    }

    /// The player waits for these requests, and a large file can need minutes.
    private static func inMusic<T: Sendable>(_ zone: String, _ body: @Sendable (CKDatabase, CKRecordZone.ID) async throws -> T) async throws -> T {
        guard let database = try await database() else { throw NoAccount() }
        let configuration = CKOperation.Configuration()
        configuration.qualityOfService = .userInitiated
        configuration.timeoutIntervalForResource = 15 * 60
        return try await database.configuredWith(configuration: configuration) { try await body($0, CKRecordZone.ID(zoneName: zone)) }
    }
}

/// The Orchestral Music switch and, on the Mac, the switch that shares the tracks. It lives as
/// long as the app, so a transfer goes on after the player closed the screen.
@MainActor @Observable
public final class CloudMusic {
    public static let shared = CloudMusic()
    /// The pack in iCloud. Nil with none, and before iCloud answered.
    private var pack: MusicPack?
    public private(set) var busy = false
    /// The file that goes or comes now.
    private var progress: String?
    private var problem: String?
    /// What the player last asked of the sharing switch, until it is done.
    private var wanted: Bool?
    @ObservationIgnored private var store: SettingsStore!
    @ObservationIgnored private var again = false
    private let zone: String

    /// `zone` is for a test.
    public init(zone: String = "Music") { self.zone = zone }

    /// Turns the music on or off. On also gets the tracks that iCloud has and this device lacks.
    public func turn(_ on: Bool, in store: SettingsStore) {
        let names = store.musicFiles.all.keys
        let mode = if let pack, names.allSatisfy(pack.files.keys.contains) { pack.mode }
                   else { !names.isEmpty && names.allSatisfy { $0.hasSuffix(".opuz") } ? "opuz" : "true" }
        store.playMusic(mode: on ? mode : nil)
        update(store)
    }

    /// Gives the tracks of this device to iCloud, or takes them out of iCloud.
    public func share(_ on: Bool, from store: SettingsStore) {
        wanted = on
        update(store)
    }

    public var isShared: Bool { wanted ?? (pack != nil) }

    /// Does what the switches say. A call during a transfer makes it look at them again.
    public func update(_ store: SettingsStore) {
        self.store = store
        again = busy
        guard !busy else { return }
        busy = true
        Task {
            repeat {
                (again, problem) = (false, nil)
                do { try await work() } catch { problem = again ? nil : error.localizedDescription }
                progress = nil
            } while again
            busy = false
        }
    }

    private func work() async throws {
        let files = store.musicFiles
        if let wanted {
            if !wanted {
                try await GameCloud.forget(zone: zone)
            } else if let mine = store.musicMode.flatMap(files.pack) {
                try await GameCloud.putMusic(mine, from: files, zone: zone) { done, count in
                    if self.wanted != true { throw CancellationError() }
                    progress = "Sending track \(done + 1) of \(count)…"
                }
            }
            if self.wanted == wanted { self.wanted = nil }
        }
        pack = try await GameCloud.music(zone: zone)
        guard let pack, store.musicMode != nil, !files.hasOwn else { return }
        try await GameCloud.getMusic(pack, to: files, zone: zone) { done, count in
            if store.musicMode == nil { throw CancellationError() }
            progress = "Downloading track \(done + 1) of \(count)…"
        }
    }

    /// What the Orchestral Music switch says below its name.
    public func status(_ store: SettingsStore) -> String {
        if let progress, wanted == nil { return progress }
        let here = store.musicFiles.all.count
        if let pack, here < pack.files.count, !store.musicFiles.hasOwn {
            return problem ?? (store.musicMode == nil ? "\(pack.files.count) tracks, \(pack.size). Turn this on to download them."
                                                      : "\(here) of \(pack.files.count) tracks are here.")
        }
        if here > 0 { return "\(here) tracks are on this device." }
        #if os(macOS)
        return "This Mac has no tracks. Put the files of an MSU-1 music pack in the game folder: msu/alttp_msu-1.pcm, and so on."
        #else
        return problem ?? (busy ? "Asking iCloud…" : """
            Your iCloud has no tracks yet. On your Mac, open Settings in Zelda3 Launcher and turn on Share with iPad and Apple TV.
            """)
        #endif
    }

    /// What the sharing switch says below its name.
    public func shareStatus(_ store: SettingsStore) -> String {
        if let progress, wanted != nil { return progress }
        if let problem { return problem }
        if let pack { return "\(pack.files.count) tracks, \(pack.size), are in your iCloud." }
        guard let mine = store.musicMode.flatMap(store.musicFiles.pack) else { return "Turn on Orchestral Music first. It needs tracks on this Mac." }
        return "Uses \(mine.size) of your iCloud storage."
    }
}

extension SettingsStore {
    private static let mode = SettingsSchema.find(.sound, "EnableMSU")!

    /// Where the game looks for the files of a music pack.
    public var musicFiles: MusicFiles { MusicFiles(path: value(SettingsSchema.find(.sound, "MSUPath")!), in: install.folder) }

    /// The value of `EnableMSU` in the pack's form, or nil when custom music is off.
    public var musicMode: String? {
        let mode = value(Self.mode).lowercased()
        return ["deluxe", "opuz", "deluxe-opuz"].contains(mode) ? mode : parseIniBool(mode) ? "true" : nil
    }

    /// Turns custom music on, with the sample rate that its files need. Nil turns it off.
    func playMusic(mode: String?) {
        set(Self.mode, to: mode ?? "false")
        if let mode { set(SettingsSchema.find(.sound, "AudioFreq")!, to: mode.hasSuffix("opuz") ? "48000" : "44100") }
    }
}
