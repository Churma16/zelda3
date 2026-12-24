import Foundation

/// The `[sections]` the game reads (`GetIniSection` in `src/config.c`).
public enum IniSection: String, CaseIterable, Identifiable, Sendable {
    case general = "General"
    case graphics = "Graphics"
    case sound = "Sound"
    case features = "Features"
    case keyMap = "KeyMap"
    case gamepadMap = "GamepadMap"

    public var id: String { rawValue }

    public var title: String {
        switch self {
        case .general: "General"
        case .graphics: "Graphics"
        case .sound: "Sound"
        case .features: "Features"
        case .keyMap: "Keyboard"
        case .gamepadMap: "Gamepad"
        }
    }

    public var symbol: String {
        switch self {
        case .general: "gearshape"
        case .graphics: "display"
        case .sound: "speaker.wave.2"
        case .features: "sparkles"
        case .keyMap: "keyboard"
        case .gamepadMap: "gamecontroller"
        }
    }
}

public struct Choice: Hashable, Sendable {
    public let value: String
    public let label: String
    public init(_ value: String, _ label: String) {
        self.value = value
        self.label = label
    }
}

public enum SettingKind: Sendable {
    /// Writes `1` or `0`. Reads any form the game's `ParseBool` accepts.
    /// `numericOnly` marks keys the game reads with `strtol` (only `1` is on).
    case toggle(numericOnly: Bool = false)
    case choice([Choice])
    case integer(ClosedRange<Int>, unit: String)
    /// `0` to `100`, written as `N%`.
    case percent
    /// `Auto` or `WidthxHeight`.
    case windowSize
    /// `[extend_y, ]ratio[, unchanged_sprites][, no_visual_fixes]`.
    case aspectRatio
    /// A file path. Relative paths start at the game folder.
    case file(extensions: [String])
    case text(placeholder: String)
    /// A comma-separated list of keyboard keys, one per label.
    case keys(labels: [String])
    /// A comma-separated list of gamepad buttons, one per label.
    case gamepad(labels: [String])
}

public struct Setting: Identifiable, Sendable {
    public let section: IniSection
    public let key: String
    public let label: String
    public let help: String?
    public let group: String
    public let kind: SettingKind
    /// The game's built-in value when `zelda3.ini` does not set the key.
    public let builtInDefault: String
    /// True when the key may be left out of the file. An empty value then
    /// comments the line out, because the game rejects some empty values.
    public let optional: Bool

    public var id: String { "\(section.rawValue).\(key)" }

    init(_ section: IniSection, _ key: String, _ label: String, group: String,
         _ kind: SettingKind, help: String? = nil, builtInDefault: String = "", optional: Bool = false) {
        self.section = section
        self.key = key
        self.label = label
        self.help = help
        self.group = group
        self.kind = kind
        self.builtInDefault = builtInDefault
        self.optional = optional
    }
}

public enum SettingsSchema {
    public static let snesButtons = ["Up", "Down", "Left", "Right", "Select", "Start", "A", "B", "X", "Y", "L", "R"]
    static let slots = (1...10).map { "Slot \($0)" }
    static let refSlots = (1...13).map { "Reference \($0)" }

    public static let all: [Setting] = general + graphics + sound + features + keyMap + gamepadMap

    public static func settings(in section: IniSection) -> [Setting] {
        all.filter { $0.section == section }
    }

    /// The groups of a section's pane in display order, each with its settings.
    /// The Modern group is not in it: it has its own pane.
    public static func groups(in section: IniSection) -> [(name: String, settings: [Setting])] {
        var order: [String] = []
        var bucket: [String: [Setting]] = [:]
        for setting in paneSettings(section) {
            if bucket[setting.group] == nil { order.append(setting.group) }
            bucket[setting.group, default: []].append(setting)
        }
        return order.map { ($0, bucket[$0]!) }
    }

    // MARK: Sections

    static let general: [Setting] = [
        Setting(.general, "Autosave", "Autosave", group: "Saving", .toggle(numericOnly: true),
                help: "Save the game state when you quit, and load it again at the next start."),
        Setting(.general, "ExtendedAspectRatio", "Aspect ratio", group: "Screen", .aspectRatio,
                help: "Widescreen shows more of the world to the left and right."),
        Setting(.general, "DisplayPerfInTitle", "Show performance in title bar", group: "Performance", .toggle(),
                help: "Shows frame timing in the game window's title."),
        Setting(.general, "DisableFrameDelay", "Disable frame delay", group: "Performance", .toggle(),
                help: "On a display of exactly 60 Hz, the display sets the pace. On a faster one, the game still waits, so it keeps its normal speed."),
        Setting(.general, "Language", "Language", group: "Language", .text(placeholder: "Not set (English)"),
                help: "Needs an assets file built with that language from a matching ROM (restool.py --languages=de).",
                optional: true),
    ]

