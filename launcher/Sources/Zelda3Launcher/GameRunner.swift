import Foundation
import LauncherCore
import Observation
import os

/// Starts the game or a build, and collects their output.
@MainActor @Observable
final class GameRunner {
    enum Activity: Equatable {
        case idle
        case playing
        case building
    }

    private(set) var activity: Activity = .idle
    private(set) var output = ""
    private(set) var lastResult: String?
    /// True when the last game or build ended with an error.
    private(set) var lastFailed = false
    /// What the last sync of the saves with iCloud did, for the Game pane. Nil before the first sync.
    private(set) var syncNote: String?
    /// True when the last sync did not work.
    private(set) var syncFailed = false
    /// True while Play waits for the saves from iCloud.
    private(set) var waitsForSaves = false
    @ObservationIgnored var onFinish: (@MainActor () -> Void)?
    @ObservationIgnored private var process: Process?
    @ObservationIgnored private var completion: ((Bool) -> Void)?
    /// What the output calls the running command: "zelda3", "Build", or a setup tool.
    @ObservationIgnored private var name = ""
    /// The game folder whose saves stay in sync with iCloud while the launcher is open.
    @ObservationIgnored private var synced: GameInstall?
    /// iCloud keeps its folder current on this Mac only while this watches it.
    @ObservationIgnored private var cloudWatch: NSMetadataQuery?
    /// True while a sync for news of the iCloud folder waits or runs, and true when more news
    /// came in that time: the sync that runs can be past the file the news is about.
    @ObservationIgnored private var newsSync = false
    @ObservationIgnored private var newsAgain = false

    private static let outputLimit = 200_000

    /// Runs the game from the game folder, so the game finds its ini, assets and saves.
    /// First it gets the newer saves from iCloud: a game that starts with an old save puts that
    /// save over the newer one when it ends. When the game ends, iCloud gets the game's saves.
    func play(_ install: GameInstall) {
        guard activity == .idle else { return }
        activity = .playing
        synced = install
        shareGameData(install)
        waitsForSaves = true
        Task {
            await syncSaves(install, log: true)
            waitsForSaves = false
            launch(install.binary, arguments: install.arguments, in: install.folder, as: .playing)
        }
    }

    /// Keeps the saves of this game folder in sync while the launcher is open: now, and at each
    /// news of the iCloud folder. So the saves are here before the player clicks Play.
    func keepSynced(_ install: GameInstall) {
        synced = install
        if cloudWatch == nil {
            cloudWatch = SaveSync.watchCloud { [weak self] in self?.syncForNews() }
        }
        shareGameData(install)
        syncForNews()
    }

    /// Gives the game data to iCloud, for the Apple TV app (`GameCloud`). A setup or a build
    /// can make the data after the launcher opened the folder, so Play gives it too.
    private func shareGameData(_ install: GameInstall) {
        GameCloud.share(install.assets) { [weak self] in self?.note("iCloud: \($0)") }
    }

    private func syncForNews() {
        guard let synced, activity == .idle else { return }
        guard !newsSync else { newsAgain = true; return }
        newsSync = true
        Task {
            repeat {
                newsAgain = false
                await syncSaves(synced, log: false)
            } while newsAgain && activity == .idle
            newsSync = false
        }
    }

    /// Syncs the saves with iCloud (`SaveSync.runAll`: the app's folder in iCloud Drive, and
    /// CloudKit for the Apple TV). It waits at most 30 seconds for the end: iCloud can need 10
    /// seconds to bring a save to this Mac, and a hung iCloud must not stop the game for good.
    /// `log` adds the result to the output; a sync that brought a save always adds it.
    private func syncSaves(_ install: GameInstall, log: Bool) async {
        let saves = install.saves
        let report: SaveSync.Report? = await withCheckedContinuation { continuation in
            let resumed = OSAllocatedUnfairLock(initialState: false)
            let resume: @Sendable (SaveSync.Report?) -> Void = { report in
                if resumed.withLock({ was in defer { was = true }; return !was }) { continuation.resume(returning: report) }
            }
            Task { resume(await SaveSync.runAll(saves: saves)) }
            DispatchQueue.global().asyncAfter(deadline: .now() + 30) { resume(nil) }
        }
        syncFailed = report?.available != true || report?.problem != nil
        syncNote = switch report {
        case nil: "iCloud takes long. The sync goes on."
        case let report? where !report.available: "Not available. Sign in to iCloud on this Mac. An ad-hoc build of the app has no iCloud."
        case let report?: report.problem ?? "Saves synced at \(Date.now.formatted(date: .omitted, time: .shortened))"
            + (report.changed.isEmpty ? "" : ", \(report.changed.count) newer from iCloud")
        }
        if log || report?.changed.isEmpty == false { note("iCloud: \(syncNote!)") }
    }

