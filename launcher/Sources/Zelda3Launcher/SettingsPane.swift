import AppKit
import LauncherCore
import SwiftUI
import UniformTypeIdentifiers

/// One `[section]` of the settings file as a form.
struct SettingsPane: View {
    let section: IniSection
    @Environment(SettingsStore.self) private var store
    @Environment(AppModel.self) private var model
    @Environment(\.appearsActive) private var appearsActive

    var body: some View {
        Form {
            ForEach(SettingsSchema.groups(in: section), id: \.name) { group in
                Section(group.name) {
                    GroupRows(settings: group.settings)
                }
            }
            Section {
                HStack {
                    if section == .keyMap {
                        Text("Click a key, then press the new key. Escape cancels.")
                            .foregroundStyle(.secondary)
                    } else if section == .gamepadMap {
                        Text("Click a button, then press the new one on the controller. Escape cancels.")
                            .foregroundStyle(.secondary)
                    }
                    Spacer()
                    Button("Reset \(section.title) to Defaults") { store.resetSection(section) }
                        .disabled(store.modifiedCount(in: section) == 0)
                }
            }
        }
        .formStyle(.grouped)
        .navigationTitle(section.title)
        .task(id: appearsActive) {
            if section == .gamepadMap, appearsActive { await model.keyCapture.readPads() }
        }
    }
}

/// Lays out a group: key lists that share labels (load, save and replay slots)
/// become one table, other settings get one row each.
private struct GroupRows: View {
    let settings: [Setting]

    var body: some View {
        if let labels = sharedSlotLabels {
            SlotTable(settings: settings, labels: labels)
        } else {
            ForEach(settings) { SettingRow(setting: $0) }
        }
    }

    private var sharedSlotLabels: [String]? {
        guard settings.count > 1 else { return nil }
        let lists = settings.compactMap { setting -> [String]? in
            if case .keys(let labels) = setting.kind, labels.count > 1 { return labels }
            return nil
        }
        guard lists.count == settings.count, Set(lists).count == 1 else { return nil }
        return lists[0]
    }
}

struct SettingRow: View {
    let setting: Setting
    @Environment(SettingsStore.self) private var store

    var body: some View {
        switch setting.kind {
        case .toggle(let numericOnly):
            Toggle(isOn: Binding(
                get: { parseIniBool(store.value(setting), numericOnly: numericOnly) },
                set: { store.set(setting, to: $0 ? "1" : "0") }
            )) { RowLabel(setting: setting) }

        case .choice(let choices):
            Picker(selection: stringBinding) {
                ForEach(withCurrent(choices), id: \.value) { Text($0.label).tag($0.value) }
            } label: { RowLabel(setting: setting) }

        case .integer(let range, let unit):
            let number = Binding<Int>(
                get: { Int(store.value(setting)) ?? range.lowerBound },
                set: { store.set(setting, to: String($0)) }
            )
            LabeledContent {
                Stepper(value: number, in: range) {
                    Text("\(number.wrappedValue)\(unit)").monospacedDigit()
                }
            } label: { RowLabel(setting: setting) }

        case .percent:
            let percent = Binding<Double>(
                get: { Double(store.value(setting).filter(\.isNumber)) ?? 100 },
                set: { store.set(setting, to: "\(Int($0.rounded()))%") }
            )
            LabeledContent {
                HStack {
                    Slider(value: percent, in: 0...100, step: 5).frame(width: 180)
                    Text("\(Int(percent.wrappedValue))%").monospacedDigit().frame(width: 44, alignment: .trailing)
                }
            } label: { RowLabel(setting: setting) }

        case .windowSize:
            WindowSizeEditor(setting: setting)

        case .aspectRatio:
            AspectRatioEditor(setting: setting)

        case .file(let extensions):
            FilePathRow(setting: setting, extensions: extensions)

        case .text(let placeholder):
            LabeledContent {
                CommitTextField(placeholder: placeholder, value: store.value(setting)) { store.set(setting, to: $0) }
                    .textFieldStyle(.roundedBorder)
                    .frame(width: 220)
            } label: { RowLabel(setting: setting) }

        case .keys(let labels):
            if labels.count == 1 {
                LabeledContent {
                    KeyBindingButton(setting: setting, index: 0)
                } label: { RowLabel(setting: setting) }
            } else {
                RowLabel(setting: setting)
                ForEach(Array(labels.enumerated()), id: \.offset) { index, label in
                    LabeledContent(label) { KeyBindingButton(setting: setting, index: index) }
                }
            }

        case .gamepad(let labels):
            RowLabel(setting: setting)
            ForEach(Array(labels.enumerated()), id: \.offset) { index, label in
                GamepadButton(setting: setting, index: index, label: label, count: labels.count)
            }
        }
    }

