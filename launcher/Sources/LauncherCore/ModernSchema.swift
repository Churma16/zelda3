/// The Modern pane of the launcher: this version's own features, the `Modern` group of `[Features]`.
/// The Features pane leaves that group out.
extension SettingsSchema {
    public static let modernGroup = "Modern"

    /// The themes of the Modern pane, in order. Every Modern key is in exactly one theme.
    public static let modernThemes: [(name: String, keys: [String])] = [
        ("Screen", ["WidescreenCamera", "WidescreenHud", "MinimalHud", "SeamlessOverworld", "ZoomOut", "SelectZoom", "WideTitleScreen"]),
        ("Items and combat", ["ItemBar", "ModernMenu", "LockOn", "LockOnToggle", "Jump", "JumpAttack", "Horse", "ControllerVibration"]),
        ("Maps and secrets", ["DetailedMap", "MapAllSecrets", "FastTravel", "DarkWorldBird", "SecretDetector"]),
        ("Companion app", ["CompanionApi"]),
    ]

    /// Every Modern setting.
    public static var modern: [Setting] { features.filter { $0.group == modernGroup } }

    /// The Modern pane's themes, each with its settings.
    public static func modernGroups() -> [(name: String, settings: [Setting])] {
        modernThemes.map { theme in (theme.name, theme.keys.compactMap { find(.features, $0) }) }
    }

    /// The settings of a pane in the Advanced window. The Modern group has its own pane.
    public static func paneSettings(_ section: IniSection) -> [Setting] {
        settings(in: section).filter { $0.group != modernGroup }
    }

    /// The setting, or nil when the schema has no such key.
    public static func find(_ section: IniSection, _ key: String) -> Setting? {
        all.first { $0.section == section && $0.key == key }
    }

    /// What a Modern feature needs to work, by key. The game does not say when a need is missing:
    /// the feature just does nothing. So the Modern pane turns the feature's control off and says
    /// what it requires.
    public static let needs: [String: [Need]] = [
        "WidescreenCamera": [.widescreen],
        "WidescreenHud": [.widescreen],
        "MinimalHud": [.renderer],
        "SeamlessOverworld": [.renderer],
        "ZoomOut": [Need(.features, "SeamlessOverworld", "Requires the seamless overworld")],
        "SelectZoom": [Need(.features, "SeamlessOverworld", "Requires the seamless overworld")],
        "WideTitleScreen": [.widescreen, .renderer],
        "MapAllSecrets": [.detailedMap],
        "FastTravel": [.detailedMap],
        "LockOnToggle": [Need(.features, "LockOn", "Requires the lock-on")],
        "JumpAttack": [Need(.features, "Jump", "Requires the jump")],
        "Horse": [Need(.features, "ItemBar", "Requires the item bar"), .renderer],
    ]

    /// True when a feature is on: a toggle that is on, or a choice that is not its built-in
    /// default (`ZoomOut = 100` and `CompanionApi = 0` are off).
    public static func isOn(_ setting: Setting, _ value: String) -> Bool {
        let value = value.trimmingCharacters(in: .whitespaces)
        switch setting.kind {
        case .toggle(let numericOnly): return parseIniBool(value, numericOnly: numericOnly)
        default: return !value.isEmpty && value != setting.builtInDefault
        }
    }

    /// The needs of a feature that are not met, read with `value`, whether the feature is on or
    /// off. A need on another feature that is on but misses needs of its own gives those needs
    /// (Zoom out, with the seamless overworld on and the optimized renderer off, requires the
    /// renderer).
    public static func missingNeeds(_ feature: Setting, value: (Setting) -> String) -> [MissingNeed] {
        var found: [MissingNeed] = []
        for need in needs[feature.key] ?? [] {
            guard let setting = find(need.section, need.key) else { continue }
            if !need.isMet(value(setting)) {
                found.append(MissingNeed(setting: setting, text: need.text))
            } else {
                found += missingNeeds(setting, value: value)
            }
        }
        var seen = Set<String>()
        return found.filter { seen.insert($0.id).inserted }
    }
}

/// A setting that a feature needs, and when it counts as met.
public struct Need: Sendable {
    public let section: IniSection
    public let key: String
    public let text: String
    let isMet: @Sendable (String) -> Bool

    /// By default a toggle that must be on.
    init(_ section: IniSection, _ key: String, _ text: String,
         isMet: @escaping @Sendable (String) -> Bool = { parseIniBool($0) }) {
        self.section = section
        self.key = key
        self.text = text
        self.isMet = isMet
    }

    static let widescreen = Need(.general, "ExtendedAspectRatio",
                                 "Requires widescreen: choose an aspect ratio such as 16:9 in General",
                                 isMet: { AspectRatio($0).ratio != "4:3" })
    static let renderer = Need(.graphics, "NewRenderer", "Requires the optimized PPU renderer in Graphics")
    static let detailedMap = Need(.features, "DetailedMap", "Requires the detailed maps")
}

public struct MissingNeed: Identifiable, Sendable {
    public let setting: Setting
    public let text: String
    public var id: String { setting.id }
}
