import LauncherCore
import SwiftUI

/// The Settings sheet: the style (Modern, Classic widescreen, Classic or Custom) and the controls.
/// Full screen is on from the first-launch setup; the Advanced window changes it. Advanced opens every setting; a change there to a setting a style manages makes
/// the style Custom.
struct BasicSettingsView: View {
    @Environment(AppModel.self) private var model
    @Environment(SettingsStore.self) private var store
    @Environment(\.openWindow) private var openWindow
    private let music = CloudMusic.shared
    private let sprites = CloudSprites.shared

    var body: some View {
        let current = store.currentPreset
        VStack(spacing: 0) {
            Form {
                Section("Style") {
                    ForEach(Preset.allCases) { preset in
                        StyleRow(title: preset.title, summary: preset.summary,
                                 badge: preset == .default ? "Default" : nil,
                                 isSelected: current == preset) { store.apply(preset) }
                    }
                    StyleRow(title: "Custom",
                             summary: current == nil
                                ? "Your own mix of settings. Change them in Advanced, or choose a style above to start again from it."
                                : "Change any setting in Advanced to make your own mix.",
                             isSelected: current == nil) { openAdvanced(.modern) }
                }
                Section("Music") {
                    Toggle(isOn: Binding(get: { store.musicMode != nil }, set: { music.turn($0, in: store) })) {
                        Text("Orchestral music")
                        Text(music.status(store))
                    }
                    Toggle(isOn: Binding(get: { music.isShared }, set: { music.share($0, from: store) })) {
                        Text("Share with iPad and Apple TV")
                        Text(music.shareStatus(store))
                    }
                    .disabled(!music.isShared && (store.musicMode == nil || store.musicFiles.all.isEmpty))
                }
                .task { music.update(store) }
                Section("Character") {
                    LabeledContent {
                        HStack {
                            Picker("Link's look", selection: Binding(get: { store.spriteNow }, set: { store.spriteNow = $0 })) {
                                ForEach(store.spriteChoices, id: \.value) { Text($0.label).tag($0.value) }
                            }
                            .labelsHidden()
                            Button("Add…") { chooseFile(["zspr"], for: SettingsStore.sprite, in: store) }
                        }
                    } label: {
                        Text("Link's look")
                        Text("Add a .zspr file for a custom sprite.")
                    }
                    Toggle(isOn: Binding(get: { sprites.isShared }, set: { sprites.share($0, from: store) })) {
                        Text("Sync sprites with iCloud")
                        Text(sprites.status(store))
                    }
                }
                Section("Controls") {
                    LabeledContent("Keys and buttons") {
                        HStack {
                            Button("Keyboard…") { openAdvanced(.settings(.keyMap)) }
                            Button("Gamepad…") { openAdvanced(.settings(.gamepadMap)) }
                        }
                    }
                }
            }
            .formStyle(.grouped)

            Divider()
            HStack {
                Button("Advanced…") { openAdvanced(.modern) }
                    .help("Every setting: the features one by one, window, rendering, sound, keys and gamepad")
                Spacer()
                if model.runner.activity == .playing {
                    Text("Changes apply the next time you play.").foregroundStyle(.secondary)
                }
                Button("Done") { model.sheet = nil }
                    .keyboardShortcut(.defaultAction)
            }
            .padding(16)
        }
        .frame(width: 580, height: 560)
    }

    private func openAdvanced(_ pane: AdvancedPane) {
        model.advancedPane = pane
        model.sheet = nil
        openWindow(id: "advanced")
    }
}

/// One style: a radio mark, its name and what it turns on.
private struct StyleRow: View {
    let title: String
    let summary: String
    var badge: String?
    let isSelected: Bool
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            HStack(alignment: .firstTextBaseline, spacing: 10) {
                Image(systemName: isSelected ? "largecircle.fill.circle" : "circle")
                    .foregroundStyle(isSelected ? Color.accentColor : .secondary)
                VStack(alignment: .leading, spacing: 3) {
                    HStack(spacing: 6) {
                        Text(title).font(.headline)
                        if let badge {
                            Text(badge)
                                .font(.caption.weight(.medium))
                                .foregroundStyle(.secondary)
                                .padding(.horizontal, 6)
                                .padding(.vertical, 1)
                                .background(.quaternary, in: Capsule())
                        }
                    }
                    Text(summary)
                        .font(.callout)
                        .foregroundStyle(.secondary)
                        .fixedSize(horizontal: false, vertical: true)
                }
                Spacer(minLength: 0)
            }
            .padding(.vertical, 2)
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .accessibilityAddTraits(isSelected ? .isSelected : [])
    }
}
