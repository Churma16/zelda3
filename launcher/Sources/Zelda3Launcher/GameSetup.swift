import AppKit
import LauncherCore
import Observation
import UniformTypeIdentifiers

/// The first-launch setup. It checks the ROM the person chooses and copies it
/// into the game folder. Then it builds the game (a source folder, with `make`)
/// or runs the game inside the app to extract its assets (the one-app build).
/// Last it applies the Modern preset (`Preset.default`) and full screen. Steps
/// that are already done are skipped.
@MainActor @Observable
final class GameSetup {
    enum StepID: CaseIterable {
        case rom
        case build
        case assets
        case settings
    }

    enum StepState: Equatable {
        case waiting
        case running
        case done
        case alreadyDone
        case failed
    }

    struct Step: Identifiable, Equatable {
        let id: StepID
        let title: String
        var state: StepState
    }

    let install: GameInstall
    private(set) var rom: URL?
    private(set) var romCheck: RomCheck?
    private(set) var steps: [Step] = []
    private(set) var isRunning = false
    private(set) var failure: String?

    init(install: GameInstall) {
        self.install = install
        if let existing = install.rom { select(existing) }
        plan()
    }

    var canStart: Bool { romCheck == .valid && !isRunning }

    func chooseRom() {
        let panel = NSOpenPanel()
        panel.canChooseFiles = true
        panel.canChooseDirectories = false
        panel.allowedContentTypes = ["sfc", "smc"].compactMap { UTType(filenameExtension: $0) }
        panel.message = "Choose your copy of \(RomCheck.title)."
        panel.prompt = "Use This ROM"
        guard panel.runModal() == .OK, let url = panel.url else { return }
        select(url)
    }

    func select(_ url: URL) {
        rom = url
        romCheck = RomCheck.check(url)
        failure = nil
        plan()
    }

    /// Runs every step that is not done yet. Returns true when all of them worked.
    func run(runner: GameRunner, store: SettingsStore) async -> Bool {
        guard canStart, let rom else { return false }
        isRunning = true
        failure = nil
        defer { isRunning = false }
        plan()
        runner.note("\n== Setup ==")

        if needs(.rom) {
            mark(.rom, .running)
            do {
                try copy(rom)
            } catch {
                return fail(.rom, "Could not copy the ROM into the game folder: \(error.localizedDescription)")
            }
            mark(.rom, .done)
        }

        if needs(.build) {
            mark(.build, .running)
            if install.status().binaryBuilt == nil,
               !(await runner.run(Self.env, ["sdl2-config", "--version"], in: install.folder)) {
                return fail(.build, "SDL2 is missing. Install it with Homebrew (brew install sdl2), then try again.")
            }
            guard await runner.run(Self.make, GameRunner.makeArguments, in: install.folder) else {
                return fail(.build, "The build did not finish. The details are below.")
            }
            mark(.build, .done)
        }

        if needs(.assets) {
            mark(.assets, .running)
            guard await runner.run(install.binary, install.arguments + ["--extract-assets"], in: install.folder) else {
                return fail(.assets, "The game could not extract its graphics and sound. The details are below.")
            }
            mark(.assets, .done)
        }

        mark(.settings, .running)
        store.applyFirstLaunch()
        if let error = store.lastError { return fail(.settings, error) }
        mark(.settings, .done)
        runner.note("== Setup finished ==")
        return true
    }

    // MARK: Private

    private static let env = URL(filePath: "/usr/bin/env")
    private static let make = URL(filePath: "/usr/bin/make")

    /// Works out which steps are left, from what is in the game folder now.
    /// A source folder builds with `make`, which also extracts the assets.
    /// The one-app build only extracts them, with the game inside the app.
    private func plan() {
        let status = install.status()
        let needsBinary = status.binaryBuilt == nil
        let needsAssets = status.assetsBuilt == nil
        steps = [Step(id: .rom, title: "Copy your ROM into the game folder", state: romInPlace ? .alreadyDone : .waiting)]
        if install.isBundled {
            steps.append(Step(id: .assets, title: "Extract the game's graphics and sound",
                              state: needsAssets ? .waiting : .alreadyDone))
        } else {
            let buildTitle = switch (needsBinary, needsAssets) {
            case (true, true): "Build the game and extract its graphics and sound"
            case (false, true): "Extract the game's graphics and sound"
            default: "Build the game"
            }
            steps.append(Step(id: .build, title: buildTitle, state: needsBinary || needsAssets ? .waiting : .alreadyDone))
        }
        steps.append(Step(id: .settings, title: "Apply the Modern settings, in full screen", state: .waiting))
    }

    /// True when the game folder already holds a US ROM.
    private var romInPlace: Bool {
        guard let existing = install.rom else { return false }
        return RomCheck.check(existing) == .valid
    }

    private func needs(_ id: StepID) -> Bool {
        guard let step = steps.first(where: { $0.id == id }) else { return false }
        return step.state != .alreadyDone
    }

    private func mark(_ id: StepID, _ state: StepState) {
        if let index = steps.firstIndex(where: { $0.id == id }) { steps[index].state = state }
    }

    private func fail(_ id: StepID, _ message: String) -> Bool {
        mark(id, .failed)
        failure = message
        return false
    }

    /// Copies the ROM to `zelda3.sfc`, the name the asset extractor reads.
    /// A file already there is not a US ROM (else this step is skipped), so it goes to the Trash.
    private func copy(_ rom: URL) throws {
        let destination = install.folder.appending(path: "zelda3.sfc")
        let fm = FileManager.default
        try install.prepare()
        if fm.fileExists(atPath: destination.path(percentEncoded: false)) {
            try fm.trashItem(at: destination, resultingItemURL: nil)
        }
        try fm.copyItem(at: rom, to: destination)
    }
}