    static let graphics: [Setting] = [
        Setting(.graphics, "WindowSize", "Window size", group: "Window", .windowSize,
                help: "Auto sizes the window from the window scale."),
        Setting(.graphics, "WindowScale", "Window scale", group: "Window", .integer(1...10, unit: "×"),
                help: "Window size as a multiple of the SNES screen."),
        Setting(.graphics, "Fullscreen", "Full screen", group: "Window", .choice([
            Choice("0", "Windowed"),
            Choice("1", "Desktop full screen"),
            Choice("2", "Full screen (change display mode)"),
        ]), help: "Alt+Return switches while you play."),
        Setting(.graphics, "IgnoreAspectRatio", "Stretch to fill the window", group: "Window", .toggle(),
                help: "Does not keep the aspect ratio."),
        Setting(.graphics, "OutputMethod", "Output method", group: "Rendering", .choice([
            Choice("SDL", "SDL"),
            Choice("SDL-Software", "SDL software"),
            Choice("OpenGL", "OpenGL"),
            Choice("OpenGL ES", "OpenGL ES"),
        ]), help: "Shaders need OpenGL."),
        Setting(.graphics, "LinearFiltering", "Linear filtering", group: "Rendering", .toggle(),
                help: "Smooths pixels. Works with SDL and OpenGL."),
        Setting(.graphics, "Shader", "Shader", group: "Rendering", .file(extensions: ["glsl", "glslp"]),
                help: "A .glsl or .glslp file. Only works with the OpenGL output method. Get shaders with: git clone https://github.com/snesrev/glsl-shaders"),
        Setting(.graphics, "NewRenderer", "Optimized PPU renderer", group: "Rendering", .toggle(),
                help: "A faster SNES picture unit. It can have more bugs."),
        Setting(.graphics, "EnhancedMode7", "Enhanced world map", group: "Picture", .toggle(),
                help: "Draws the world map (Mode 7) at a higher resolution. Needs the optimized renderer."),
        Setting(.graphics, "NoSpriteLimits", "No sprite flicker", group: "Picture", .toggle(),
                help: "Removes the SNES limit of sprites per line, so sprites do not flicker or vanish."),
        Setting(.graphics, "DimFlashes", "Dim flashes", group: "Picture", .toggle(),
                help: "Softens flashing effects, like the Virtual Console releases."),
        Setting(.graphics, "LinkGraphics", "Link sprite", group: "Picture", .file(extensions: ["zspr"]),
                help: "Changes Link's look with a .zspr file. Browse them at snesrev.github.io/sprites-gfx, and get them with: git clone https://github.com/snesrev/sprites-gfx",
                optional: true),
    ]

    static let sound: [Setting] = [
        Setting(.sound, "EnableAudio", "Sound", group: "Output", .toggle()),
        Setting(.sound, "AudioFreq", "Sample rate", group: "Output", .choice(
            ["48000", "44100", "32000", "22050", "11025"].map { Choice($0, "\($0) Hz") }),
            help: "PCM MSU needs 44100 Hz. OPUZ MSU needs 48000 Hz."),
        Setting(.sound, "AudioChannels", "Channels", group: "Output", .choice([
            Choice("2", "Stereo"), Choice("1", "Mono"),
        ])),
        Setting(.sound, "AudioSamples", "Buffer size", group: "Output", .choice(
            ["256", "512", "1024", "2048", "4096"].map { Choice($0, "\($0) samples") }),
            help: "Larger buffers add delay. Try 1024 if the sound crackles."),
        Setting(.sound, "EnableMSU", "MSU-1 music", group: "MSU-1 music", .choice([
            Choice("false", "Off"),
            Choice("true", "MSU (PCM)"),
            Choice("deluxe", "MSU Deluxe (PCM)"),
            Choice("opuz", "MSU (OPUZ)"),
            Choice("deluxe-opuz", "MSU Deluxe (OPUZ)"),
        ]), help: "Plays CD-quality music packs. OPUZ files are about 10% of the size of PCM."),
        Setting(.sound, "MSUPath", "MSU file prefix", group: "MSU-1 music", .text(placeholder: "msu/alttp_msu-"),
                help: "The game adds the track number and file extension."),
        Setting(.sound, "ResumeMSU", "Resume music", group: "MSU-1 music", .toggle(),
                help: "Continues a track where it stopped when you return to an overworld area."),
        Setting(.sound, "MSUVolume", "MSU volume", group: "MSU-1 music", .percent, builtInDefault: "100%"),
    ]

