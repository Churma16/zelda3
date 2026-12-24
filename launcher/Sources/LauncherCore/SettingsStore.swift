import Foundation
import Observation

/// Reads and writes `zelda3.user.ini`.
///
/// The game reads `zelda3.user.ini` instead of `zelda3.ini` when it exists, so
/// the first change copies `zelda3.ini` (with its comments) and edits the copy.
/// `zelda3.ini` itself is never written. Each change saves at once.
@MainActor @Observable
public final class SettingsStore {
    public let install: GameInstall
    public private(set) var template = IniDocument(text: "")
    public private(set) var document = IniDocument(text: "")
    public private(set) var hasUserFile = false
    public private(set) var lastSaved: Date?
    public private(set) var lastError: String?
    @ObservationIgnored private var loadedModification: Date?

    public init(install: GameInstall) {
        self.install = install
        reload()
    }

    // MARK: Loading

    public func reload() {
        template = IniDocument(text: (try? String(contentsOf: install.templateIni, encoding: .utf8)) ?? "")
        if let text = try? String(contentsOf: install.userIni, encoding: .utf8) {
            document = IniDocument(text: text)
            hasUserFile = true
        } else {
            document = template
            hasUserFile = false
        }
        loadedModification = userIniModification()
        lastError = nil
    }

    /// Picks up edits made outside the launcher while it was open. Every change of a setting
    /// calls this first: a save writes the whole file, so a save from an old copy would undo
    /// those edits.
    public func reloadIfChangedOnDisk() {
        if userIniModification() != loadedModification { reload() }
    }

    // MARK: Values

    /// The value in `zelda3.ini`, or the game's built-in value.
    public func defaultValue(_ setting: Setting) -> String {
        template.value(section: setting.section.rawValue, key: setting.key) ?? setting.builtInDefault
    }

    public func value(_ setting: Setting) -> String {
        document.value(section: setting.section.rawValue, key: setting.key) ?? defaultValue(setting)
    }

    public func isModified(_ setting: Setting) -> Bool {
        Self.comparable(value(setting)) != Self.comparable(defaultValue(setting))
    }

    public func set(_ setting: Setting, to newValue: String) {
        reloadIfChangedOnDisk()
        var next = document
        apply(newValue, to: setting, in: &next)
        guard next != document else { return }
        document = next
        save()
    }

    /// Gives Link the look of a .zspr file. The file goes in `sprites` of the game's folder, so
    /// the game finds it after the player moved the file, and so the sync has it.
    public func addSprite(_ file: URL) {
        do {
            set(Self.sprite, to: "sprites/" + (try install.addSprite(file)))
        } catch {
            lastError = "Could not add \(file.lastPathComponent): \(error.localizedDescription)"
        }
    }

    public func reset(_ setting: Setting) {
        set(setting, to: defaultValue(setting))
    }

    public func resetSection(_ section: IniSection) {
        reset(SettingsSchema.paneSettings(section))
    }

    public func reset(_ settings: [Setting]) {
        reloadIfChangedOnDisk()
        var next = document
        for setting in settings {
            apply(defaultValue(setting), to: setting, in: &next)
        }
        guard next != document else { return }
        document = next
        save()
    }

    /// Sets every setting the preset manages, in one save.
    public func apply(_ preset: Preset) {
        reloadIfChangedOnDisk()
        write(preset.values(current: value))
    }

    /// The first-launch setup: the default style and full screen (`Preset.firstLaunchValues`).
    public func applyFirstLaunch() {
        reloadIfChangedOnDisk()
        write(Preset.firstLaunchValues(current: value))
    }

    /// Sets the values in one save. Always writes the file, so the game reads these settings
    /// from now on.
    private func write(_ values: [(setting: Setting, value: String)]) {
        reloadIfChangedOnDisk()
        var next = document
        for (setting, value) in values {
            apply(value, to: setting, in: &next)
        }
        document = next
        save()
    }

    /// The preset that matches the settings, or nil for Custom.
    public var currentPreset: Preset? { Preset.current(value) }

    /// The settings changed in a section's pane (the Features pane leaves out the Modern group).
    public func modifiedCount(in section: IniSection) -> Int {
        modifiedCount(of: SettingsSchema.paneSettings(section))
    }

    public func modifiedCount(of settings: [Setting]) -> Int {
        settings.filter(isModified).count
    }

    /// Moves `zelda3.user.ini` to the Trash, so the game uses `zelda3.ini` again.
    public func restoreAllDefaults() {
        do {
            #if os(tvOS)
            // tvOS has no Trash.
            if hasUserFile { try FileManager.default.removeItem(at: install.userIni) }
            #else
            if hasUserFile { try FileManager.default.trashItem(at: install.userIni, resultingItemURL: nil) }
            #endif
            reload()
        } catch {
            lastError = "Could not move zelda3.user.ini to the Trash: \(error.localizedDescription)"
        }
    }

    // MARK: Key conflicts

    /// Keyboard bindings used by more than one command. The game keeps only the
    /// first one it reads, so the others do nothing.
    public var duplicateKeys: Set<String> {
        var seen: [String: Int] = [:]
        for setting in SettingsSchema.settings(in: .keyMap) {
            guard case .keys(let labels) = setting.kind else { continue }
            for key in splitList(value(setting), count: labels.count) where !key.isEmpty {
                seen[KeyNames.normalized(key), default: 0] += 1
            }
        }
        return Set(seen.filter { $0.value > 1 }.keys)
    }

    // MARK: Private

    private func apply(_ newValue: String, to setting: Setting, in document: inout IniDocument) {
        let value = newValue.trimmingCharacters(in: .whitespaces)
        if setting.optional && value.isEmpty {
            document.setValue(nil, section: setting.section.rawValue, key: setting.key)
        } else {
            document.setValue(value, section: setting.section.rawValue, key: setting.key)
        }
    }

    private func save() {
        do {
            try document.text.write(to: install.userIni, atomically: true, encoding: .utf8)
            hasUserFile = true
            lastSaved = .now
            lastError = nil
            loadedModification = userIniModification()
        } catch {
            lastError = "Could not save zelda3.user.ini: \(error.localizedDescription)"
        }
    }

    private func userIniModification() -> Date? {
        (try? FileManager.default.attributesOfItem(atPath: install.userIni.path(percentEncoded: false)))?[.modificationDate] as? Date
    }

    private static func comparable(_ value: String) -> String {
        value.lowercased().filter { !$0.isWhitespace }
    }
}
