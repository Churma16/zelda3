import AppKit
import GameMode
import LauncherCore
import SwiftUI

@MainActor
final class AppDelegate: NSObject, NSApplicationDelegate {
    func applicationDidFinishLaunching(_ notification: Notification) {
        // Needed when the binary runs outside its .app bundle (`swift run`).
        NSApp.setActivationPolicy(.regular)
        NSApp.activate()
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
        true
    }
}

/// The one-app build is one program. With `--game` as its first argument it is the game,
/// and the launcher starts it that way. Without, it is the launcher.
@main
enum Main {
    @MainActor static func main() {
        if CommandLine.arguments.dropFirst().first == GameInstall.gameArgument {
            exit(GameMode_Run(CommandLine.argc, CommandLine.unsafeArgv))
        }
        // For testing `GameCloud` with no click. Each prints what it did.
        // `--cloud-game-data put <file>` or `get <file>`: gives the file to iCloud, or writes it from iCloud.
        // `--cloud-saves <folder> <zone>`: syncs a folder of saves with a zone in CloudKit.
        // `--cloud-music on|off|share|unshare|look <folder> <zone>`: the switches for the music
        // tracks of a game folder, with a zone in CloudKit.
        // `--cloud-sprites on|off|look <folder> <zone>`: the switch for the character sprites.
        // `--cloud-forget <zone>`: removes the zone.
        let arguments = CommandLine.arguments
        let test: (() async throws -> Any)? = switch Array(arguments.dropFirst()) {
        case let a where a.count == 3 && a[0] == "--cloud-game-data" && a[1] == "put": { try await GameCloud.put(URL(filePath: a[2])) }
        case let a where a.count == 3 && a[0] == "--cloud-game-data" && a[1] == "get": { try await GameCloud.get(URL(filePath: a[2])) }
        case let a where a.count == 3 && a[0] == "--cloud-saves": {
            try await GameCloud.syncSaves(URL(filePath: a[1]), zone: a[2]).map { "changed in the folder: \($0)" } ?? "noAccount"
        }
        case let a where a.count == 4 && a[0] == "--cloud-music": {
            let store = SettingsStore(install: GameInstall(folder: URL(filePath: a[2], directoryHint: .isDirectory)))
            let music = CloudMusic(zone: a[3])
            let end = {
                var last = ""
                while music.busy {
                    try await Task.sleep(for: .milliseconds(20))
                    let now = music.isShared ? music.shareStatus(store) : music.status(store)
                    if now != last { print("  \(now)"); last = now }
                }
            }
            // As the settings screen does when it opens.
            music.update(store)
            try await end()
            switch a[1] {
            case "on", "off": music.turn(a[1] == "on", in: store)
            case "share", "unshare": music.share(a[1] == "share", from: store)
            default: break
            }
            try await end()
            return "music: \(music.status(store))\nshare: \(music.isShared) \(music.shareStatus(store))"
        }
        case let a where a.count == 4 && a[0] == "--cloud-sprites": {
            let store = SettingsStore(install: GameInstall(folder: URL(filePath: a[2], directoryHint: .isDirectory)))
            let sprites = CloudSprites(zone: a[3])
            if a[1] == "look" { sprites.update(store.install) } else { sprites.share(a[1] == "on", from: store) }
            while sprites.busy { try await Task.sleep(for: .milliseconds(20)) }
            return "sprites: \(sprites.isShared) \(sprites.status(store))\nlook: \(store.spriteNow), of \(store.spriteChoices.map(\.label))"
        }
        case let a where a.count == 2 && a[0] == "--cloud-forget": { try await GameCloud.forget(zone: a[1]); return "removed" }
        default: nil
        }
        if let test {
            Task {
                do {
                    print(try await test())
                    exit(0)
                } catch {
                    print(error)
                    exit(1)
                }
            }
            dispatchMain()
        }
        // macOS keeps window state of a launcher that was killed. With that state, the next
        // launcher opened no window at all. So the launcher never reads that state.
        UserDefaults.standard.register(defaults: ["ApplePersistenceIgnoreState": true])
        Zelda3LauncherApp.main()
    }
}

struct Zelda3LauncherApp: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) private var delegate
    @State private var model = AppModel()

    var body: some Scene {
        Window("Zelda3 Launcher", id: "main") {
            LauncherView()
                .environment(model)
        }
        .windowStyle(.hiddenTitleBar)
        .windowResizability(.contentSize)
        .commands {
            CommandGroup(replacing: .newItem) {}
            CommandGroup(replacing: .appSettings) {
                SettingsMenuItems(model: model)
            }
            CommandMenu("Game") {
                Button(model.runner.activity == .playing ? "Stop" : "Play") { model.playOrStop() }
                    .keyboardShortcut("r")
                    .disabled(model.runner.activity == .building || (model.runner.activity == .idle && !model.canPlay))
                Button("Build") { model.build() }
                    .keyboardShortcut("b")
                    .disabled(!model.canBuild || model.runner.activity != .idle)
                SetupMenuItem(model: model)
                Divider()
                Button("Show Game Folder in Finder") { model.revealInFinder() }
                    .disabled(model.install == nil)
                Button("Reload Settings from Disk") { model.store?.reload() }
                    .disabled(model.store == nil)
                Button("Choose Game Folder…") { model.chooseFolder() }
                    .disabled(model.runner.activity != .idle)
            }
        }

        Window("Advanced Settings", id: "advanced") {
            AdvancedView()
                .environment(model)
        }
        .defaultSize(width: 940, height: 700)
        .commandsRemoved()
    }
}

/// Settings… opens the basic sheet on the launcher; Advanced Settings… opens the full window.
private struct SettingsMenuItems: View {
    let model: AppModel
    @Environment(\.openWindow) private var openWindow

    var body: some View {
        Button("Settings…") {
            openWindow(id: "main")
            model.sheet = .settings
        }
        .keyboardShortcut(",")
        .disabled(model.store == nil || model.setup?.isRunning == true)
        Button("Advanced Settings…") { openWindow(id: "advanced") }
            .keyboardShortcut(",", modifiers: [.command, .option])
    }
}

private struct SetupMenuItem: View {
    let model: AppModel
    @Environment(\.openWindow) private var openWindow

    var body: some View {
        Button("Run Setup…") {
            openWindow(id: "main")
            model.showSetup()
        }
        .disabled(model.install == nil || model.runner.activity != .idle)
    }
}