    /// Runs `make` in a source folder: builds the binary, and when `zelda3_assets.dat`
    /// is missing the new game extracts it from the ROM. The one-app build has nothing to build.
    func build(_ install: GameInstall) {
        guard !install.isBundled else { return }
        start(URL(filePath: "/usr/bin/make"), arguments: Self.makeArguments, in: install.folder, as: .building)
    }

    static var makeArguments: [String] { ["-j\(ProcessInfo.processInfo.activeProcessorCount)"] }

    /// Adds a line of the launcher's own to the output.
    func note(_ text: String) {
        append(text + "\n")
    }

    /// Runs a setup command and waits for it. Returns true when it exits with code 0.
    func run(_ executable: URL, _ arguments: [String], in folder: URL) async -> Bool {
        guard activity == .idle else { return false }
        return await withCheckedContinuation { continuation in
            completion = { continuation.resume(returning: $0) }
            start(executable, arguments: arguments, in: folder, as: .building)
            if process == nil, let completion {
                self.completion = nil
                completion(false)
            }
        }
    }

    /// Asks the game to quit. SDL turns SIGTERM into a normal quit, so autosave still runs.
    func stop() {
        process?.terminate()
    }

    func clearOutput() {
        output = ""
        lastResult = nil
        lastFailed = false
    }

    // MARK: Private

    private func start(_ executable: URL, arguments: [String], in folder: URL, as activity: Activity) {
        guard self.activity == .idle else { return }
        launch(executable, arguments: arguments, in: folder, as: activity)
    }

    private func launch(_ executable: URL, arguments: [String], in folder: URL, as activity: Activity) {
        let process = Process()
        process.executableURL = executable
        process.arguments = arguments
        process.currentDirectoryURL = folder

        // Apps start with a short PATH. make needs Homebrew's sdl2-config.
        var environment = ProcessInfo.processInfo.environment
        environment["PATH"] = "/opt/homebrew/bin:/usr/local/bin:" + (environment["PATH"] ?? "/usr/bin:/bin:/usr/sbin:/sbin")
        process.environment = environment

        let pipe = Pipe()
        process.standardOutput = pipe
        process.standardError = pipe
        pipe.fileHandleForReading.readabilityHandler = { [self] handle in
            let data = handle.availableData
            if data.isEmpty {
                handle.readabilityHandler = nil
                return
            }
            let text = String(decoding: data, as: UTF8.self)
            Task { @MainActor in self.append(text) }
        }
        process.terminationHandler = { [self] finished in
            let status = finished.terminationStatus
            let signalled = finished.terminationReason == .uncaughtSignal
            Task { @MainActor in self.finish(status: status, signalled: signalled) }
        }

        let command = ([executable.lastPathComponent] + arguments).joined(separator: " ")
        append("\n$ \(command)\n")
        do {
            try process.run()
            self.process = process
            self.activity = activity
            name = switch executable.lastPathComponent {
            case "make": "Build"
            case "env": arguments.first ?? "env"
            // The one-app build's game is the app's own program.
            case _ where arguments.first == GameInstall.gameArgument: "zelda3"
            default: executable.lastPathComponent
            }
            lastResult = nil
            lastFailed = false
        } catch {
            append("Could not start \(executable.lastPathComponent): \(error.localizedDescription)\n")
            self.activity = .idle
        }
    }

    private func finish(status: Int32, signalled: Bool) {
        if signalled {
            lastResult = "\(name) stopped (signal \(status))."
        } else if status == 0 {
            lastResult = activity == .playing ? "zelda3 quit normally." : "\(name) finished."
        } else {
            lastResult = "\(name) exited with code \(status)."
        }
        lastFailed = signalled || status != 0
        append("[\(lastResult!)]\n")
        process = nil
        if activity == .playing, let synced { Task { await syncSaves(synced, log: true) } }
        activity = .idle
        onFinish?()
        if let completion {
            self.completion = nil
            completion(status == 0 && !signalled)
        }
    }

    private func append(_ text: String) {
        output += text
        if output.utf8.count > Self.outputLimit {
            output = String(output.suffix(Self.outputLimit / 2))
        }
    }
}