    static let features: [Setting] = [
        Setting(.features, "ItemSwitchLR", "Switch items with L and R", group: "Items", .toggle(),
                help: "Also reorders items with Y + direction. In the item screen, hold X, L or R to give that button an item. If X gets an item, Select opens the map."),
        Setting(.features, "ItemSwitchLRLimit", "Cycle only the first 4 items", group: "Items", .toggle(),
                help: "Limits L and R item switching to the first four items."),
        Setting(.features, "ShowMaxItemsInYellow", "Show full counts in yellow", group: "Items", .toggle(),
                help: "Shows full rupees, bombs and arrows in orange or yellow."),
        Setting(.features, "MoreActiveBombs", "Four bombs at once", group: "Items", .toggle(),
                help: "Allows four active bombs instead of two."),
        Setting(.features, "CarryMoreRupees", "Carry 9999 rupees", group: "Items", .toggle(),
                help: "Raises the wallet limit from 999."),
        Setting(.features, "TurnWhileDashing", "Turn while dashing", group: "Movement", .toggle()),
        Setting(.features, "MirrorToDarkworld", "Mirror warps to the Dark World", group: "Movement", .toggle()),
        Setting(.features, "CancelBirdTravel", "Cancel bird travel with X", group: "Movement", .toggle()),
        Setting(.features, "CollectItemsWithSword", "Collect items with the sword", group: "Sword", .toggle(),
                help: "Pick up hearts and other drops by hitting them."),
        Setting(.features, "BreakPotsWithSword", "Break pots with the sword", group: "Sword", .toggle(),
                help: "Works with the level 2 to 4 swords."),
        Setting(.features, "DisableLowHealthBeep", "No low health beep", group: "Comfort", .toggle()),
        Setting(.features, "SkipIntroOnKeypress", "Skip the intro with a key press", group: "Comfort", .toggle()),
        Setting(.features, "MiscBugFixes", "Fix minor bugs", group: "Bug fixes", .toggle(),
                help: "Fixes bugs from the original game."),
        Setting(.features, "GameChangingBugFixes", "Fix bugs that change gameplay", group: "Bug fixes", .toggle(),
                help: "Fixes more bugs. These change how the game plays."),
        Setting(.features, "ItemBar", "Item bar (hold R)", group: "Modern", .toggle(),
                help: "Hold R for a row of item tiles. The game pauses. Left and right pick an item. Release R to equip it on Y. B closes the bar. With L and R switching on, a quick tap of R still cycles items, and X or L in the bar gives that button the item."),
        Setting(.features, "WidescreenCamera", "Widescreen camera", group: "Modern", .toggle(),
                help: "Widescreen only. In the overworld, the camera stays far enough from the area edge that the sides of the screen never turn black."),
        Setting(.features, "WidescreenHud", "HUD in the corners", group: "Modern", .toggle(),
                help: "Widescreen only. The magic meter, item box and counters go to the top left corner, the hearts to the top right."),
        Setting(.features, "MinimalHud", "Minimal HUD", group: "Modern", .toggle(),
                help: "The HUD slides out of view while nothing on it changes. It comes back when the hearts, magic, rupees, bombs, arrows, keys or the item change, while health is low, and in menus. Works with the HUD in the corners. Needs the optimized renderer."),
        Setting(.features, "SeamlessOverworld", "Seamless overworld", group: "Modern", .toggle(),
                help: "Walk from one overworld area into the next without the edge scroll, where the two areas fit together. The next area shows at the screen edge. Needs the optimized renderer."),
        Setting(.features, "ZoomOut", "Zoom out", group: "Modern", .choice([
            Choice("100", "Off"),
            Choice("125", "125%"),
            Choice("150", "150%"),
            Choice("175", "175%"),
            Choice("200", "200%"),
        ]), help: "The screen shows more of the world with smaller pixels, outdoors and indoors. In a dungeon you also see the rooms around you that you have been in, and the view follows you into them. While you play, ⌘= and ⌘- change it and ⌘0 goes back to this setting. Needs the seamless overworld.",
                builtInDefault: "100"),
        Setting(.features, "SelectZoom", "Zoom with Select + L or R", group: "Modern", .toggle(),
                help: "While you play, hold Select and press L to zoom out or R to zoom in, as ⌘- and ⌘= do. On a detailed map it zooms the map. With this on, Select alone acts when you let it go. Needs the seamless overworld."),
        Setting(.features, "WideTitleScreen", "Wide title screen", group: "Modern", .toggle(),
                help: "Widescreen only. The title screen's picture goes on to both edges of the screen, with new art in the style of the picture, in place of black sides. The bars above and below the picture stay. Needs the optimized renderer."),
        Setting(.features, "SecretDetector", "Secret detector gem", group: "Modern", .toggle(),
                help: "Once Link has the Master Sword, a gem by the magic meter pulses near secrets you have not found: heart pieces, unopened chests, hidden caves and holes, keys under pots. It pulses faster and ticks as you get closer. With Controller vibration on, it also rumbles the gamepad."),
        Setting(.features, "DetailedMap", "Detailed maps", group: "Modern", .toggle(),
                help: "X outdoors opens a sharp, zoomable map of the real overworld in place of the mode 7 map. It shows where Link has been, his trail, your own pins with notes and the secrets you found, with how many are left in each area. Start opens a checklist of places. X in a dungeon opens a sharp dungeon map in the classic style: one floor fills the screen with the rooms' real shapes and contents (blocks, pots, torches), the secrets found and how many are left on each floor. L and R zoom in on it."),
        Setting(.features, "MapAllSecrets", "Show all secrets on the map", group: "Modern", .toggle(),
                help: "With the detailed maps: both maps also show the secrets you have not found yet, in grey. A spoiler for completionists."),
        Setting(.features, "FastTravel", "Fast travel from the map", group: "Modern", .toggle(),
                help: "With the detailed maps: once the flute calls the bird, the world map shows the bird's eight drop points. Put the cross on one and press A, and the bird takes Link there."),
        Setting(.features, "DarkWorldBird", "The bird in the Dark World", group: "Modern", .toggle(),
                help: "The flute calls the bird in the Dark World too; the original game has no bird there. Its map shows the Dark World, and the bird flies to the same eight places of that world. A place opens once Link has been near it on foot. With fast travel, the Dark World map shows the places, grey until they open."),
        Setting(.features, "Horse", "The horse Rhiannon", group: "Modern", .toggle(),
                help: "A white horse for the overworld. Link has her once he has the Master Sword. Outdoors the item bar then gets a last tile that calls her: she comes and follows Link. Face her and press A to get on: Link rides faster than he walks, and he can use his sword. Press A again to get off; she waits there. She does not go indoors, and Link gets off by himself at a door, a ledge or deep water."),
        Setting(.features, "CompanionApi", "Companion API", group: "Modern", .choice([
            Choice("0", "Off"),
            Choice("48151", "On, port 48151"),
        ]), help: "A local web API for companion apps, such as a live map in a browser: where Link is, his items and the progress. It serves only this Mac and only reads the game. While the game runs, open http://127.0.0.1:48151/ for a small live page.",
                builtInDefault: "0"),
        Setting(.features, "LockOn", "Lock-on", group: "Modern", .toggle(),
                help: "L locks on to the nearest enemy in front of Link within 12 tiles, as in Ocarina of Time. Link keeps facing it while he moves, so he circles it and backs away from it, and his sword swings at it. Gold corners mark the enemy. The lock also ends when the enemy dies or gets too far away. For another enemy, end the lock, turn to it and press L again. L then no longer uses an item."),
        Setting(.features, "LockOnToggle", "Targeting type", group: "Modern", .choice([
            Choice("0", "Hold"),
            Choice("1", "Toggle"),
        ]), help: "Hold: the lock-on lasts while you hold L. Toggle: a press of L locks on, and the next press ends the lock.",
                builtInDefault: "0"),
        Setting(.features, "Jump", "Jump", group: "Modern", .toggle(),
                help: "A short hop with A, when nothing in front of Link takes A (to talk, read, lift, pull or open). Link hops over enemies and low things, not over pits, water or ledges. With the Pegasus Boots, A hops at once too: hold A through the hop, and Link dashes when he lands."),
        Setting(.features, "JumpAttack", "Jump attack", group: "Modern", .toggle(),
                help: "With the jump: press B in the air to swing the sword. Link keeps moving, and the swing's hits do double damage while he is in the air."),
        Setting(.features, "ControllerVibration", "Controller vibration", group: "Modern", .toggle(),
                help: "The controller vibrates with the game: when Link is hit, a short tick with each sword swing, arrow, caught boomerang and landed jump, and a heavy thud at a hammer blow, an explosion, a boulder that lands near him and a shutter door that closes. It also vibrates while the screen shakes. Needs a controller with vibration motors."),
        Setting(.features, "ModernMenu", "Modern menus", group: "Modern", .toggle(),
                help: "Start opens a sharp item menu on the whole screen, in the style of the detailed maps. It is there at once, with no slide from the top. The d-pad chooses the item, A the bottle, and Start closes it. It also shows the equipment, the pendants or crystals, the pieces of heart and the dungeon's map, compass and big key. The screen where you choose, copy, erase and name a file is modern too: each file shows its items, the next step of the quest, the play time and more."),
    ]

