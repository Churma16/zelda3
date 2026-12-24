import Foundation

/// Keeps the game's save files the same in two folders: the game's `saves` folder and the
/// app's folder in iCloud Drive. iCloud carries that folder to the player's other devices.
public enum SaveSync {
    /// The files the game writes in `saves`: the battery save, the save states (slot 0 is
    /// the autosave) and each save file's Modern data. Backups and `ref` are not part of it.
    public static func isSave(_ name: String) -> Bool {
        name.wholeMatch(of: /sram\.dat|save\d+\.sav|modern-slot\d+\.dat/) != nil
    }

    /// The app's saves folder in iCloud Drive. Nil when the app cannot use iCloud: the player
    /// is not signed in, or the build has no iCloud entitlement. The first call can take
    /// long, so never call it on the main thread.
    public static func cloudFolder() -> URL? {
        #if os(tvOS)
        nil  // An Apple TV has no iCloud Drive.
        #else
        FileManager.default.url(forUbiquityContainerIdentifier: nil)?
            .appending(path: "Documents/saves", directoryHint: .isDirectory)
        #endif
    }

    /// What a whole sync did.
    public struct Report: Sendable, Equatable {
        /// The names of the files that changed in `saves`.
        public var changed: [String] = []
        /// False when the device has no iCloud: no iCloud Drive and no CloudKit.
        public var available = false
        /// Why a part of the sync did not work.
        public var problem: String?
    }

    /// The whole sync that came last: one runs at a time.
    @MainActor private static var last: Task<Report, Never>?

    /// The whole sync: with the folder in iCloud Drive, then with CloudKit, which is all that
    /// the Apple TV app has (`GameCloud.syncSaves`).
    @MainActor public static func runAll(saves: URL) async -> Report {
        let task = Task { [last] in
            _ = await last?.value
            return await whole(drive: {
                // Off the threads of Swift's tasks: iCloud can keep this waiting.
                try await withCheckedThrowingContinuation { continuation in
                    DispatchQueue.global().async {
                        continuation.resume(with: Result { try cloudFolder().map { try run(saves: saves, cloud: $0) } })
                    }
                }
            }, cloudKit: { try await GameCloud.syncSaves(saves) })
        }
        last = task
        return await task.value
    }

    /// The parts of a whole sync in their order. Each gives the names it changed in `saves`, or
    /// nil when the device does not have that part. A part that fails does not hide what the
    /// other part did. A file that CloudKit brought must go to iCloud Drive too, so that part
    /// runs once more.
    @MainActor static func whole(drive: () async throws -> [String]?, cloudKit: () async throws -> [String]?) async -> Report {
        var report = Report()
        /// Runs a part. True when it changed a file in `saves`.
        func run(_ part: () async throws -> [String]?) async -> Bool {
            do {
                guard let names = try await part() else { return false }
                report.available = true
                report.changed = Set(report.changed).union(names).sorted()
                return !names.isEmpty
            } catch {
                report.available = true
                report.problem = report.problem ?? error.localizedDescription
                return false
            }
        }
        _ = await run(drive)
        if await run(cloudKit) { _ = await run(drive) }
        return report
    }

    /// iCloud brings news of the folder to a device only while a query watches the folder:
    /// without one, a save from another device can stay unseen for minutes. This starts the
    /// query. Call it once, on the main thread, when the app starts, and keep what it gives.
    /// `news` runs each time iCloud told of a new or changed file.
    @MainActor public static func watchCloud(news: @escaping @MainActor @Sendable () -> Void = {}) -> NSMetadataQuery {
        let query = NSMetadataQuery()
        query.searchScopes = [NSMetadataQueryUbiquitousDocumentsScope]
        query.predicate = NSPredicate(format: "%K LIKE '*'", NSMetadataItemFSNameKey)
        NotificationCenter.default.addObserver(forName: .NSMetadataQueryDidUpdate, object: query, queue: .main) { _ in
            MainActor.assumeIsolated { news() }
        }
        query.start()
        return query
    }

    /// Copies each save file to the side that lacks it or has an older one. Before a file in
    /// `saves` is replaced, the old one moves to `saves/replaced`. A file removed on one side
    /// comes back from the other. Returns the names of the files it changed in `saves`.
    @discardableResult
    public static func run(saves: URL, cloud: URL) throws -> [String] {
        let fm = FileManager.default
        try fm.createDirectory(at: saves, withIntermediateDirectories: true)
        try fm.createDirectory(at: cloud, withIntermediateDirectories: true)
        // A newer version of a file can wait in iCloud while this device still has the old
        // copy, with the old date. iPadOS gets the newer version only when the app asks.
        // A file that is not on this device at all can show as `.<name>.icloud`.
        // A coordinated read brings the newest version here, under the file's own name.
        for entry in try fm.contentsOfDirectory(atPath: cloud.path(percentEncoded: false)) {
            let stub = entry.hasPrefix(".") && entry.hasSuffix(".icloud")
            let name = stub ? String(entry.dropFirst().dropLast(".icloud".count)) : entry
            guard isSave(name) else { continue }
            let file = cloud.appending(path: name)
            let status = try? file.resourceValues(forKeys: [.ubiquitousItemDownloadingStatusKey]).ubiquitousItemDownloadingStatus
            guard stub || (status != nil && status != .current) else { continue }
            try? fm.startDownloadingUbiquitousItem(at: file)
            NSFileCoordinator().coordinate(readingItemAt: file, options: [], error: nil) { _ in }
        }
        let names = try Set(fm.contentsOfDirectory(atPath: saves.path(percentEncoded: false)))
            .union(fm.contentsOfDirectory(atPath: cloud.path(percentEncoded: false)))
            .filter(isSave).sorted()
        var changed: [String] = []
        for name in names {
            let (mine, theirs) = (saves.appending(path: name), cloud.appending(path: name))
            try newestVersionWins(theirs)
            let (myDate, theirDate) = (modified(mine), modified(theirs))
            if let myDate, newer(myDate, than: theirDate) {
                try copy(mine, to: theirs, date: myDate)
            } else if let theirDate, newer(theirDate, than: myDate) {
                // The compare must be inside the copy's coordinated read. Outside it, a file from
                // iCloud can have its new date and still its old content.
                if try copy(theirs, to: mine, date: theirDate, if: { try makesRoom(for: $0, name: name, in: saves) }) {
                    changed.append(name)
                }
            }
        }
        return changed
    }

