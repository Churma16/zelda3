import AppKit
import LauncherCore
import Observation

/// A pane of the Advanced Settings window.
enum AdvancedPane: Hashable {
    case game
    case settings(IniSection)
    case modern
}

/// A sheet on the launcher window.
enum LauncherSheet: String, Identifiable {
    case setup
    case settings

    var id: String { rawValue }
}

@MainActor @Observable
final class AppModel {
    private(set) var install: GameInstall?
    private(set) var store: SettingsStore?
    private(set) var status: GameInstall.Status?
    private(set) var setup: GameSetup?
    /// True once the first-launch setup finished for this game folder.
    private(set) var setupDone = false
    let runner = GameRunner()
    let keyCapture = KeyCapture()
    var sheet: LauncherSheet?
    var advancedPane: AdvancedPane = .settings(.general)

    private static let folderKey = "gameFolder"

    init() {
        runner.onFinish = { [weak self] in self?.refreshStatus() }
        openFirstGame()
        // `--setup-with-rom <path>`, for testing: runs setup with this ROM at start, with no clicks.
        if let rom = Self.argument("--setup-with-rom"), install != nil {
            showSetup()
            setup?.select(URL(filePath: rom))
            runSetup()
        }
        // `--play`, for testing: starts the game at once, with no click.
        if ProcessInfo.processInfo.arguments.contains("--play") {
            Task { play() }
        }
    }

    private func openFirstGame() {
        // `--folder <path>` opens another game folder, for testing. It is not remembered.
        if let path = Self.argument("--folder") {
            let url = URL(filePath: path, directoryHint: .isDirectory)
            if GameInstall.isGameFolder(url) {
                open(GameInstall(folder: url))
                return
            }
        }
        // `--data-folder <path>`, for testing: the one-app build keeps the game's files there,
        // not in ~/Library/Application Support/Zelda3.
        let dataFolder = Self.argument("--data-folder").map { URL(filePath: $0, directoryHint: .isDirectory) }
        let bundled = GameInstall.bundled(in: .main, folder: dataFolder ?? GameInstall.applicationSupportFolder)
        let remembered = UserDefaults.standard.string(forKey: Self.folderKey)
        if let found = GameInstall.locate(from: Bundle.main.executableURL, remembered: remembered, bundled: bundled) {
            use(found)
        }
    }

    private static func argument(_ flag: String) -> String? {
        let arguments = ProcessInfo.processInfo.arguments
        guard let index = arguments.firstIndex(of: flag), index + 1 < arguments.count else { return nil }
        return arguments[index + 1]
    }

    /// Opens a game folder. A source folder is remembered for the next start;
    /// the one-app build always finds its own game.
    func use(_ install: GameInstall) {
        if !install.isBundled {
            UserDefaults.standard.set(install.folder.path(percentEncoded: false), forKey: Self.folderKey)
        }
        open(install)
    }

    private func open(_ install: GameInstall) {
        do {
            try install.prepare()
        } catch {
            runner.note("Could not prepare \(install.folder.path(percentEncoded: false)): \(error.localizedDescription)")
        }
        self.install = install
        if Self.syncs { runner.keepSynced(install) }
        syncSprites()
        store = SettingsStore(install: install)
        setupDone = UserDefaults.standard.bool(forKey: Self.setupKey(install))
        refreshStatus()
        if !setupDone { showSetup() }
    }

    func chooseFolder() {
        let panel = NSOpenPanel()
        panel.canChooseDirectories = true
        panel.canChooseFiles = false
        panel.prompt = "Use This Folder"
        panel.message = "Choose the zelda3 folder. It holds zelda3.ini and the game's source code."
        guard panel.runModal() == .OK, let url = panel.url else { return }
        if GameInstall.isGameFolder(url) {
            use(GameInstall(folder: url))
        } else {
            let alert = NSAlert()
            alert.messageText = "This is not a zelda3 folder"
            alert.informativeText = "The folder needs zelda3.ini and either the source code or the built zelda3 game."
            alert.runModal()
        }
    }

    func refreshStatus() {
        status = install?.status()
    }

    /// Called when the app comes to the front: picks up changes made outside the launcher.
    func becameActive() {
        store?.reloadIfChangedOnDisk()
        refreshStatus()
        syncSprites()
    }

    /// `--snapshot` only reads files.
    private static let syncs = !ProcessInfo.processInfo.arguments.contains("--snapshot")

    private func syncSprites() {
        if Self.syncs, let install { CloudSprites.shared.update(install) }
    }

    // MARK: Setup

    private static func setupKey(_ install: GameInstall) -> String {
        "setupDone:" + install.folder.path(percentEncoded: false)
    }

    func showSetup() {
        guard let install else { return }
        if setup?.isRunning != true { setup = GameSetup(install: install) }
        sheet = .setup
    }

    func runSetup() {
        guard let setup, let store, let install else { return }
        Task {
            guard await setup.run(runner: runner, store: store) else { return }
            setupDone = true
            UserDefaults.standard.set(true, forKey: Self.setupKey(install))
            refreshStatus()
            if sheet == .setup { sheet = nil }
        }
    }

    // MARK: Playing

    /// The game is built and its assets are extracted.
    var isReady: Bool { status?.canPlay == true }

    var canPlay: Bool { isReady && runner.activity == .idle }

    /// The big button: find the game, set it up, play, or stop.
    func primaryAction() {
        if install == nil {
            chooseFolder()
        } else if runner.activity == .playing {
            runner.stop()
        } else if !isReady {
            showSetup()
        } else {
            play()
        }
    }

    func play() {
        guard let install, canPlay else { return }
        keyCapture.end()
        // End text editing first, so a value still in a text field gets saved.
        for window in NSApp.windows { window.makeFirstResponder(nil) }
        Task { @MainActor in
            try? await Task.sleep(for: .milliseconds(50))
            runner.play(install)
        }
    }

    func playOrStop() {
        runner.activity == .idle ? play() : runner.stop()
    }

    /// True when there is a source folder to build. The one-app build has the game inside it.
    var canBuild: Bool { install?.isBundled == false }

    func build() {
        guard let install, canBuild else { return }
        advancedPane = .game
        runner.build(install)
    }

    func revealInFinder(_ url: URL? = nil) {
        guard let url = url ?? install?.folder else { return }
        NSWorkspace.shared.activateFileViewerSelecting([url])
    }
}