    static let keyMap: [Setting] = [
        Setting(.keyMap, "Controls", "Controller", group: "Controller", .keys(labels: snesButtons),
                help: "The keys for the SNES controller buttons."),
        Setting(.keyMap, "Load", "Load state", group: "Save states", .keys(labels: slots)),
        Setting(.keyMap, "Save", "Save state", group: "Save states", .keys(labels: slots)),
        Setting(.keyMap, "Replay", "Replay state", group: "Save states", .keys(labels: slots)),
        Setting(.keyMap, "Fullscreen", "Full screen", group: "Window", .keys(labels: ["Full screen"]),
                builtInDefault: "Alt+Return"),
        Setting(.keyMap, "WindowBigger", "Bigger window", group: "Window", .keys(labels: ["Bigger window"])),
        Setting(.keyMap, "WindowSmaller", "Smaller window", group: "Window", .keys(labels: ["Smaller window"])),
        Setting(.keyMap, "VolumeUp", "Volume up", group: "Window", .keys(labels: ["Volume up"])),
        Setting(.keyMap, "VolumeDown", "Volume down", group: "Window", .keys(labels: ["Volume down"])),
        Setting(.keyMap, "DisplayPerf", "Show performance", group: "Window", .keys(labels: ["Show performance"]),
                builtInDefault: "f"),
        Setting(.keyMap, "ToggleRenderer", "Switch renderer", group: "Window", .keys(labels: ["Switch renderer"]),
                builtInDefault: "r"),
        Setting(.keyMap, "ViewZoomIn", "Zoom in", group: "Zoom", .keys(labels: ["Zoom in"]),
                help: "While you play: less of the world, in bigger pixels. Needs the seamless overworld. On a detailed map it zooms the map.",
                builtInDefault: "Cmd+="),
        Setting(.keyMap, "ViewZoomOut", "Zoom out", group: "Zoom", .keys(labels: ["Zoom out"]),
                help: "While you play: more of the world, up to 200%. On a detailed map it zooms the map out.",
                builtInDefault: "Cmd+-"),
        Setting(.keyMap, "ViewZoomReset", "Zoom back", group: "Zoom", .keys(labels: ["Zoom back"]),
                help: "Back to the Zoom out setting of the Modern pane.", builtInDefault: "Cmd+0"),
        Setting(.keyMap, "Reset", "Reset", group: "Game", .keys(labels: ["Reset"]), builtInDefault: "Ctrl+r"),
        Setting(.keyMap, "Pause", "Pause", group: "Game", .keys(labels: ["Pause"]), builtInDefault: "Shift+p"),
        Setting(.keyMap, "PauseDimmed", "Pause (dimmed)", group: "Game", .keys(labels: ["Pause (dimmed)"]),
                builtInDefault: "p"),
        Setting(.keyMap, "Turbo", "Turbo", group: "Game", .keys(labels: ["Turbo"]), builtInDefault: "Tab"),
        Setting(.keyMap, "ReplayTurbo", "Replay turbo", group: "Game", .keys(labels: ["Replay turbo"]),
                builtInDefault: "t"),
        Setting(.keyMap, "StopReplay", "Stop replay", group: "Game", .keys(labels: ["Stop replay"]),
                builtInDefault: "l"),
        Setting(.keyMap, "ClearKeyLog", "Clear key log", group: "Game", .keys(labels: ["Clear key log"]),
                builtInDefault: "k"),
        Setting(.keyMap, "CheatLife", "Refill health", group: "Cheats", .keys(labels: ["Refill health"]),
                builtInDefault: "w"),
        Setting(.keyMap, "CheatKeys", "Add keys", group: "Cheats", .keys(labels: ["Add keys"]), builtInDefault: "o"),
        Setting(.keyMap, "CheatEquipment", "All equipment", group: "Cheats", .keys(labels: ["All equipment"]),
                builtInDefault: "Shift+w"),
        Setting(.keyMap, "CheatWalkThroughWalls", "Walk through walls", group: "Cheats",
                .keys(labels: ["Walk through walls"]), builtInDefault: "Ctrl+e"),
        Setting(.keyMap, "LoadRef", "Load reference save", group: "Reference saves", .keys(labels: refSlots),
                help: "Loads the reference saves in saves/ref. Off unless you set keys.", optional: true),
        Setting(.keyMap, "ReplayRef", "Replay reference save", group: "Reference saves", .keys(labels: refSlots),
                optional: true),
    ]