    /// True when a file with the date `date` must replace the other side's file: that side has
    /// none, or an older one. Dates within a second are the same file: a copy keeps the date,
    /// but not always all of it.
    static func newer(_ date: Date, than other: Date?) -> Bool {
        other.map { date > $0 + 1 } ?? true
    }

    /// For a sync with a place that is not a folder: the saves that must go there (`give`) and
    /// the saves that must come from there (`take`), from the file dates of each side.
    static func plan(mine: [String: Date], theirs: [String: Date],
                     isFile: (String) -> Bool = isSave) -> (give: [String], take: [String]) {
        let names = Set(mine.keys).union(theirs.keys).filter(isFile).sorted()
        return (names.filter { name in mine[name].map { newer($0, than: theirs[name]) } ?? false },
                names.filter { name in theirs[name].map { newer($0, than: mine[name]) } ?? false })
    }

    /// Before a newer version of a save, the file at `source`, comes into `saves`. False when
    /// the file there has the same content: it stays. Else that file moves to `saves/replaced`.
    static func makesRoom(for source: URL, name: String, in saves: URL) throws -> Bool {
        let fm = FileManager.default
        let mine = saves.appending(path: name)
        guard fm.fileExists(atPath: mine.path(percentEncoded: false)) else { return true }
        if fm.contentsEqual(atPath: mine.path(percentEncoded: false), andPath: source.path(percentEncoded: false)) { return false }
        let replaced = saves.appending(path: "replaced", directoryHint: .isDirectory)
        try fm.createDirectory(at: replaced, withIntermediateDirectories: true)
        try? fm.removeItem(at: replaced.appending(path: name))
        try fm.moveItem(at: mine, to: replaced.appending(path: name))
        return true
    }

    /// When two devices change a file at about the same time, iCloud keeps both versions: one
    /// is the file, and the others wait as conflict versions. The sync's rule holds here too:
    /// the newest version becomes the file, and the other versions go.
    private static func newestVersionWins(_ file: URL) throws {
        guard let others = NSFileVersion.unresolvedConflictVersionsOfItem(at: file), !others.isEmpty else { return }
        var coordination: NSError?
        var failure: Error?
        NSFileCoordinator().coordinate(writingItemAt: file, options: [], error: &coordination) { file in
            do {
                let date = { (version: NSFileVersion?) in version?.modificationDate ?? .distantPast }
                let newest = others.max { date($0) < date($1) }!
                let newestDate = date(newest)
                if newestDate > date(NSFileVersion.currentVersionOfItem(at: file)) {
                    _ = try newest.replaceItem(at: file)
                    try FileManager.default.setAttributes([.modificationDate: newestDate], ofItemAtPath: file.path(percentEncoded: false))
                }
                others.forEach { $0.isResolved = true }
                try NSFileVersion.removeOtherVersionsOfItem(at: file)
            } catch {
                failure = error
            }
        }
        if let error = coordination ?? failure { throw error }
    }

    static func modified(_ url: URL) -> Date? {
        (try? FileManager.default.attributesOfItem(atPath: url.path(percentEncoded: false)))?[.modificationDate] as? Date
    }

    /// A coordinated copy: iCloud brings the source here first when it is not on this device,
    /// and does not read the destination while it is half written. The copy writes into a file
    /// that is already there. iCloud takes a removed file and a new one with its name for two
    /// files, and then keeps both, the second as `save0 2.sav`.
    /// `wanted` runs when the source is here in full. When it gives false, the destination
    /// keeps its content and only gets the date. Returns what `wanted` gave.
    @discardableResult
    private static func copy(_ source: URL, to destination: URL, date: Date,
                             if wanted: (URL) throws -> Bool = { _ in true }) throws -> Bool {
        var coordination: NSError?
        var failure: Error?
        var copied = false
        NSFileCoordinator().coordinate(readingItemAt: source, options: [], writingItemAt: destination, options: [],
                                       error: &coordination) { from, to in
            do {
                copied = try wanted(from)
                if copied { try Data(contentsOf: from).write(to: to) }
                try FileManager.default.setAttributes([.modificationDate: date], ofItemAtPath: to.path(percentEncoded: false))
            } catch {
                failure = error
            }
        }
        if let error = coordination ?? failure { throw error }
        return copied
    }
}
