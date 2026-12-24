import LauncherCore
import SwiftUI

/// The main window: the title, Play and Settings.
struct LauncherView: View {
    @Environment(AppModel.self) private var model
    @Environment(\.scenePhase) private var scenePhase
    @Environment(\.openWindow) private var openWindow

    var body: some View {
        @Bindable var model = model
        ZStack {
            background
            VStack(spacing: 0) {
                Spacer(minLength: 0)
                TriforceEmblem()
                    .frame(width: 170, height: 150)
                Text("THE LEGEND OF ZELDA")
                    .font(.system(size: 13, weight: .semibold))
                    .tracking(7)
                    .foregroundStyle(Theme.gold.opacity(0.85))
                    .padding(.top, 30)
                Text("A Link to the Past")
                    .font(.system(size: 46, weight: .bold, design: .serif))
                    .foregroundStyle(.white)
                    .shadow(color: .black.opacity(0.5), radius: 8, y: 3)
                    .overlay(alignment: .bottomTrailing) { DefinitiveMark() }
                    .accessibilityElement(children: .combine)
                    .accessibilityLabel("A Link to the Past, Definitive Version")
                    .padding(.top, 4)
                Spacer(minLength: 0)
                bottomBar
            }
        }
        .frame(width: 880, height: 560)
        .sheet(item: $model.sheet) { sheet in
            switch sheet {
            case .setup:
                if let setup = model.setup { SetupView(setup: setup) }
            case .settings:
                if let store = model.store { BasicSettingsView().environment(store) }
            }
        }
        .task { await Snapshot.runIfRequested(model, openWindow: openWindow) }
        .onChange(of: scenePhase) { _, phase in
            if phase == .active { model.becameActive() }
        }
    }

    /// "Definitive Version" in gold script, tilted up and over the end of "Past".
    private struct DefinitiveMark: View {
        var body: some View {
            Text("Definitive Version")
                .font(.custom("SnellRoundhand-Black", size: 32))
                .foregroundStyle(Theme.goldFill)
                .shadow(color: .black.opacity(0.85), radius: 1.5, y: 1.5)
                .shadow(color: Theme.gold.opacity(0.35), radius: 10)
                .fixedSize()
                .rotationEffect(.degrees(-8))
                // The first part of the script crosses the end of "Past"; the rest runs on to the right.
                .alignmentGuide(.trailing) { $0[.leading] + 128 }
                .alignmentGuide(.bottom) { $0[.top] + 16 }
        }
    }

    private var background: some View {
        ZStack {
            LinearGradient(colors: [Theme.forestTop, Theme.forestBottom], startPoint: .top, endPoint: .bottom)
            RadialGradient(colors: [Theme.gold.opacity(0.16), .clear], center: UnitPoint(x: 0.5, y: 0.36),
                           startRadius: 10, endRadius: 330)
            RadialGradient(colors: [.clear, .black.opacity(0.45)], center: .center, startRadius: 260, endRadius: 620)
        }
        .ignoresSafeArea()
    }

    private var bottomBar: some View {
        HStack(spacing: 12) {
            StatusLine()
            Spacer()
            Button {
                model.sheet = .settings
            } label: {
                Label("Settings", systemImage: "gearshape.fill")
            }
            .buttonStyle(LauncherButtonStyle())
            .disabled(model.store == nil)
            .help("Change the picture, sound and controls (⌘,)")
            PrimaryButton()
        }
        .padding(.horizontal, 24)
        .frame(height: 84)
        .background(.black.opacity(0.35))
        .overlay(alignment: .top) { Rectangle().fill(.white.opacity(0.08)).frame(height: 1) }
    }
}

/// Play, Stop, Set Up, or Find Game, depending on the state.
private struct PrimaryButton: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        let (title, symbol): (String, String) = if model.install == nil {
            ("Find Game", "folder")
        } else if model.runner.activity == .playing {
            ("Stop", "stop.fill")
        } else if !model.isReady {
            ("Set Up", "wand.and.stars")
        } else {
            ("Play", "play.fill")
        }
        Button { model.primaryAction() } label: {
            Label(title, systemImage: symbol)
        }
        .buttonStyle(LauncherButtonStyle(prominent: model.runner.activity != .playing))
        .keyboardShortcut(.defaultAction)
        .disabled(model.runner.activity == .building)
    }
}

/// What the launcher is doing, at the bottom left.
private struct StatusLine: View {
    @Environment(AppModel.self) private var model
    @Environment(\.openWindow) private var openWindow

    var body: some View {
        HStack(spacing: 10) {
            indicator
            VStack(alignment: .leading, spacing: 2) {
                Text(title).font(.system(size: 14, weight: .semibold)).foregroundStyle(.white)
                if let detail {
                    Text(detail).font(.system(size: 12)).foregroundStyle(.white.opacity(0.55))
                }
            }
            if model.runner.lastFailed, model.runner.activity == .idle {
                Button("Details") {
                    model.advancedPane = .game
                    openWindow(id: "advanced")
                }
                .buttonStyle(.link)
                .foregroundStyle(Theme.gold)
            }
        }
    }

    @ViewBuilder private var indicator: some View {
        if model.runner.activity == .building {
            ProgressView().controlSize(.small).tint(.white)
        } else {
            Circle().fill(dotColor).frame(width: 9, height: 9)
                .shadow(color: dotColor.opacity(0.8), radius: 4)
        }
    }

    private var dotColor: Color {
        if model.runner.lastFailed || model.install == nil || !model.isReady { return .orange }
        return model.runner.activity == .playing ? Theme.gold : .green
    }

    private var title: String {
        if model.install == nil { return "Game folder not found" }
        switch model.runner.activity {
        case .building: return model.setup?.isRunning == true ? "Setting up…" : "Building…"
        case .playing: return "Playing"
        case .idle: break
        }
        if model.runner.lastFailed, let result = model.runner.lastResult { return result }
        return model.isReady ? "Ready to play" : "Setup needed"
    }

    private var detail: String? {
        if model.install == nil { return "Choose the zelda3 folder to continue." }
        if model.runner.waitsForSaves { return "Getting your saves from iCloud…" }
        if model.runner.activity == .playing { return "The game runs in its own window." }
        if model.runner.activity != .idle || model.runner.lastFailed { return nil }
        guard model.isReady else { return "Choose your ROM to set up the game." }
        return model.store.map(summary)
    }

    /// For example "Widescreen 16:9 · Windowed · Autosave off".
    private func summary(_ store: SettingsStore) -> String {
        let ratio = AspectRatio(store.value(SettingsSchema.setting(.general, "ExtendedAspectRatio"))).ratio
        let screen = ratio == "4:3" ? "Original 4:3" : "Widescreen \(ratio)"
        let window = store.value(SettingsSchema.setting(.graphics, "Fullscreen")) == "0" ? "Windowed" : "Full screen"
        let autosave = parseIniBool(store.value(SettingsSchema.setting(.general, "Autosave")), numericOnly: true)
        return [screen, window, autosave ? "Autosave on" : "Autosave off"].joined(separator: " · ")
    }
}