    static let gamepadMap: [Setting] = [
        Setting(.gamepadMap, "Controls", "Controller", group: "Controller", .gamepad(labels: snesButtons),
                help: "The gamepad buttons for the SNES controller buttons. The defaults follow button positions, so SNES A is the right face button (B on an Xbox-style pad). A button that another row has changes places with it. The left stick always moves Link.",
                builtInDefault: "DpadUp, DpadDown, DpadLeft, DpadRight, Back, Start, B, A, Y, X, Lb, Rb"),
    ]
}

// MARK: - Value codecs

/// Reads booleans like the game's `ParseBool`.
public func parseIniBool(_ value: String, numericOnly: Bool = false) -> Bool {
    let lower = value.lowercased()
    if numericOnly { return (Int(lower.prefix { $0.isNumber || $0 == "-" }) ?? 0) != 0 }
    return ["1", "true", "yes", "on"].contains(lower)
}

/// Splits a comma-separated list like the game's `NextDelim`, padded to `count`.
public func splitList(_ value: String, count: Int) -> [String] {
    var items = value.isEmpty ? [] : value.components(separatedBy: ",").map {
        $0.trimmingCharacters(in: .whitespaces)
    }
    if items.count < count { items += Array(repeating: "", count: count - items.count) }
    return Array(items.prefix(count))
}

