import AppKit
import LauncherCore
import SwiftUI

/// The game files, your settings file, and the output of the last run or build.
struct GameStatusView: View {
    @Environment(AppModel.self) private var model
    @Environment(SettingsStore.self) private var store
    @Environment(\.openWindow) private var openWindow
    @State private var confirmRestore = false

    var body: some View {
        Form {
            if model.runner.activity == .playing || store.lastError != nil {
                Section {
                    if model.runner.activity == .playing {
                        Label("zelda3 is running. Settings changes apply the next time you start it.",
                              systemImage: "info.circle")
                            .foregroundStyle(.secondary)
                    }
                    if let error = store.lastError {
                        Label(error, systemImage: "exclamationmark.triangle.fill").foregroundStyle(.red)
                    }
                }
            }

            Section {
                StatusRow(ok: true, title: "Game folder", detail: abbreviated(store.install.folder)) {
                    Button("Show in Finder") { model.revealInFinder() }
                    Button("Change…") { model.chooseFolder() }
                        .disabled(model.runner.activity != .idle)
                }
                gameRow
                assetsRow
                romRow
            } header: {
                HStack {
                    Text("Game files")
                    Spacer()
                    Button("Run Setup Again…") {
                        openWindow(id: "main")
                        model.showSetup()
                    }
                        .buttonStyle(.borderless)
                        .disabled(model.runner.activity != .idle)
                }
            }

            Section("Your settings") {
                StatusRow(ok: true, title: "Settings file", detail: settingsDetail) {
                    if store.hasUserFile {
                        Button("Show in Finder") { model.revealInFinder(store.install.userIni) }
                        Button("Restore Defaults…") { confirmRestore = true }
                    }
                }
                StatusRow(ok: true, title: "Save states", detail: savesDetail) {
                    Button("Show in Finder") { model.revealInFinder(store.install.saves) }
                }
                StatusRow(ok: !model.runner.syncFailed, title: "iCloud",
                          detail: model.runner.syncNote ?? "Your saves sync when you start and quit the game.") {}
            }

            Section {
                LogView(text: model.runner.output).frame(minHeight: 140, maxHeight: 260)
            } header: {
                HStack {
                    Text("Output")
                    if let result = model.runner.lastResult {
                        Text("· \(result)").foregroundStyle(.secondary)
                    }
                    Spacer()
                    Button("Clear") { model.runner.clearOutput() }
                        .buttonStyle(.borderless)
                        .disabled(model.runner.output.isEmpty)
                }
            }
        }
        .formStyle(.grouped)
        .navigationTitle("Game")
        .confirmationDialog("Restore all default settings?", isPresented: $confirmRestore) {
            Button("Move zelda3.user.ini to Trash", role: .destructive) { store.restoreAllDefaults() }
        } message: {
            Text("The game goes back to the settings in zelda3.ini. You can get your file back from the Trash.")
        }
    }

    // MARK: Rows

    @ViewBuilder private var gameRow: some View {
        if store.install.isBundled {
            StatusRow(ok: model.status?.binaryBuilt != nil, title: "Game",
                      detail: model.status?.binaryBuilt != nil ? "Inside the app" : "Missing from the app") {}
        } else {
            StatusRow(ok: model.status?.binaryBuilt != nil, title: "Game",
                      detail: model.status?.binaryBuilt.map { "Built \(dated($0))" } ?? "Not built yet. Click Build.") {
                Button("Build") { model.build() }
                    .disabled(model.runner.activity != .idle)
                    .help("Run make in the game folder (⌘B)")
            }
        }
    }

    private var assetsRow: some View {
        let detail: String
        if let date = model.status?.assetsBuilt {
            detail = "zelda3_assets.dat, extracted \(dated(date))"
        } else if store.install.isBundled {
            detail = "Missing. Run Setup Again to extract them from your ROM."
        } else if model.status?.hasRom == true {
            detail = "Missing. Build extracts them from your ROM."
        } else {
            detail = "Missing. Put your US ROM in the game folder as zelda3.sfc, then click Build."
        }
        return StatusRow(ok: model.status?.assetsBuilt != nil, title: "Assets", detail: detail) {}
    }

    private var romRow: some View {
        let hasRom = model.status?.hasRom == true
        let needed = model.status?.assetsBuilt == nil
        return StatusRow(ok: hasRom || !needed, title: "ROM",
                         detail: hasRom ? "\(store.install.rom?.lastPathComponent ?? "zelda3.sfc") found"
                                        : "Not in the folder. Only needed to extract the assets.") {}
    }

    private var settingsDetail: String {
        guard store.hasUserFile else { return "Using the defaults in zelda3.ini. Your first change creates zelda3.user.ini." }
        let changed = store.modifiedCount(of: SettingsSchema.all)
        let saved = store.lastSaved.map { " Saved \(dated($0))." } ?? ""
        return "zelda3.user.ini, \(changed) \(changed == 1 ? "setting" : "settings") changed from the defaults.\(saved)"
    }

    private var savesDetail: String {
        let count = model.status?.saveStateCount ?? 0
        return count == 0 ? "None yet. Shift+F1 to F10 saves a state while you play." : "\(count) in the saves folder"
    }

    private func dated(_ date: Date) -> String {
        date.formatted(date: .abbreviated, time: .shortened)
    }

    private func abbreviated(_ url: URL) -> String {
        let home = FileManager.default.homeDirectoryForCurrentUser.path(percentEncoded: false)
        let path = url.path(percentEncoded: false)
        return path.hasPrefix(home) ? "~/" + path.dropFirst(home.count).trimmingCharacters(in: CharacterSet(charactersIn: "/")) : path
    }
}

struct StatusRow<Actions: View>: View {
    let ok: Bool
    let title: String
    let detail: String
    @ViewBuilder let actions: Actions

    var body: some View {
        HStack(alignment: .firstTextBaseline, spacing: 10) {
            Image(systemName: ok ? "checkmark.circle.fill" : "exclamationmark.triangle.fill")
                .foregroundStyle(ok ? .green : .orange)
            VStack(alignment: .leading, spacing: 2) {
                Text(title)
                Text(detail).font(.callout).foregroundStyle(.secondary)
            }
            Spacer()
            actions
        }
    }
}
