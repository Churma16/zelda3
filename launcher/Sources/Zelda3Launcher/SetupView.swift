import LauncherCore
import SwiftUI

/// The first-launch sheet: choose the ROM, then set up the game.
struct SetupView: View {
    let setup: GameSetup
    @Environment(AppModel.self) private var model
    @State private var showDetails = false

    var body: some View {
        VStack(alignment: .leading, spacing: 18) {
            HStack(spacing: 14) {
                TriforceEmblem(glow: false).frame(width: 52, height: 46)
                VStack(alignment: .leading, spacing: 2) {
                    Text("Welcome").font(.title.weight(.bold))
                    Text("zelda3 needs your own copy of the game to run.").foregroundStyle(.secondary)
                }
            }

            GroupBox {
                romRow.padding(6)
            } label: {
                Text("Your ROM").font(.headline)
            }

            GroupBox {
                VStack(alignment: .leading, spacing: 10) {
                    ForEach(setup.steps) { StepRow(step: $0) }
                }
                .frame(maxWidth: .infinity, alignment: .leading)
                .padding(6)
            } label: {
                Text("Setup").font(.headline)
            }

            if let failure = setup.failure {
                Label(failure, systemImage: "exclamationmark.triangle.fill")
                    .foregroundStyle(.red)
                    .fixedSize(horizontal: false, vertical: true)
            }
            if setup.failure != nil || setup.isRunning {
                DisclosureGroup("Details", isExpanded: $showDetails) {
                    LogView(text: model.runner.output).frame(height: 150)
                }
            }

            HStack {
                if setup.isRunning {
                    Text("This can take a minute or two.").foregroundStyle(.secondary)
                }
                Spacer()
                if setup.isRunning {
                    Button("Stop") { model.runner.stop() }
                } else {
                    Button("Not Now") { model.sheet = nil }
                        .keyboardShortcut(.cancelAction)
                    Button(setup.failure == nil ? "Set Up" : "Try Again") { model.runSetup() }
                        .keyboardShortcut(.defaultAction)
                        .disabled(!setup.canStart)
                }
            }
        }
        .padding(24)
        .frame(width: 540)
        .interactiveDismissDisabled(setup.isRunning)
        .onChange(of: setup.failure) { _, failure in
            if failure != nil { showDetails = true }
        }
    }

    @ViewBuilder private var romRow: some View {
        HStack(alignment: .firstTextBaseline, spacing: 10) {
            romIcon
            VStack(alignment: .leading, spacing: 3) {
                Text(romTitle)
                Text(romDetail)
                    .font(.callout)
                    .foregroundStyle(.secondary)
                    .fixedSize(horizontal: false, vertical: true)
            }
            Spacer()
            Button(setup.rom == nil ? "Choose ROM…" : "Choose Another…") { setup.chooseRom() }
                .disabled(setup.isRunning)
        }
    }

    private var romIcon: some View {
        let (symbol, color): (String, Color) = switch setup.romCheck {
        case .valid: ("checkmark.circle.fill", .green)
        case .wrongVersion, .unreadable: ("xmark.circle.fill", .red)
        case nil: ("circle.dashed", .secondary)
        }
        return Image(systemName: symbol).foregroundStyle(color).imageScale(.large)
    }

    private var romTitle: String {
        guard let rom = setup.rom else { return "No ROM chosen yet" }
        return rom.lastPathComponent
    }

    private var romDetail: String {
        switch setup.romCheck {
        case .valid:
            return "US version, verified."
        case .wrongVersion(let sha1):
            return "This is not the US version, so zelda3 cannot use it. Its SHA-1 is \(sha1)."
        case .unreadable:
            return "This file cannot be read."
        case nil:
            return "Choose \(RomCheck.title) as an .sfc or .smc file."
        }
    }
}

private struct StepRow: View {
    let step: GameSetup.Step

    var body: some View {
        HStack(spacing: 10) {
            icon.frame(width: 18)
            Text(step.title)
                .foregroundStyle(step.state == .alreadyDone ? .secondary : .primary)
            Spacer()
            if step.state == .alreadyDone {
                Text("Already done").font(.callout).foregroundStyle(.tertiary)
            }
        }
    }

    @ViewBuilder private var icon: some View {
        switch step.state {
        case .waiting: Image(systemName: "circle").foregroundStyle(.tertiary)
        case .running: ProgressView().controlSize(.small)
        case .done: Image(systemName: "checkmark.circle.fill").foregroundStyle(.green)
        case .alreadyDone: Image(systemName: "checkmark.circle").foregroundStyle(.secondary)
        case .failed: Image(systemName: "xmark.circle.fill").foregroundStyle(.red)
        }
    }
}

/// Command output that keeps its end in view.
struct LogView: View {
    let text: String

    var body: some View {
        ScrollViewReader { proxy in
            ScrollView {
                Group {
                    if text.isEmpty {
                        Text("Output from the game and from builds shows here.").foregroundStyle(.secondary)
                    } else {
                        Text(text).font(.system(.caption, design: .monospaced)).textSelection(.enabled)
                    }
                }
                .frame(maxWidth: .infinity, alignment: .leading)
                .padding(8)
                Color.clear.frame(height: 1).id("end")
            }
            .background(.background.secondary, in: RoundedRectangle(cornerRadius: 6))
            .onChange(of: text) { proxy.scrollTo("end", anchor: .bottom) }
            .onAppear { proxy.scrollTo("end", anchor: .bottom) }
        }
    }
}
