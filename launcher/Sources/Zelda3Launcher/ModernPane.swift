import AppKit
import LauncherCore
import SwiftUI

/// The Modern pane: this version's own features, in groups by theme. A feature that misses
/// something it needs is turned off in the pane, and a line under it says what it requires.
struct ModernPane: View {
    @Environment(SettingsStore.self) private var store

    var body: some View {
        Form {
            Section {
                Text("Optional features of this version. With all of them off, the game plays exactly like the original.")
                    .foregroundStyle(.secondary)
            }
            ForEach(SettingsSchema.modernGroups(), id: \.name) { group in
                Section(group.name) {
                    ForEach(group.settings) { setting in
                        let missing = SettingsSchema.missingNeeds(setting, value: store.value)
                        SettingRow(setting: setting)
                            .disabled(!missing.isEmpty)
                        ForEach(missing) { need in
                            Label(need.text, systemImage: "info.circle")
                                .font(.callout)
                                .foregroundStyle(.secondary)
                        }
                        if setting.key == "CompanionApi" {
                            CompanionPageRow(setting: setting)
                        }
                    }
                }
            }
            Section {
                HStack {
                    Spacer()
                    Button("Reset Modern to Defaults") { store.reset(SettingsSchema.modern) }
                        .disabled(store.modifiedCount(of: SettingsSchema.modern) == 0)
                }
            }
        }
        .formStyle(.grouped)
        .navigationTitle("Modern")
    }
}

/// The companion API's live page, while the API is on.
private struct CompanionPageRow: View {
    let setting: Setting
    @Environment(SettingsStore.self) private var store
    @Environment(AppModel.self) private var model

    var body: some View {
        if let port = Int(store.value(setting)), port > 0, let url = URL(string: "http://127.0.0.1:\(port)/") {
            let playing = model.runner.activity == .playing
            LabeledContent {
                Button("Open Live Page") { NSWorkspace.shared.open(url) }
                    .disabled(!playing)
            } label: {
                VStack(alignment: .leading, spacing: 2) {
                    Text(url.absoluteString).textSelection(.enabled)
                    Text(playing ? "The game serves it now." : "Start the game, then open it.")
                        .font(.callout).foregroundStyle(.secondary)
                }
            }
        }
    }
}
