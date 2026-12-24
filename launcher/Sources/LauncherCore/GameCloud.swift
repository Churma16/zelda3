import CloudKit
import CryptoKit
import Foundation

/// The game data and the saves in iCloud, for the Apple TV app. That app holds no game data, an
/// Apple TV has no file picker, and iCloud Drive is not open to a tvOS app. So the Mac app and
/// the iPad app put the player's `zelda3_assets.dat` in the player's own CloudKit database, and
/// the Apple TV app gets it there. The file is one record, with the file's SHA-256 beside it.
/// The saves are there too (`syncSaves`), and each app syncs with them.
public enum GameCloud {
    /// What a call found or did.
    public enum Outcome: Sendable {
        /// The file and the copy in iCloud were the same.
        case same
        /// `put` gave the file to iCloud, or `get` wrote the file from iCloud.
        case copied
        /// `get`: iCloud has no game data.
        case missing
        /// The device is not signed in to iCloud, or the build has no CloudKit.
        case noAccount
    }

    private static let id = CKRecord.ID(recordName: "zelda3_assets.dat")
    private static let hashKey = "sha256"
    static let fileKey = "file"

    /// Gives the file to iCloud, when iCloud does not have the same file already.
    public static func put(_ file: URL) async throws -> Outcome {
        guard let database = try await database() else { return .noAccount }
        let hash = try sha256(file)
        let old = try await record(in: database, keys: [hashKey])
        if old?[hashKey] as? String == hash { return .same }
        let record = old ?? CKRecord(recordType: "GameFile", recordID: id)
        record[hashKey] = hash
        record[fileKey] = CKAsset(fileURL: file)
        _ = try await database.save(record)
        return .copied
    }

    /// Writes the file from iCloud, when it is not the same file already.
    public static func get(_ file: URL) async throws -> Outcome {
        guard let database = try await database() else { return .noAccount }
        // With a file here, ask for the hash alone first: the file itself is a long download.
        if let mine = try? sha256(file) {
            guard let head = try await record(in: database, keys: [hashKey]) else { return .missing }
            if head[hashKey] as? String == mine { return .same }
        }
        guard let source = try await (record(in: database, keys: nil)?[fileKey] as? CKAsset)?.fileURL else { return .missing }
        // In one step: the game can read the file at this moment.
        try Data(contentsOf: source).write(to: file, options: .atomic)
        return .copied
    }

    /// The date of the file that `share` gave to iCloud, or found there, last.
    @MainActor private static var shared: Date?

    /// `put` for moments that repeat, as the app's start: it asks iCloud only for a file with
    /// a new date. `note` gets a line for the log when the file went, or when it did not go.
    @MainActor public static func share(_ file: URL, note: @escaping @MainActor (String) -> Void) {
        guard let date = try? file.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate,
              date != shared else { return }
        shared = date
        Task {
            do {
                switch try await put(file) {
                case .copied: note("the game data is in iCloud, for the Apple TV app")
                case .noAccount: shared = nil
                default: break
                }
            } catch {
                shared = nil
                note("the game data did not go to iCloud: \(error.localizedDescription)")
            }
        }
    }

    static let dateKey = "modified"

    /// Syncs the game's saves with iCloud's copy of them in CloudKit, by the rule of
    /// `SaveSync`: for each file the newer one wins, and a replaced file in `saves` moves to
    /// `saves/replaced`. The Apple TV app has no other place for its saves that lasts. The Mac
    /// and the iPad sync with this copy too, beside their folder in iCloud Drive. Each save is
    /// one record in a zone of its own, with the file and the file's date. Returns the names
    /// of the files that changed in `saves`, or nil with no iCloud account or no CloudKit in
    /// the build. `zone` is for a test, which must stay away from the player's saves.
    public static func syncSaves(_ saves: URL, zone: String = "Saves") async throws -> [String]? {
        guard let database = try await database() else { return nil }
        return try await sync(saves, with: database, zone: zone, makesZone: true, isFile: SaveSync.isSave)
    }