    private var stringBinding: Binding<String> {
        Binding(get: { store.value(setting) }, set: { store.set(setting, to: $0) })
    }

    /// Keeps a hand-written value that is not one of the choices.
    private func withCurrent(_ choices: [Choice]) -> [Choice] {
        let current = store.value(setting)
        if choices.contains(where: { $0.value == current }) { return choices }
        return choices + [Choice(current, current.isEmpty ? "Not set" : "\(current) (custom)")]
    }
}

/// The setting's name, a reset button when it differs from the default, and its help text.
struct RowLabel: View {
    let setting: Setting
    var title: String?
    @Environment(SettingsStore.self) private var store

    var body: some View {
        // A list setting that fills its whole group (Controller) already has the
        // group name as its header, so show only its help text.
        let showsTitle = title != nil || setting.label != setting.group || !isList
        VStack(alignment: .leading, spacing: 2) {
            HStack(spacing: 6) {
                if showsTitle {
                    Text(title ?? setting.label)
                } else if let help = setting.help {
                    Text(help).foregroundStyle(.secondary)
                }
                if store.isModified(setting) {
                    Button { store.reset(setting) } label: {
                        Image(systemName: "arrow.uturn.backward.circle.fill")
                    }
                    .buttonStyle(.borderless)
                    .foregroundStyle(.secondary)
                    .help(resetHelp)
                }
            }
            if showsTitle, let help = setting.help {
                Text(help).font(.callout).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
            }
        }
    }

    private var isList: Bool {
        switch setting.kind {
        case .keys(let labels), .gamepad(let labels): labels.count > 1
        default: false
        }
    }

    private var resetHelp: String {
        let value = store.defaultValue(setting)
        return value.isEmpty ? "Reset to the default (not set)" : "Reset to the default: \(value)"
    }
}

// MARK: - Key bindings

/// Shows one key of a key list. Click it, then press the new key.
struct KeyBindingButton: View {
    let setting: Setting
    let index: Int
    @Environment(SettingsStore.self) private var store
    @Environment(AppModel.self) private var model

    var body: some View {
        let keys = splitList(store.value(setting), count: count)
        let key = keys[index]
        let id = "\(setting.id).\(index)"
        let recording = model.keyCapture.activeID == id
        let duplicate = !key.isEmpty && store.duplicateKeys.contains(KeyNames.normalized(key))

        HStack(spacing: 4) {
            Button {
                if recording {
                    model.keyCapture.end()
                } else {
                    model.keyCapture.begin(id: id) { store.set(setting, to: replacing(index, in: keys, with: $0)) }
                }
            } label: {
                Text(recording ? model.keyCapture.prompt : (key.isEmpty ? "None" : KeyNames.display(key)))
                    .foregroundStyle(recording ? Color.accentColor : (key.isEmpty ? .secondary : (duplicate ? .red : .primary)))
                    .frame(minWidth: 110)
            }
            .help(duplicate ? "This key is also bound to another command. The game uses only the first one."
                            : "Click, then press a key. Escape cancels.")
            Button {
                store.set(setting, to: replacing(index, in: keys, with: ""))
            } label: {
                Image(systemName: "xmark.circle.fill")
            }
            .buttonStyle(.borderless)
            .foregroundStyle(.tertiary)
            .opacity(key.isEmpty ? 0 : 1)
            .disabled(key.isEmpty)
            .help("Remove this key")
        }
    }

