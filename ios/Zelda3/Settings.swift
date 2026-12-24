// The settings screen over the game. `Host.h` declares these functions for the game's loop.
import Combine
import LauncherCore
import SwiftUI

// The player opens the screen with the Settings entry of the game's start menu
// (`src/modern_menu.c`), which needs no touch. Each device also has a way of its own that works
// in every style and on every screen of the game: the gear button on the iPad, and the Siri
// Remote on the Apple TV.
#if os(tvOS)
import GameController

/// The Siri Remote's Play/Pause button asks for the settings. The remote is no controller of
/// the game (`main.c`), so the game does nothing with the button. tvOS gives the press in one
/// of two ways. A real remote is a game controller, and SDL2's view controller takes the game
/// controllers out of the presses that views get, so the app reads the button itself. The
/// simulator's remote is no game controller, and its press comes to the game's window.
@MainActor private var remoteDown = false
@MainActor private var remotePressed = false
/// The game's window that has the press recognizer. The game makes a new window at each start.
@MainActor private weak var remoteWindow: UIWindow?
@MainActor private let remoteTap = RemoteTap()

private final class RemoteTap: NSObject {
    @MainActor @objc func pressed() { remotePressed = true }
}

/// The game's loop asks this each frame. True once at a new press of Play/Pause on the remote.
@_cdecl("Host_WantsSettings")
public func hostWantsSettings() -> Bool {
    MainActor.assumeIsolated {
        if let window = appScene?.keyWindow, window !== remoteWindow {
            let recognizer = UITapGestureRecognizer(target: remoteTap, action: #selector(RemoteTap.pressed))
            recognizer.allowedPressTypes = [NSNumber(value: UIPress.PressType.playPause.rawValue)]
            window.addGestureRecognizer(recognizer)
            remoteWindow = window
        }
        let down = GCController.controllers().contains { $0.extendedGamepad == nil && $0.microGamepad?.buttonX.isPressed == true }
        defer { (remoteDown, remotePressed) = (down, false) }
        return remotePressed || (down && !remoteDown)
    }
}

/// The settings panel's largest size, and how dark the game is behind it. A list on tvOS has
/// no ground of its own, so the game must be dark enough to read the text.
private let panel = CGSize(width: 1280, height: 960)
private let dim = 0.85
private let margin = 24.0
#else
private let panel = CGSize(width: 640, height: 780)
private let dim = 0.5
/// Small, for an iPhone on its side.
private let margin = 12.0

/// The gear button, in the game's view over the game.
@MainActor private let gear: UIButton = {
    var look = UIButton.Configuration.filled()
    look.image = UIImage(systemName: "gearshape.fill")
    look.preferredSymbolConfigurationForImage = .init(textStyle: .title2)
    look.baseBackgroundColor = .black.withAlphaComponent(0.55)
    look.cornerStyle = .capsule
    let gear = UIButton(configuration: look, primaryAction: UIAction { _ in settingsWanted = true })
    gear.accessibilityLabel = "Settings"
    gear.translatesAutoresizingMaskIntoConstraints = false
    return gear
}()
/// When the gear button hides. Nil before the game's first frame.
@MainActor private var gearUntil: Double?
@MainActor private var settingsWanted = false

/// The game's loop asks this each frame. The gear button shows for a few seconds when the game
/// starts and after each touch on the game. True once after the player touched the gear.
@_cdecl("Host_WantsSettings")
public func hostWantsSettings() -> Bool {
    MainActor.assumeIsolated {
        let now = CACurrentMediaTime()
        if Host_Touched() || gearUntil == nil {
            gearUntil = now + 4
            showGear()
        } else if !gear.isHidden, now > gearUntil! {
            gear.isHidden = true
        }
        defer { settingsWanted = false }
        return settingsWanted
    }
}

@MainActor private func showGear() {
    // The game makes a new window at each start.
    if let game = gameView, gear.superview !== game {
        game.addSubview(gear)
        NSLayoutConstraint.activate([
            gear.topAnchor.constraint(equalTo: game.topAnchor, constant: 20),
            gear.trailingAnchor.constraint(equalTo: game.safeAreaLayoutGuide.trailingAnchor, constant: -20),
            gear.widthAnchor.constraint(equalToConstant: 52), gear.heightAnchor.constraint(equalToConstant: 52),
        ])
    }
    gear.isHidden = false
}
#endif

/// Shows the settings screen until the player closes it. The game's loop waits here, as it waits
/// in `Host_Setup`. True when the settings file changed: the game then starts again to read it.
@_cdecl("Host_Settings")
public func hostSettings() -> Bool {
    MainActor.assumeIsolated {
        guard let scene = appScene else { return false }
        #if !os(tvOS)
        gear.isHidden = true
        #endif
        let game = scene.keyWindow
        let store = SettingsStore(install: GameInstall(folder: URL(filePath: FileManager.default.currentDirectoryPath, directoryHint: .isDirectory)))
        let before = store.document
        let window = UIWindow(windowScene: scene)
        var done = false
        window.rootViewController = UIHostingController(rootView: SettingsScreen { done = true }.environment(store))
        window.rootViewController?.view.backgroundColor = .clear
        window.makeKeyAndVisible()
        while !done {
            // As SDL2 runs the loop for the game: the default mode, then the mode of a scroll.
            RunLoop.current.run(mode: .default, before: Date(timeIntervalSinceNow: 0.005))
            while CFRunLoopRunInMode(CFRunLoopMode(RunLoop.Mode.tracking.rawValue as CFString), 0, true) == .handledSource {}
        }
        window.isHidden = true
        game?.makeKey()
        // The button that closed the screen is still down. The game must not take it as a new
        // press: A on the start menu's Settings entry would open the screen again.
        let limit = Date(timeIntervalSinceNow: 1)
        while Host_ControllerButton().map({ $0.pointee != 0 }) == true, Date() < limit {
            RunLoop.current.run(mode: .default, before: Date(timeIntervalSinceNow: 0.01))
        }
        #if os(tvOS)
        // The same for the remote's button, in both of its ways.
        (remoteDown, remotePressed) = (true, false)
        #endif
        store.reloadIfChangedOnDisk()
        return store.document != before
    }
}

/// The style, the controller buttons and every setting that does something on this device.
private struct SettingsScreen: View {
    let done: () -> Void
    @Environment(SettingsStore.self) private var store
    private let music = CloudMusic.shared
    private let sprites = CloudSprites.shared
    #if !os(tvOS)
    @AppStorage(TouchControls.key) private var touchControls = TouchControls.standard
    #endif

    var body: some View {
        ZStack {
            Color.black.opacity(dim).ignoresSafeArea().onTapGesture(perform: done)
            NavigationStack {
                Form {
                    Section {
                        ForEach(Preset.allCases) { preset in
                            Button { store.apply(preset) } label: {
                                HStack {
                                    VStack(alignment: .leading, spacing: 3) {
                                        Text(preset.title).foregroundStyle(Color.primary)
                                        Text(preset.summary).font(.footnote).foregroundStyle(Color.secondary)
                                    }
                                    Spacer()
                                    Image(systemName: "checkmark").opacity(store.currentPreset == preset ? 1 : 0)
                                }
                            }
                        }
                    } header: {
                        Text("Style")
                    } footer: {
                        Text(store.currentPreset == nil ? "Custom: the settings match no style." : "")
                    }
                    Section {
                        Toggle(isOn: Binding(get: { store.musicMode != nil }, set: { music.turn($0, in: store) })) {
                            Text("Orchestral Music")
                            Text(music.status(store))
                        }
                    } footer: {
                        Text("Recorded tracks in place of the game's own music. You can play while they download. A new track starts when the music changes.")
                    }
                    .task { music.update(store) }
                    Section("Character") {
                        Picker("Link's Look", selection: Binding(get: { store.spriteNow }, set: { store.spriteNow = $0 })) {
                            ForEach(store.spriteChoices, id: \.value) { Text($0.label).tag($0.value) }
                        }
                        Toggle(isOn: Binding(get: { sprites.isShared }, set: { sprites.share($0, from: store) })) {
                            Text("Sync Sprites with iCloud")
                            Text(sprites.status(store))
                        }
                    }
                    .task { sprites.update(store.install) }
                    Section {
                        NavigationLink { ButtonsScreen() } label: { Label("Controller Buttons", systemImage: "gamecontroller") }
                        #if !os(tvOS)
                        Picker(selection: $touchControls) {
                            ForEach(TouchControls.allCases, id: \.self) { Text($0.rawValue) }
                        } label: {
                            Text("On-Screen Controls")
                            Text("Automatic shows them while no controller is connected.")
                        }
                        #endif
                    }
                    Section("Every setting") {
                        NavigationLink { SettingsList(title: "Modern", groups: SettingsSchema.modernGroups()) } label: {
                            Label("Modern", systemImage: "wand.and.stars")
                        }
                        ForEach([IniSection.general, .graphics, .sound, .features]) { section in
                            NavigationLink { SettingsList(title: section.title, groups: SettingsSchema.groups(in: section)) } label: {
                                Label(section.title, systemImage: section.symbol)
                            }
                        }
                    }
                    if let error = store.lastError {
                        Section { Text(error).foregroundStyle(.red) }
                    }
                }
                .navigationTitle("Settings")
                .toolbar { ToolbarItem(placement: .confirmationAction) { Button("Done", action: done) } }
                #if os(tvOS)
                // Back on the first page closes the screen. Without this, tvOS closes the app.
                .onExitCommand(perform: done)
                #else
                .navigationBarTitleDisplayMode(.inline)
                #endif
            }
            .frame(maxWidth: panel.width, maxHeight: panel.height)
            .clipShape(.rect(cornerRadius: 28))
            .padding(margin)
        }
        #if !os(tvOS)
        .statusBarHidden()
        #endif
    }
}

/// The settings of one pane, in its groups. A setting with no control here is left out.
private struct SettingsList: View {
    let title: String
    let groups: [(name: String, settings: [Setting])]
    @Environment(SettingsStore.self) private var store

    /// Settings that do nothing on this device: the app draws full screen in its own way, has
    /// no title bar, and stands still when it is not in front, so it can serve no other app.
    private static let unused: Set<String> = [
        "General.DisplayPerfInTitle", "Graphics.Fullscreen", "Graphics.IgnoreAspectRatio",
        "Graphics.OutputMethod", "Features.CompanionApi",
    ]

    private static func shows(_ setting: Setting) -> Bool {
        guard !unused.contains(setting.id) else { return false }
        switch setting.kind {
        case .toggle, .choice, .percent, .aspectRatio: return true
        default: return false
        }
    }

    var body: some View {
        Form {
            ForEach(groups.map { (name: $0.name, settings: $0.settings.filter(Self.shows)) }.filter { !$0.settings.isEmpty }, id: \.name) { group in
                Section(group.name) {
                    ForEach(group.settings) { setting in
                        let missing = SettingsSchema.missingNeeds(setting, value: store.value)
                        SettingRow(setting: setting).disabled(!missing.isEmpty)
                        ForEach(missing) { need in
                            Label(need.text, systemImage: "info.circle").font(.footnote).foregroundStyle(.secondary)
                        }
                    }
                }
            }
        }
        .navigationTitle(title)
        #if !os(tvOS)
        .navigationBarTitleDisplayMode(.inline)
        #endif
    }
}

private struct SettingRow: View {
    let setting: Setting
    @Environment(SettingsStore.self) private var store

    var body: some View {
        switch setting.kind {
        case .toggle(let numericOnly):
            Toggle(isOn: Binding(
                get: { parseIniBool(store.value(setting), numericOnly: numericOnly) },
                set: { store.set(setting, to: $0 ? "1" : "0") }
            )) { label }

        case .choice(let choices):
            let current = store.value(setting)
            Picker(selection: Binding(get: { current }, set: { store.set(setting, to: $0) })) {
                // Keeps a hand-written value that is not one of the choices.
                ForEach(choices.contains { $0.value == current } ? choices : choices + [Choice(current, current)], id: \.value) {
                    Text($0.label).tag($0.value)
                }
            } label: { pickerLabel }

        case .percent:
            let percent = Binding(
                get: { Int(store.value(setting).filter(\.isNumber)) ?? 100 },
                set: { store.set(setting, to: "\($0)%") }
            )
            #if os(tvOS)
            // tvOS has no stepper.
            Picker(selection: percent) {
                ForEach(Array(Set(stride(from: 0, through: 100, by: 5)).union([percent.wrappedValue]).sorted()), id: \.self) {
                    Text("\($0)%").tag($0)
                }
            } label: { pickerLabel }
            #else
            Stepper(value: percent, in: 0...100, step: 5) {
                LabeledContent { Text(store.value(setting)).monospacedDigit() } label: { label }
            }
            #endif

        case .aspectRatio:
            // The picture takes the shape of this device's screen, so the choice is wide or not.
            Toggle(isOn: Binding(
                get: { AspectRatio(store.value(setting)).isWidescreen },
                set: { wide in
                    var ratio = AspectRatio(store.value(setting))
                    if ratio.isWidescreen != wide { ratio.ratio = wide ? "16:9" : "4:3" }
                    store.set(setting, to: ratio.value)
                }
            )) {
                Text("Wide picture")
                Text("The picture fills the screen and shows more of the world. Off: 4:3, as on the SNES.")
            }

        default:
            EmptyView()
        }
    }

    @ViewBuilder private var label: some View {
        Text(setting.label)
        if let help = setting.help { Text(help) }
    }

    /// tvOS puts a picker's second text beside the first, so the help goes under the name there.
    @ViewBuilder private var pickerLabel: some View {
        #if os(tvOS)
        VStack(alignment: .leading) {
            Text(setting.label)
            if let help = setting.help { Text(help).font(.caption).foregroundStyle(.secondary) }
        }
        #else
        label
        #endif
    }
}

/// The controller button for each button of the game. The player chooses a row and presses the
/// button on the controller.
private struct ButtonsScreen: View {
    @Environment(SettingsStore.self) private var store
    /// The row that waits for a button.
    @State private var waiting: Int?
    /// Every button was up since the row began to wait: the A that chose the row is not the answer.
    @State private var ready = false
    /// On the Apple TV each press on the controller is also a press for the screen, which would
    /// move the focus or leave the page. So the row that waits keeps the focus, and the screen
    /// does nothing with a press until the button is up again. Nil at other times.
    @State private var locked: Int?
    /// When the lock ends, or nil while the row waits.
    @State private var unlockAt: Date?
    /// The controller's name, nil with none, and whether it has Nintendo's letters.
    @State private var pad: String?
    @State private var nintendo = false
    /// Why the vibration test did not play, or nil.
    @State private var vibration: String?
    private let setting = SettingsSchema.find(.gamepadMap, "Controls")!
    private let poll = Timer.publish(every: 1.0 / 30, on: .main, in: .common).autoconnect()
    /// What each button of the game does, in the order of `SettingsSchema.snesButtons`.
    private static let uses = ["", "", "", "", "Save menu", "Item menu", "Lift, talk, dash", "Sword", "Map", "Use the item", "", ""]
    #if os(tvOS)
    private static let help = "Choose a row, then press the button on the controller. Back on the remote cancels."
    #else
    private static let help = "Touch a row, then press the button on the controller."
    #endif

    private var buttons: [String] {
        splitList(store.value(setting), count: SettingsSchema.snesButtons.count).map(GamepadButtons.canonical)
    }

    var body: some View {
        Form {
            LabeledContent("Controller", value: pad ?? "Not connected")
            Section {
                ForEach(Array(SettingsSchema.snesButtons.enumerated()), id: \.offset) { index, name in
                    Button { choose(index) } label: {
                        LabeledContent {
                            Text(waiting == index ? "Press a button…" : title(buttons[index]))
                                .foregroundStyle(waiting == index ? Color.accentColor : .secondary)
                        } label: {
                            Text(name).foregroundStyle(Color.primary)
                            if !Self.uses[index].isEmpty { Text(Self.uses[index]).foregroundStyle(Color.secondary) }
                        }
                    }
                    .disabled(locked != nil && locked != index)
                }
            } header: {
                Text("The game's button, and the controller button for it")
            } footer: {
                Text("\(Self.help) A button that another row has changes places with it. The left stick always moves Link.")
            }
            if pad != nil {
                Section {
                    Button("Test Vibration") {
                        hostRumble(1, 1, 0.5)
                        vibration = rumbleError
                    }
                    .disabled(locked != nil || !controllerVibrates)
                } footer: {
                    Text(controllerVibrates ? vibration ?? "" : "The system gives apps no vibration for this controller.")
                }
            }
            Section {
                Button("Reset to Defaults") { store.reset(setting) }.disabled(locked != nil || !store.isModified(setting))
            }
        }
        .navigationTitle("Controller Buttons")
        #if os(tvOS)
        // Back on the remote ends the wait. The controller's B comes here too, and it can come
        // before `read` sees the button, so `read` has a moment to take it.
        .onExitCommand(perform: locked == nil ? nil : { if unlockAt == nil { unlockAt = .now + 0.3 } })
        #else
        .navigationBarTitleDisplayMode(.inline)
        #endif
        .onReceive(poll, perform: read)
    }

    private func choose(_ index: Int) {
        guard locked == nil else { return }
        (waiting, ready) = (waiting == index ? nil : index, false)
        #if os(tvOS)
        locked = index
        #endif
    }

    /// Takes the controller's button for the row that waits.
    private func read(now: Date) {
        var letters = false
        pad = Host_Controller(&letters).map { String(cString: $0) }
        nintendo = letters
        let pressed = Host_ControllerButton().map { String(cString: $0) } ?? ""
        if pressed.isEmpty {
            ready = true
        } else if ready, let index = waiting {
            store.set(setting, to: joinList(GamepadButtons.assign(pressed, to: index, in: buttons)))
            waiting = nil
        }
        guard locked != nil else { return }
        if waiting == nil, !pressed.isEmpty { unlockAt = now + 0.3 }
        if let end = unlockAt, now > end { (waiting, locked, unlockAt) = (nil, nil, nil) }
    }

    private func title(_ button: String) -> String {
        // The file has the button's place. The row shows the letter on the player's controller.
        let button = nintendo ? GamepadButtons.nintendoLetter(button) : button
        return button.isEmpty ? "None" : GamepadButtons.all.first { $0.value == button }?.label ?? button
    }
}
