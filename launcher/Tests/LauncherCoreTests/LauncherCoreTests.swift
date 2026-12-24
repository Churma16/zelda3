import Foundation
import Testing
@testable import LauncherCore

/// The real `zelda3.ini` from the repo root.
private let shippedIni: String = {
    let repo = URL(filePath: #filePath)
        .deletingLastPathComponent().deletingLastPathComponent()
        .deletingLastPathComponent().deletingLastPathComponent()
    return try! String(contentsOf: repo.appending(path: "zelda3.ini"), encoding: .utf8)
}()

/// Lines without the CRLF `\r`, for comparing.
private func plain(_ doc: IniDocument) -> [String] {
    doc.lines.map { $0.trimmingCharacters(in: .newlines) }
}

@Suite("IniDocument")
struct IniDocumentTests {
    @Test func unchangedDocumentKeepsEveryByte() {
        #expect(IniDocument(text: shippedIni).text == shippedIni)
    }

    @Test func readsValuesLikeTheGame() {
        let doc = IniDocument(text: shippedIni)
        #expect(doc.value(section: "General", key: "Autosave") == "0")
        #expect(doc.value(section: "general", key: "AUTOSAVE") == "0")
        #expect(doc.value(section: "KeyMap", key: "Controls") == "Up, Down, Left, Right, Right Shift, Return, x, z, s, a, c, v")
        #expect(doc.value(section: "GamepadMap", key: "Controls")?.hasPrefix("DpadUp") == true)
        #expect(doc.value(section: "KeyMap", key: "Replay")?.hasPrefix("Ctrl+F1") == true)
        #expect(doc.value(section: "Graphics", key: "Shader") == "")
        // Commented-out keys are not set.
        #expect(doc.value(section: "General", key: "Language") == nil)
        #expect(doc.value(section: "KeyMap", key: "LoadRef") == nil)
    }

    @Test func replacingAValueChangesOnlyThatLine() {
        var doc = IniDocument(text: shippedIni)
        doc.setValue("1", section: "General", key: "Autosave")
        let before = IniDocument(text: shippedIni).lines
        let changed = zip(before, doc.lines).filter { $0 != $1 }
        #expect(doc.lines.count == before.count)
        #expect(changed.count == 1)
        // The shipped file uses CRLF; the edited line keeps it.
        #expect(changed.first?.1 == "Autosave = 1\r")
        #expect(doc.value(section: "General", key: "Autosave") == "1")
    }

    @Test func keepsSpacingAndTrailingComments() {
        var doc = IniDocument(text: "[Sound]\nAudioFreq=44100 # Hz\nShader =\n")
        doc.setValue("48000", section: "Sound", key: "AudioFreq")
        doc.setValue("crt.glsl", section: "Sound", key: "Shader")
        #expect(doc.text == "[Sound]\nAudioFreq=48000 # Hz\nShader = crt.glsl\n")
    }

    @Test func uncommentsACommentedKey() {
        var doc = IniDocument(text: shippedIni)
        doc.setValue("sprites/link.zspr", section: "Graphics", key: "LinkGraphics")
        #expect(doc.value(section: "Graphics", key: "LinkGraphics") == "sprites/link.zspr")
        #expect(doc.lines.count == IniDocument(text: shippedIni).lines.count)
        #expect(doc.lines.contains("LinkGraphics = sprites/link.zspr\r"))
    }

    @Test func nilCommentsTheKeyOut() {
        var doc = IniDocument(text: shippedIni)
        doc.setValue("sprites/link.zspr", section: "Graphics", key: "LinkGraphics")
        doc.setValue(nil, section: "Graphics", key: "LinkGraphics")
        #expect(doc.value(section: "Graphics", key: "LinkGraphics") == nil)
        #expect(plain(doc).contains("#LinkGraphics = sprites/link.zspr"))
    }

    @Test func insertsAMissingKeyAtTheEndOfItsSection() throws {
        var doc = IniDocument(text: shippedIni)
        doc.setValue("Shift+q", section: "KeyMap", key: "CheatEquipment")
        #expect(doc.value(section: "KeyMap", key: "CheatEquipment") == "Shift+q")
        let inserted = try #require(doc.lines.firstIndex(of: "CheatEquipment = Shift+q\r"))
        let gamepad = try #require(plain(doc).firstIndex(of: "[GamepadMap]"))
        #expect(inserted < gamepad)
        #expect(doc.lines[inserted - 1].hasPrefix("Replay="))
    }

    @Test func addsAMissingSection() {
        var doc = IniDocument(text: "[General]\nAutosave = 0\n")
        doc.setValue("1", section: "Features", key: "TurnWhileDashing")
        #expect(doc.text == "[General]\nAutosave = 0\n\n[Features]\nTurnWhileDashing = 1\n")
    }

    @Test func removesCharactersTheGameCannotRead() {
        var doc = IniDocument(text: "[Sound]\nMSUPath = a\n")
        doc.setValue("msu/#track\nx", section: "Sound", key: "MSUPath")
        #expect(doc.value(section: "Sound", key: "MSUPath") == "msu/trackx")
    }

    @Test func newLinesFollowTheFileLineEndings() {
        var doc = IniDocument(text: "[General]\r\nAutosave = 0\r\n")
        doc.setValue("1", section: "Features", key: "TurnWhileDashing")
        #expect(doc.text == "[General]\r\nAutosave = 0\r\n\r\n[Features]\r\nTurnWhileDashing = 1\r\n")
    }

    @Test func lastAssignmentWins() {
        let doc = IniDocument(text: "[General]\nAutosave = 0\nAutosave = 1\n")
        #expect(doc.value(section: "General", key: "Autosave") == "1")
    }
}

@Suite("Schema")
struct SchemaTests {
    @Test func everyShippedKeyIsInTheSchema() {
        var current = ""
        var missing: [String] = []
        for line in IniDocument(text: shippedIni).lines {
            let parsed = IniDocument.parse(line)
            if let section = parsed.section { current = section }
            if let key = parsed.key,
               !SettingsSchema.all.contains(where: { $0.section.rawValue == current && $0.key == key }) {
                missing.append("\(current).\(key)")
            }
        }
        #expect(missing.isEmpty, "zelda3.ini keys with no control in the launcher: \(missing)")
    }

    @Test func settingIdsAreUnique() {
        let ids = SettingsSchema.all.map(\.id)
        #expect(Set(ids).count == ids.count)
    }

    @Test func shippedListsFitTheirLabels() {
        let doc = IniDocument(text: shippedIni)
        for setting in SettingsSchema.all {
            guard let value = doc.value(section: setting.section.rawValue, key: setting.key) else { continue }
            switch setting.kind {
            case .keys(let labels), .gamepad(let labels):
                let count = value.components(separatedBy: ",").count
                #expect(count <= labels.count, "\(setting.id) has \(count) items for \(labels.count) labels")
            case .choice(let choices):
                #expect(choices.contains { $0.value == value }, "\(setting.id) = \(value) is not a choice")
            default:
                break
            }
        }
    }
}

@Suite("Value codecs")
struct CodecTests {
    @Test func listsKeepPositionsAndDropTrailingBlanks() {
        #expect(joinList(["x", "", "z", "", ""]) == "x, , z")
        #expect(splitList("x, , z", count: 4) == ["x", "", "z", ""])
        #expect(splitList("", count: 2) == ["", ""])
        #expect(splitList("F1,     F2,F3", count: 2) == ["F1", "F2"])
    }

    @Test func aspectRatioRoundTrips() {
        let ratio = AspectRatio("extend_y, 16:9, unchanged_sprites")
        #expect(ratio == AspectRatio(ratio: "16:9", extendY: true, unchangedSprites: true))
        #expect(ratio.value == "extend_y, 16:9, unchanged_sprites")
        // Sprite and visual-fix flags only apply to widescreen.
        #expect(AspectRatio(ratio: "4:3", extendY: true, unchangedSprites: true).value == "extend_y, 4:3")
    }

    @Test func windowSize() {
        #expect(WindowSize("Auto").isAuto)
        #expect(WindowSize("1280x720") == WindowSize(width: 1280, height: 720))
        #expect(WindowSize(width: 800, height: 600).value == "800x600")
        #expect(WindowSize("0x0").isAuto)
    }

    @Test func booleansMatchTheGame() {
        #expect(parseIniBool("1") && parseIniBool("TRUE") && parseIniBool("on") && parseIniBool("yes"))
        #expect(!parseIniBool("0") && !parseIniBool("false") && !parseIniBool("off") && !parseIniBool("2"))
        // Autosave goes through strtol: "true" is off, "2" is on.
        #expect(!parseIniBool("true", numericOnly: true))
        #expect(parseIniBool("2", numericOnly: true))
    }
}

@Suite("Key names")
struct KeyNameTests {
    @Test func namesKeysForSDL() {
        #expect(KeyNames.sdlName(keyCode: 60, character: nil) == "Right Shift")
        #expect(KeyNames.sdlName(keyCode: 36, character: "\r") == "Return")
        #expect(KeyNames.sdlName(keyCode: 7, character: "X") == "x")
        #expect(KeyNames.sdlName(keyCode: 122, character: nil) == "F1")
        #expect(KeyNames.sdlName(keyCode: 83, character: "1") == "Keypad 1")
        // A German layout puts y where QWERTY has z: the character wins.
        #expect(KeyNames.sdlName(keyCode: 6, character: "y") == "y")
        // `#` starts a comment and `,` splits lists, so neither can be bound.
        #expect(KeyNames.sdlName(keyCode: 42, character: "#") == nil)
        #expect(KeyNames.sdlName(keyCode: 43, character: ",") == nil)
    }

    @Test func buildsBindings() {
        #expect(KeyNames.binding(key: "F1", shift: true, control: false, option: false) == "Shift+F1")
        #expect(KeyNames.binding(key: "Return", shift: false, control: false, option: true) == "Alt+Return")
        #expect(KeyNames.binding(key: "=", shift: false, control: false, option: false, command: true) == "Cmd+=")
        #expect(KeyNames.binding(key: "=", shift: true, control: false, option: false, command: true) == "Shift+Cmd+=")
    }

    @Test func displaysBindingsTheMacWay() {
        #expect(KeyNames.display("Shift+F1") == "⇧F1")
        #expect(KeyNames.display("Ctrl+Up") == "⌃↑")
        #expect(KeyNames.display("x") == "X")
        #expect(KeyNames.display("Right Shift") == "Right Shift")
        #expect(KeyNames.display("Alt+Return") == "⌥Return")
        #expect(KeyNames.display("Cmd+=") == "⌘=")
        #expect(KeyNames.display("Cmd+-") == "⌘-")
        #expect(KeyNames.display("Shift+Cmd+0") == "⇧⌘0")
    }

    @Test func gamepadAliases() {
        #expect(GamepadButtons.canonical("L1") == "Lb")
        #expect(GamepadButtons.canonical("dpadup") == "DpadUp")
        #expect(GamepadButtons.canonical("L2+A") == "L2+A")
    }

    @Test func aButtonThatAnotherPlaceHasChangesPlacesWithIt() {
        #expect(GamepadButtons.assign("Y", to: 0, in: ["X", "Y", "A"]) == ["Y", "X", "A"])
        #expect(GamepadButtons.assign("R3", to: 0, in: ["X", "Y", "A"]) == ["R3", "Y", "A"])
        #expect(GamepadButtons.assign("X", to: 0, in: ["X", "Y", "A"]) == ["X", "Y", "A"])
    }

    @Test func aPlaceWithNoButtonTakesNoneFromTheOthers() {
        #expect(GamepadButtons.assign("", to: 0, in: ["X", "", "A"]) == ["", "", "A"])
    }

    @Test func aNintendoControllerHasTheLettersTheOtherWayRound() {
        #expect(["A", "B", "X", "Y", "Lb", "Start"].map(GamepadButtons.nintendoLetter) == ["B", "A", "Y", "X", "Lb", "Start"])
    }
}

@Suite("Game folder")
struct GameInstallTests {
    @Test func findsTheRepoAboveTheApp() throws {
        let app = URL(filePath: #filePath).deletingLastPathComponent()
            .appending(path: "../../build/Zelda3 Launcher.app/Contents/MacOS/Zelda3Launcher")
        let install = try #require(GameInstall.locate(from: app, remembered: nil))
        #expect(FileManager.default.fileExists(atPath: install.templateIni.path(percentEncoded: false)))
        #expect(install.relativePath(for: install.folder.appending(path: "saves/a.sav")) == "saves/a.sav")
    }
}

@Suite("First-launch setup")
struct SetupTests {
    @Test func recognizesTheUSRomWithOrWithoutACopierHeader() {
        // Not a real ROM: checks the hashing and the 512-byte header rule only.
        let rom = Data((0..<0x100000).map { UInt8(truncatingIfNeeded: $0 &* 7) })
        let headered = Data(repeating: 0xAA, count: 0x200) + rom
        #expect(RomCheck.sha1(of: rom) == RomCheck.sha1(of: headered))
        #expect(RomCheck.sha1(of: Data("abc".utf8)) == "A9993E364706816ABA3E25717850C26C9CD0D89D")
    }

    @Test func rejectsOtherFiles() throws {
        let url = FileManager.default.temporaryDirectory.appending(path: "not-a-rom-\(UUID()).sfc")
        try Data("hello".utf8).write(to: url)
        defer { try? FileManager.default.removeItem(at: url) }
        guard case .wrongVersion = RomCheck.check(url) else {
            Issue.record("expected wrongVersion")
            return
        }
        #expect(RomCheck.check(url.appending(path: "missing")) == .unreadable)
    }

}

/// Settings values by id, starting from the shipped `zelda3.ini`, as the launcher reads them.
private struct Values {
    var byID: [String: String] = [:]
    let template = IniDocument(text: shippedIni)

    func callAsFunction(_ setting: Setting) -> String {
        byID[setting.id] ?? template.value(section: setting.section.rawValue, key: setting.key) ?? setting.builtInDefault
    }

    mutating func apply(_ preset: Preset) {
        for (setting, value) in preset.values(current: self.callAsFunction) { byID[setting.id] = value }
    }

    mutating func set(_ section: IniSection, _ key: String, _ value: String) {
        byID[SettingsSchema.setting(section, key).id] = value
    }

    var current: Preset? { Preset.current(self.callAsFunction) }
}

@Suite("Presets")
struct PresetTests {
    @Test func eachPresetMatchesOnlyItselfFromAnyStart() {
        for start in [nil] + Preset.allCases {
            for preset in Preset.allCases {
                var values = Values()
                if let start { values.apply(start) }
                values.apply(preset)
                #expect(values.current == preset, "\(preset) applied after \(String(describing: start))")
                for other in Preset.allCases where other != preset {
                    #expect(!other.matches(values.callAsFunction))
                }
            }
        }
    }

    @Test func theShippedTemplateIsCustom() {
        // 4:3 with the sharp world map and no sprite flicker: no preset.
        #expect(Values().current == nil)
    }

    @Test func aManagedChangeMakesCustom() {
        var values = Values()
        values.apply(.modern)
        values.set(.features, "Jump", "0")
        #expect(values.current == nil)

        values = Values()
        values.apply(.classicWidescreen)
        values.set(.features, "SeamlessOverworld", "1")
        #expect(values.current == nil)

        values = Values()
        values.apply(.classic)
        values.set(.graphics, "NoSpriteLimits", "1")
        #expect(values.current == nil)
    }

    @Test func detailsThatDoNotChangeTheStyleKeepIt() {
        var values = Values()
        values.apply(.modern)
        values.set(.features, "ZoomOut", "125")
        values.set(.general, "ExtendedAspectRatio", "extend_y, 16:10")
        values.set(.sound, "EnableAudio", "0")
        values.set(.graphics, "Fullscreen", "0")
        values.set(.features, "CompanionApi", "48151")
        values.set(.features, "MapAllSecrets", "1")
        values.set(.keyMap, "Controls", "Up, Down, Left, Right, Right Shift, Return, x, z, s, a, c, v")
        #expect(values.current == .modern)

        // Applying Modern again keeps them.
        values.apply(.modern)
        #expect(values(SettingsSchema.setting(.features, "ZoomOut")) == "125")
        #expect(values(SettingsSchema.setting(.general, "ExtendedAspectRatio")) == "extend_y, 16:10")
    }

    @Test func widescreenKeepsTheAspectRatioOptions() {
        var values = Values()
        values.set(.general, "ExtendedAspectRatio", "extend_y, 4:3, unchanged_sprites")
        values.apply(.modern)
        #expect(values(SettingsSchema.setting(.general, "ExtendedAspectRatio")) == "extend_y, 16:9, unchanged_sprites")
        values.apply(.classic)
        #expect(values(SettingsSchema.setting(.general, "ExtendedAspectRatio")) == "extend_y, 4:3")
    }

    @Test func modernTurnsOnZoomAndClassicTurnsItOff() {
        var values = Values()
        values.apply(.modern)
        #expect(values(SettingsSchema.setting(.features, "ZoomOut")) == "150")
        values.apply(.classicWidescreen)
        #expect(values(SettingsSchema.setting(.features, "ZoomOut")) == "100")
    }

    @Test func theFirstLaunchIsModernInFullScreen() {
        var values = Values()
        for (setting, value) in Preset.firstLaunchValues(current: values.callAsFunction) { values.byID[setting.id] = value }
        #expect(values.current == .modern)
        #expect(values(SettingsSchema.setting(.graphics, "Fullscreen")) == "1")
    }

    @Test func spriteFlickerIsOnlyInClassic() {
        for preset in Preset.allCases {
            var values = Values()
            values.apply(preset)
            #expect(values(SettingsSchema.setting(.graphics, "NoSpriteLimits")) == (preset == .classic ? "0" : "1"))
            #expect(values(SettingsSchema.setting(.general, "Autosave")) == (preset == .classic ? "0" : "1"))
        }
    }

    @Test func theWideTitleScreenIsInBothWidescreenStyles() {
        for preset in Preset.allCases {
            var values = Values()
            values.apply(preset)
            #expect(values(SettingsSchema.setting(.features, "WideTitleScreen")) == (preset == .classic ? "0" : "1"))
        }
    }

    @Test func everyFeatureIsManagedOrListedAsUnmanaged() {
        let features = Set(SettingsSchema.settings(in: .features).map(\.key))
        #expect(Preset.unmanagedFeatures.isSubset(of: features), "an unmanaged key is not a setting")
        let managed = Set(Preset.managed.filter { $0.section == .features }.map(\.key))
        #expect(managed.union(Preset.unmanagedFeatures) == features)
    }

    @Test func everyFeatureAPresetTurnsOnHasWhatItNeeds() {
        for preset in Preset.allCases {
            var values = Values()
            values.apply(preset)
            for setting in Preset.managed where setting.section == .features && SettingsSchema.isOn(setting, values(setting)) {
                let missing = SettingsSchema.missingNeeds(setting, value: values.callAsFunction)
                #expect(missing.isEmpty, "\(preset): \(setting.key) misses \(missing.map(\.text))")
            }
        }
    }
}

@Suite("Modern pane")
struct ModernPaneTests {
    @Test func everyModernSettingIsInOneTheme() {
        let themed = SettingsSchema.modernThemes.flatMap(\.keys)
        #expect(Set(themed).count == themed.count, "a key is in two themes")
        #expect(Set(themed) == Set(SettingsSchema.modern.map(\.key)),
                "Modern keys and the pane's themes differ: add a new Modern key to a theme")
    }

    @Test func theFeaturesPaneLeavesOutModern() {
        let pane = SettingsSchema.paneSettings(.features)
        #expect(!pane.contains { $0.group == SettingsSchema.modernGroup })
        #expect(pane.count + SettingsSchema.modern.count == SettingsSchema.settings(in: .features).count)
        #expect(!SettingsSchema.groups(in: .features).contains { $0.name == SettingsSchema.modernGroup })
    }

    @Test func needsNameRealSettings() {
        for (key, needs) in SettingsSchema.needs {
            #expect(SettingsSchema.find(.features, key)?.group == SettingsSchema.modernGroup, "\(key)")
            for need in needs {
                #expect(SettingsSchema.find(need.section, need.key) != nil,
                        "\(key) needs \(need.key), which the schema lacks")
                #expect(need.text.hasPrefix("Requires "), "\(key): \(need.text)")
            }
        }
    }

    @Test func reportsMissingNeedsWhetherTheFeatureIsOnOrOff() {
        func unmet(_ key: String, _ values: [String: String]) -> [String] {
            let feature = SettingsSchema.find(.features, key)!
            return SettingsSchema.missingNeeds(feature) { values[$0.key] ?? $0.builtInDefault }.map(\.setting.key)
        }
        #expect(unmet("FastTravel", ["FastTravel": "1", "DetailedMap": "0"]) == ["DetailedMap"])
        #expect(unmet("FastTravel", ["FastTravel": "1", "DetailedMap": "1"]) == [])
        #expect(unmet("FastTravel", ["FastTravel": "0", "DetailedMap": "0"]) == ["DetailedMap"])
        #expect(unmet("ZoomOut", ["ZoomOut": "150", "SeamlessOverworld": "0"]) == ["SeamlessOverworld"])
        #expect(unmet("ZoomOut", ["ZoomOut": "100", "SeamlessOverworld": "0"]) == ["SeamlessOverworld"])
        // A need that is on but misses its own needs gives those.
        #expect(unmet("ZoomOut", ["SeamlessOverworld": "1", "NewRenderer": "0"]) == ["NewRenderer"])
        #expect(unmet("ZoomOut", ["SeamlessOverworld": "1", "NewRenderer": "1"]) == [])
        #expect(unmet("WidescreenHud", ["WidescreenHud": "1", "ExtendedAspectRatio": "extend_y, 4:3"]) == ["ExtendedAspectRatio"])
        #expect(unmet("WidescreenHud", ["WidescreenHud": "1", "ExtendedAspectRatio": "16:9"]) == [])
        #expect(unmet("MinimalHud", ["MinimalHud": "1", "NewRenderer": "0"]) == ["NewRenderer"])
    }

    @Test func choicesAreOnAwayFromTheirDefault() {
        let api = SettingsSchema.find(.features, "CompanionApi")!
        #expect(!SettingsSchema.isOn(api, "0"))
        #expect(SettingsSchema.isOn(api, "48151"))
    }
}
