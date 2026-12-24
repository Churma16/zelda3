// The app's own screens, in SwiftUI. `Host.h` declares these functions for `main.c`.
import LauncherCore
import SwiftUI

/// The app's one scene.
@MainActor var appScene: UIWindowScene? { UIApplication.shared.connectedScenes.compactMap { $0 as? UIWindowScene }.first }

/// The view that SDL2 draws the game in.
@MainActor var gameView: UIView? { appScene?.keyWindow?.rootViewController?.view }

/// Waits until the app has its scene. SDL2 starts `main` from a timer, and at some starts that
/// is before the scene comes (seen in the Apple TV simulator: 140 ms before). A window from
/// before the scene never shows, and a screen of the app's own needs the scene.
@_cdecl("Host_WaitForScene")
public func hostWaitForScene() {
    MainActor.assumeIsolated {
        while appScene == nil { RunLoop.current.run(mode: .default, before: Date(timeIntervalSinceNow: 0.01)) }
    }
}

/// The game's folder, which `main.c` makes the current folder (`kGameFolder` there).
#if os(tvOS)
let gameFolder = URL.cachesDirectory
#else
let gameFolder = URL.documentsDirectory
#endif

/// Shows a screen of the app's own in a window, until the screen calls `done`. main.c waits
/// here, as it waits in the game's loop later: the screen runs from this loop.
@MainActor private func show<Screen: View>(_ screen: (_ done: @escaping () -> Void) -> Screen) {
    guard let scene = appScene else { return }
    let window = UIWindow(windowScene: scene)
    var done = false
    window.rootViewController = UIHostingController(rootView: screen { done = true })
    window.makeKeyAndVisible()
    while !done { RunLoop.current.run(mode: .default, before: .distantFuture) }
    window.isHidden = true
}

/// The app's setup, when the game's folder has no game data. Then the folder has what the
/// game needs to make or read its data, and the same first settings as the Mac's setup.
/// The data screen shows until the game data came from iCloud, or on an iPhone or an iPad until
/// the player chose the ROM.
@_cdecl("Host_Setup")
public func hostSetup() {
    let install = GameInstall(folder: gameFolder)
    MainActor.assumeIsolated {
        // The player can also put the ROM in the folder with the Files app.
        if !FileManager.default.fileExists(atPath: "zelda3.sfc") { show { DataScreen(install: install, done: $0) } }
        #if os(tvOS)
        install.keepSettings()
        #endif
        try? install.writeFirstSettings()
    }
}

/// The game data and iCloud (`GameCloud`). A device with the ROM made its own file, and gives
/// it. A device with no ROM (every Apple TV) got its file there. It asks once for a file that
/// differs from its own, and the game reads that one at its next start.
@MainActor private func syncGameData() {
    let install = GameInstall(folder: gameFolder)
    guard install.rom == nil else { return GameCloud.share(install.assets) { fputs("iCloud: \($0)\n", stderr) } }
    guard !askedForData else { return }
    askedForData = true
    Task { if (try? await GameCloud.get(install.assets)) == .copied { fputs("iCloud: new game data for the next start\n", stderr) } }
}

@MainActor private final class Flag { var done = false }
@MainActor private var askedForData = false
#if !os(tvOS)
/// The watch on the iCloud folder. `newsSync` is true while a sync for its news waits or runs,
/// `newsAgain` when more news came in that time: the sync can be past the file the news is about.
@MainActor private var cloudWatch: NSMetadataQuery?
@MainActor private var newsSync = false
@MainActor private var newsAgain = false

@MainActor private func cloudNews() {
    guard !newsSync else { newsAgain = true; return }
    newsSync = true
    newsAgain = false
    hostSyncSaves(0)
}
#endif

/// Syncs the game's saves with iCloud (`SaveSync.runAll`: the app's folder in iCloud Drive on
/// the iPad, and CloudKit, which is all that the Apple TV has). It waits up to `wait` seconds
/// for the end. When the sync changed a save, the game loads its saves again. The app stays
/// awake in the background until the sync ends.
@_cdecl("Host_SyncSaves")
public func hostSyncSaves(_ wait: Double) {
    MainActor.assumeIsolated {
        syncGameData()
        let install = GameInstall(folder: gameFolder)
        #if os(tvOS)
        install.keepSettings()
        #endif
        // A download of the orchestral music that the last run did not finish.
        let settings = SettingsStore(install: install)
        if settings.musicMode != nil { CloudMusic.shared.update(settings) }
        CloudSprites.shared.update(install)
        #if !os(tvOS)
        // A save from another device can come at any time: sync again at each news of the folder.
        if cloudWatch == nil { cloudWatch = SaveSync.watchCloud(news: cloudNews) }
        #endif
        let flag = Flag()
        let task = UIApplication.shared.beginBackgroundTask()
        Task {
            let report = await SaveSync.runAll(saves: gameFolder.appending(path: "saves", directoryHint: .isDirectory))
            let synced = report.available ? "saves synced, \(report.changed.count) newer here" : "not available"
            fputs("iCloud: \(report.problem ?? synced)\n", stderr)
            if !report.changed.isEmpty { Zelda3_Autosave(true) }
            flag.done = true
            #if !os(tvOS)
            newsSync = false
            if newsAgain { cloudNews() }
            #endif
            UIApplication.shared.endBackgroundTask(task)
        }
        let limit = Date(timeIntervalSinceNow: wait)
        // The game reads Link's sprite when it starts, so wait for one that is not here yet.
        let look = settings.spriteNow
        let hasLook = { look.isEmpty || !CloudSprites.shared.busy || FileManager.default.fileExists(atPath: look) }
        while !(flag.done && hasLook()) && Date() < limit { RunLoop.current.run(mode: .default, before: limit) }
    }
}