    /// `syncSaves` for the files of any folder that `isFile` takes. Without `makesZone` it does
    /// nothing and returns nil when iCloud has no such zone.
    static func sync(_ folder: URL, with database: CKDatabase, zone: String, makesZone: Bool,
                     isFile: @escaping @Sendable (String) -> Bool) async throws -> [String]? {
        // A request with no end keeps every later sync waiting (`SaveSync.runAll`).
        let limits = CKOperation.Configuration()
        limits.timeoutIntervalForRequest = 15
        limits.timeoutIntervalForResource = 60
        return try await database.configuredWith(configuration: limits) { database in
            let zoneID = CKRecordZone.ID(zoneName: zone)
            let fm = FileManager.default
            // iCloud's files with their dates, and not the files: a file is a download of its own.
            let found = try await records(in: database, zone: zoneID, keys: [dateKey])
            guard found != nil || makesZone else { return nil }
            try fm.createDirectory(at: folder, withIntermediateDirectories: true)
            let theirs = found ?? [:]
            let mine = Dictionary(uniqueKeysWithValues: try fm.contentsOfDirectory(atPath: folder.path(percentEncoded: false))
                .compactMap { name in SaveSync.modified(folder.appending(path: name)).map { (name, $0) } })
            let plan = SaveSync.plan(mine: mine, theirs: theirs.compactMapValues { $0[dateKey] as? Date }, isFile: isFile)
            var changed: [String] = []
            if !plan.take.isEmpty {
                for (id, result) in try await database.records(for: plan.take.compactMap { theirs[$0]?.recordID }) {
                    let (record, file) = (try result.get(), folder.appending(path: id.recordName))
                    guard let source = (record[fileKey] as? CKAsset)?.fileURL, let date = record[dateKey] as? Date else { continue }
                    if try SaveSync.makesRoom(for: source, name: id.recordName, in: folder) {
                        try Data(contentsOf: source).write(to: file, options: .atomic)
                        changed.append(id.recordName)
                    }
                    try fm.setAttributes([.modificationDate: date], ofItemAtPath: file.path(percentEncoded: false))
                }
            }
            if !plan.give.isEmpty {
                if found == nil { _ = try await database.save(CKRecordZone(zoneID: zoneID)) }
                let records = plan.give.map { name in
                    let record = theirs[name] ?? CKRecord(recordType: "SaveFile", recordID: CKRecord.ID(recordName: name, zoneID: zoneID))
                    record[dateKey] = mine[name]
                    record[fileKey] = CKAsset(fileURL: folder.appending(path: name))
                    return record
                }
                // A record that another device changed since the list stays: the next sync compares again.
                for result in try await database.modifyRecords(saving: records, deleting: [], atomically: false).saveResults.values {
                    if case .failure(let error) = result, (error as? CKError)?.code != .serverRecordChanged { throw error }
                }
            }
            return changed.sorted()
        }
    }

    /// The records of a zone by name, with the fields in `keys`, or nil when iCloud has no such zone.
    static func records(in database: CKDatabase, zone: CKRecordZone.ID, keys: [CKRecord.FieldKey]) async throws -> [String: CKRecord]? {
        var found: [String: CKRecord] = [:]
        do {
            var token: CKServerChangeToken?
            var more = true
            while more {
                let page = try await database.recordZoneChanges(inZoneWith: zone, since: token, desiredKeys: keys)
                for (id, change) in page.modificationResultsByID { found[id.recordName] = try change.get().record }
                (token, more) = (page.changeToken, page.moreComing)
            }
            return found
        } catch let error as CKError where error.code == .zoneNotFound || error.code == .userDeletedZone {
            return nil
        }
    }

    /// Removes a zone from iCloud: the music pack, or a test's own zone. After a zone of saves
    /// went, each device gives the saves that it has again at its next sync.
    public static func forget(zone: String) async throws {
        try await database()?.deleteRecordZone(withID: CKRecordZone.ID(zoneName: zone))
    }

    /// The player's own database, or nil with no iCloud account or no CloudKit in the build.
    static func database() async throws -> CKDatabase? {
        guard entitled else { return nil }
        let container = CKContainer(identifier: "iCloud.com.tenneytech.zelda3")
        return try await container.accountStatus() == .available ? container.privateCloudDatabase : nil
    }

    /// CloudKit ends a program that has no CloudKit entitlement: an ad-hoc build of the Mac
    /// app, or `swift test`. Xcode always signs the iPad app and the Apple TV app with it.
    private static var entitled: Bool {
        #if os(macOS)
        guard let task = SecTaskCreateFromSelf(nil) else { return false }
        let services = SecTaskCopyValueForEntitlement(task, "com.apple.developer.icloud-services" as CFString, nil)
        return (services as? [String])?.contains("CloudKit") ?? false
        #else
        true
        #endif
    }

    /// The record with the fields in `keys` (nil: all of them), or nil when iCloud has none.
    private static func record(in database: CKDatabase, keys: [CKRecord.FieldKey]?) async throws -> CKRecord? {
        do {
            return try await database.records(for: [id], desiredKeys: keys)[id]?.get()
        } catch let error as CKError where error.code == .unknownItem {
            return nil
        }
    }

    private static func sha256(_ file: URL) throws -> String {
        SHA256.hash(data: try Data(contentsOf: file)).map { String(format: "%02x", $0) }.joined()
    }
}