    private var count: Int {
        if case .keys(let labels) = setting.kind { return labels.count }
        return 1
    }

    private func replacing(_ index: Int, in keys: [String], with key: String) -> String {
        var keys = keys
        keys[index] = key
        return joinList(keys)
    }
}

/// Load, save and replay slots side by side.
private struct SlotTable: View {
    let settings: [Setting]
    let labels: [String]

    var body: some View {
        Grid(alignment: .leading, horizontalSpacing: 16, verticalSpacing: 6) {
            GridRow {
                Text("")
                ForEach(settings) { setting in
                    RowLabel(setting: setting, title: setting.label).font(.headline)
                }
            }
            Divider().gridCellUnsizedAxes(.horizontal)
            ForEach(Array(labels.enumerated()), id: \.offset) { index, label in
                GridRow {
                    Text(label).foregroundStyle(.secondary)
                    ForEach(settings) { setting in
                        KeyBindingButton(setting: setting, index: index)
                    }
                }
            }
        }
        .padding(.vertical, 4)
    }
}

/// Shows the controller button for one button of the game. Click it, then press the new one, or
/// choose it from the menu.
private struct GamepadButton: View {
    let setting: Setting
    let index: Int
    let label: String
    let count: Int
    @Environment(SettingsStore.self) private var store
    @Environment(AppModel.self) private var model

    var body: some View {
        let buttons = splitList(store.value(setting), count: count).map(GamepadButtons.canonical)
        let current = buttons[index]
        let id = "\(setting.id).\(index)"
        let recording = model.keyCapture.activeID == id
        let title = current.isEmpty ? "None" : GamepadButtons.all.first { $0.value == current }?.label ?? current
        let assign = { store.set(setting, to: joinList(GamepadButtons.assign($0, to: index, in: buttons))) }

        LabeledContent(label) {
            Menu(recording ? model.keyCapture.prompt : title) {
                ForEach(GamepadButtons.all + [Choice("", "None")], id: \.value) { choice in
                    Button(choice.label) { assign(choice.value) }
                }
            } primaryAction: {
                model.keyCapture.begin(id: id, pad: true, commit: assign)
            }
            .fixedSize()
            .help("Click, then press a button on the controller. Escape cancels.")
        }
    }
}

// MARK: - Composite values

private struct AspectRatioEditor: View {
    let setting: Setting
    @Environment(SettingsStore.self) private var store

    var body: some View {
        let ratio = AspectRatio(store.value(setting))
        let binding = { (keyPath: WritableKeyPath<AspectRatio, Bool>) in
            Binding<Bool>(
                get: { ratio[keyPath: keyPath] },
                set: { var next = ratio; next[keyPath: keyPath] = $0; store.set(setting, to: next.value) }
            )
        }

        Picker(selection: Binding(
            get: { ratio.ratio },
            set: { var next = ratio; next.ratio = $0; store.set(setting, to: next.value) }
        )) {
            ForEach(AspectRatio.ratios, id: \.self) { Text($0 == "4:3" ? "4:3 (original)" : $0).tag($0) }
        } label: { RowLabel(setting: setting) }
        .pickerStyle(.segmented)

        options(binding)
    }

    @ViewBuilder
    private func options(_ binding: (WritableKeyPath<AspectRatio, Bool>) -> Binding<Bool>) -> some View {
        let ratio = AspectRatio(store.value(setting))

        Toggle(isOn: binding(\.extendY)) {
            Text("Show 240 lines instead of 224")
            Text("Shows a little more at the top and bottom.")
        }
        Toggle(isOn: binding(\.unchangedSprites)) {
            Text("Keep the original sprite behavior")
            Text("Enemies appear and vanish as in the original game. Keeps replays compatible.")
        }
        .disabled(!ratio.isWidescreen)
        Toggle(isOn: binding(\.noVisualFixes)) {
            Text("Skip widescreen graphics fixes")
            Text("Leaves some graphics glitches (for example with the Cape) as they are.")
        }
        .disabled(!ratio.isWidescreen)
    }
}