private let gold = Color(red: 1.0, green: 0.84, blue: 0.38)

/// The look of the setup screens: the game's title, then `content`.
private struct SetupScreen<Content: View>: View {
    @ViewBuilder let content: Content

    var body: some View {
        VStack(spacing: 18) {
            Text("THE LEGEND OF ZELDA").font(.headline).tracking(8).foregroundStyle(gold)
            Text("A Link to the Past").font(.system(size: titleSize, weight: .bold, design: .serif)).foregroundStyle(.white)
            content
        }
        .padding(40)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .background(LinearGradient(colors: [Color(red: 0.05, green: 0.2, blue: 0.15), Color(red: 0.01, green: 0.06, blue: 0.05)],
                                   startPoint: .top, endPoint: .bottom))
        .ignoresSafeArea()
    }
}

#if os(tvOS)
private let titleSize = 96.0
private let signIn = "This Apple TV is not signed in to iCloud.\nSign in at Settings, Users and Accounts."
#else
private let titleSize = 54.0
private let signIn = "This device is not signed in to iCloud."
#endif

/// Waits for the game data from iCloud (`GameCloud`), and tells the player what is missing. On
/// an iPhone or an iPad the player can choose the ROM in place of that.
private struct DataScreen: View {
    let install: GameInstall
    let done: () -> Void
    @State private var note = "Getting the game data from iCloud…"
    @State private var choosing = false

    var body: some View {
        SetupScreen {
            ProgressView().padding(.top, 12)
            Text(note).multilineTextAlignment(.center).foregroundStyle(.white.opacity(0.75))
            #if !os(tvOS)
            RomButton(install: install, choosing: $choosing, done: done)
            #endif
        }
        // The Mac or another device can give the data at any time, so ask until it is there. The
        // game must not start under the open file picker.
        .task(id: choosing) {
            while !choosing, !Task.isCancelled {
                do {
                    switch try await GameCloud.get(install.assets) {
                    case .same, .copied: if !choosing { return done() }
                    case .missing: note = "iCloud has no game data yet.\nOpen the game on your Mac or iPad once, with the same Apple Account."
                    case .noAccount: note = signIn
                    }
                } catch {
                    if !Task.isCancelled { note = error.localizedDescription }
                }
                try? await Task.sleep(for: .seconds(5))
            }
        }
    }
}

#if !os(tvOS)
private struct RomButton: View {
    let install: GameInstall
    @Binding var choosing: Bool
    let done: () -> Void
    @State private var problem: String?

    var body: some View {
        Text(problem ?? "Or use your own copy of the ROM: \(RomCheck.title)")
            .multilineTextAlignment(.center).foregroundStyle(problem == nil ? .white.opacity(0.75) : Color(red: 1.0, green: 0.55, blue: 0.5))
        Button { choosing = true } label: {
            Text("Choose ROM…").font(.title3.weight(.semibold)).padding(.horizontal, 22).padding(.vertical, 8)
        }
        .buttonStyle(.borderedProminent).tint(gold).foregroundStyle(Color(red: 0.2, green: 0.12, blue: 0.0))
        .fileImporter(isPresented: $choosing, allowedContentTypes: [.data]) { result in
            guard case .success(let url) = result else { return }
            problem = use(url)
            if problem == nil { done() }
        }
    }

    /// Sets the game's folder up with the ROM (`GameInstall.install`). Returns the problem, or nil.
    private func use(_ rom: URL) -> String? {
        let scoped = rom.startAccessingSecurityScopedResource()
        defer { if scoped { rom.stopAccessingSecurityScopedResource() } }
        // The file can be in iCloud Drive or another cloud folder and not on this device yet. The
        // coordinated read brings it here first.
        var check = Result<RomCheck, Error>.success(.unreadable)
        var failure: NSError?
        NSFileCoordinator().coordinate(readingItemAt: rom, options: [], error: &failure) { file in
            check = Result { try install.install(rom: file) }
        }
        if let failure { return failure.localizedDescription }
        switch check {
        case .success(.valid): return nil
        case .success(.wrongVersion): return "This is not the US version, so the game cannot use it."
        case .success(.unreadable): return "This file cannot be read."
        case .failure(let error): return error.localizedDescription
        }
    }
}
#endif
