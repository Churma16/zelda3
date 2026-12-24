/// The styles of the Settings sheet: Modern, Classic widescreen and Classic.
///
/// A preset turns each setting it manages on or off. The sheet shows the preset whose values
/// all match the settings file, or Custom when none does. The file stores no preset of its own,
/// so a change in the Advanced window to a managed setting makes the style Custom.
public enum Preset: String, CaseIterable, Identifiable, Sendable {
    case modern
    case classicWidescreen
    case classic

    public var id: String { rawValue }

    public var title: String {
        switch self {
        case .modern: "Modern"
        case .classicWidescreen: "Classic widescreen"
        case .classic: "Classic"
        }
    }

    public var summary: String {
        switch self {
        case .modern:
            "Every option on: widescreen, zoom out, the seamless overworld, the detailed maps, the modern menu, the item bar, lock-on, the jump and the bug fixes."
        case .classicWidescreen:
            "The original game in widescreen, with the wide title screen, the sharp world map and the detailed maps. Sprites do not flicker. Nothing else changes."
        case .classic:
            "The original game as on the SNES: 4:3, with sprite flicker and no changes to how it plays."
        }
    }

    /// The managed settings this preset turns on. It turns the other managed settings off.
    /// Modern turns on all of them.
    private var onKeys: Set<String> {
        switch self {
        case .modern:
            Set(Self.managed.map(\.id))
        case .classicWidescreen:
            ["General.ExtendedAspectRatio", "General.Autosave", "Graphics.NewRenderer", "Graphics.EnhancedMode7",
             "Graphics.NoSpriteLimits", "Features.WidescreenCamera", "Features.WideTitleScreen", "Features.DetailedMap"]
        case .classic:
            ["Graphics.NewRenderer"]
        }
    }

    /// Settings the presets leave as they are: a limit, a spoiler, a sub-option and a local web
    /// server. Every other setting of `[Features]` is managed.
    public static let unmanagedFeatures: Set<String> = ["ItemSwitchLRLimit", "LockOnToggle", "MapAllSecrets", "CompanionApi"]

    /// The settings the presets set: the aspect ratio, autosave, the renderer, the world map,
    /// sprite flicker and the features. Sound, the window, keys and the gamepad are not in it.
    public static let managed: [Setting] =
        [SettingsSchema.setting(.general, "ExtendedAspectRatio"),
         SettingsSchema.setting(.general, "Autosave"),
         SettingsSchema.setting(.graphics, "NewRenderer"),
         SettingsSchema.setting(.graphics, "EnhancedMode7"),
         SettingsSchema.setting(.graphics, "NoSpriteLimits")]
        + SettingsSchema.settings(in: .features).filter { !unmanagedFeatures.contains($0.key) }

    /// The zoom that Modern sets when zoom out is off.
    static let modernZoom = "150"

    /// The values the preset writes. `current` keeps details that do not change the style: the
    /// aspect ratio's options, a widescreen ratio other than 16:9, and a zoom level that is on.
    public func values(current: (Setting) -> String) -> [(setting: Setting, value: String)] {
        let on = onKeys
        return Self.managed.map { setting in
            let wanted = on.contains(setting.id)
            let value = current(setting)
            if setting.key == "ExtendedAspectRatio" {
                var ratio = AspectRatio(value)
                if ratio.isWidescreen != wanted { ratio.ratio = wanted ? "16:9" : "4:3" }
                return (setting, ratio.value)
            }
            if case .toggle = setting.kind { return (setting, wanted ? "1" : "0") }
            // A choice: on keeps a value that is on, off writes the built-in default (off).
            if !wanted { return (setting, setting.builtInDefault) }
            if SettingsSchema.isOn(setting, value) { return (setting, value) }
            return (setting, setting.key == "ZoomOut" ? Self.modernZoom : value)
        }
    }

    /// True when every managed setting is on or off as the preset wants.
    public func matches(_ value: (Setting) -> String) -> Bool {
        let on = onKeys
        return Self.managed.allSatisfy { Self.isOn($0, value($0)) == on.contains($0.id) }
    }

    /// The preset that matches the settings, or nil for Custom.
    public static func current(_ value: (Setting) -> String) -> Preset? {
        allCases.first { $0.matches(value) }
    }

    /// The preset that the first-launch setup applies.
    public static let `default` = Preset.modern

    /// What the first-launch setup writes: the default style and desktop full screen.
    /// Full screen is not part of a style, so a later change to it keeps the style.
    public static func firstLaunchValues(current: (Setting) -> String) -> [(setting: Setting, value: String)] {
        Preset.default.values(current: current) + [(SettingsSchema.setting(.graphics, "Fullscreen"), "1")]
    }

    private static func isOn(_ setting: Setting, _ value: String) -> Bool {
        setting.key == "ExtendedAspectRatio" ? AspectRatio(value).isWidescreen : SettingsSchema.isOn(setting, value)
    }
}