private struct WindowSizeEditor: View {
    let setting: Setting
    @Environment(SettingsStore.self) private var store

    var body: some View {
        let size = WindowSize(store.value(setting))
        Picker(selection: Binding(
            get: { size.isAuto },
            set: { store.set(setting, to: $0 ? "Auto" : WindowSize(width: 1024, height: 896).value) }
        )) {
            Text("Auto").tag(true)
            Text("Custom").tag(false)
        } label: { RowLabel(setting: setting) }
        .pickerStyle(.segmented)

        if !size.isAuto {
            LabeledContent("Width × height") {
                HStack(spacing: 6) {
                    TextField("Width", value: Binding(
                        get: { size.width ?? 1024 },
                        set: { store.set(setting, to: WindowSize(width: max($0, 64), height: size.height).value) }
                    ), format: .number.grouping(.never))
                    .frame(width: 70)
                    Text("×")
                    TextField("Height", value: Binding(
                        get: { size.height ?? 896 },
                        set: { store.set(setting, to: WindowSize(width: size.width, height: max($0, 64)).value) }
                    ), format: .number.grouping(.never))
                    .frame(width: 70)
                }
                .multilineTextAlignment(.trailing)
            }
        }
    }
}

/// A file setting. Files inside the game folder are saved as relative paths.
private struct FilePathRow: View {
    let setting: Setting
    let extensions: [String]
    @Environment(SettingsStore.self) private var store

    var body: some View {
        let path = store.value(setting)
        LabeledContent {
            HStack(spacing: 6) {
                Text(path.isEmpty ? "None" : path)
                    .foregroundStyle(path.isEmpty ? .secondary : .primary)
                    .lineLimit(1)
                    .truncationMode(.middle)
                    .frame(maxWidth: 260, alignment: .trailing)
                    .help(path)
                Button("Choose…") { chooseFile(extensions, for: setting, in: store) }
                if !path.isEmpty {
                    Button { store.set(setting, to: "") } label: { Image(systemName: "xmark.circle.fill") }
                        .buttonStyle(.borderless)
                        .foregroundStyle(.tertiary)
                        .help("Remove")
                }
            }
        } label: { RowLabel(setting: setting) }
    }
}

/// Asks for the file of a setting. A Link sprite goes in the folder that the sprite sync has.
@MainActor func chooseFile(_ extensions: [String], for setting: Setting, in store: SettingsStore) {
    let panel = NSOpenPanel()
    panel.canChooseFiles = true
    panel.canChooseDirectories = false
    panel.allowedContentTypes = extensions.compactMap { UTType(filenameExtension: $0) }
    panel.directoryURL = store.install.folder
    panel.message = "Choose a \(extensions.map { ".\($0)" }.joined(separator: " or ")) file"
    guard panel.runModal() == .OK, let url = panel.url else { return }
    if setting.id == SettingsStore.sprite.id {
        store.addSprite(url)
        CloudSprites.shared.update(store.install)
    } else {
        store.set(setting, to: store.install.relativePath(for: url))
    }
}

/// A text field that saves on Return or when it loses focus, not on every key.
private struct CommitTextField: View {
    let placeholder: String
    let value: String
    let commit: (String) -> Void
    @State private var text = ""
    @FocusState private var focused: Bool

    var body: some View {
        TextField("", text: $text, prompt: Text(placeholder))
            .labelsHidden()
            .focused($focused)
            .onSubmit { commit(text) }
            .onChange(of: focused) { _, isFocused in
                if !isFocused { commit(text) }
            }
            .onAppear { text = value }
            .onChange(of: value) { _, newValue in
                if !focused { text = newValue }
            }
    }
}