/// Joins list items for the game: no space before a comma (the game trims only
/// leading spaces), and no trailing empty items.
public func joinList(_ items: [String]) -> String {
    var items = items.map { $0.trimmingCharacters(in: .whitespaces) }
    while items.last?.isEmpty == true { items.removeLast() }
    return items.joined(separator: ", ")
}

public struct AspectRatio: Equatable, Sendable {
    public static let ratios = ["4:3", "16:9", "16:10", "18:9"]

    public var ratio = "4:3"
    public var extendY = false
    public var unchangedSprites = false
    public var noVisualFixes = false

    public init(ratio: String = "4:3", extendY: Bool = false, unchangedSprites: Bool = false, noVisualFixes: Bool = false) {
        self.ratio = ratio
        self.extendY = extendY
        self.unchangedSprites = unchangedSprites
        self.noVisualFixes = noVisualFixes
    }

    public init(_ value: String) {
        for token in value.components(separatedBy: ",").map({ $0.trimmingCharacters(in: .whitespaces) }) {
            switch token {
            case "extend_y": extendY = true
            case "unchanged_sprites": unchangedSprites = true
            case "no_visual_fixes": noVisualFixes = true
            case let ratio where Self.ratios.contains(ratio): self.ratio = ratio
            default: break
            }
        }
    }

    public var isWidescreen: Bool { ratio != "4:3" }

    /// The game reads the tokens in order, so `extend_y` must come before the ratio.
    public var value: String {
        var tokens: [String] = []
        if extendY { tokens.append("extend_y") }
        tokens.append(ratio)
        if isWidescreen && unchangedSprites { tokens.append("unchanged_sprites") }
        if isWidescreen && noVisualFixes { tokens.append("no_visual_fixes") }
        return tokens.joined(separator: ", ")
    }
}

public struct WindowSize: Equatable, Sendable {
    public var width: Int?
    public var height: Int?

    public init(width: Int? = nil, height: Int? = nil) {
        self.width = width
        self.height = height
    }

    public init(_ value: String) {
        let parts = value.lowercased().components(separatedBy: "x").compactMap { Int($0.trimmingCharacters(in: .whitespaces)) }
        if parts.count == 2, parts[0] > 0, parts[1] > 0 {
            width = parts[0]
            height = parts[1]
        }
    }

    public var isAuto: Bool { width == nil || height == nil }
    public var value: String { isAuto ? "Auto" : "\(width!)x\(height!)" }
}
