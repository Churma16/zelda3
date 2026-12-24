import LauncherCore
import SwiftUI

/// The Advanced Settings window: every setting, plus the game files and output.
struct AdvancedView: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        Group {
            if let store = model.store {
                AdvancedSplitView().environment(store)
            } else {
                ContentUnavailableView {
                    Label("Find your zelda3 folder", systemImage: "folder.badge.questionmark")
                } description: {
                    Text("Choose the folder where you cloned zelda3. It holds zelda3.ini.")
                } actions: {
                    Button("Choose Folder…") { model.chooseFolder() }
                        .buttonStyle(.borderedProminent)
                }
            }
        }
        .frame(minWidth: 780, minHeight: 540)
    }
}

private struct AdvancedSplitView: View {
    @Environment(AppModel.self) private var model
    @Environment(SettingsStore.self) private var store

    var body: some View {
        @Bindable var model = model
        NavigationSplitView {
            List(selection: $model.advancedPane) {
                Section("Settings") {
                    ForEach(IniSection.allCases) { section in
                        Label(section.title, systemImage: section.symbol)
                            .badge(store.modifiedCount(in: section))
                            .tag(AdvancedPane.settings(section))
                        if section == .features {
                            Label("Modern", systemImage: "wand.and.stars")
                                .badge(store.modifiedCount(of: SettingsSchema.modern))
                                .tag(AdvancedPane.modern)
                        }
                    }
                }
                Section("Game") {
                    Label("Files and Output", systemImage: "folder").tag(AdvancedPane.game)
                }
            }
            .navigationSplitViewColumnWidth(min: 190, ideal: 210)
        } detail: {
            switch model.advancedPane {
            case .game:
                GameStatusView()
            case .settings(let section):
                SettingsPane(section: section).id(section)
            case .modern:
                ModernPane()
            }
        }
        .toolbar {
            ToolbarItem(placement: .primaryAction) { PlayStopButton() }
        }
    }
}

struct PlayStopButton: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        switch model.runner.activity {
        case .idle:
            Button { model.play() } label: {
                Label("Play", systemImage: "play.fill")
            }
            .buttonStyle(.borderedProminent)
            .tint(.green)
            .disabled(!model.canPlay)
            .help(model.canPlay ? "Start zelda3 with these settings (⌘R)" : "Set up the game first")
        case .playing:
            Button { model.runner.stop() } label: {
                Label("Stop", systemImage: "stop.fill")
            }
            .buttonStyle(.bordered)
            .help("Quit zelda3 (autosave still runs)")
        case .building:
            HStack(spacing: 8) {
                ProgressView().controlSize(.small)
                Text("Building…").foregroundStyle(.secondary)
                Button("Stop") { model.runner.stop() }
            }
        }
    }
}
