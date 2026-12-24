import Foundation

/// Converts Mac key presses to the SDL key names the game reads
/// (`SDL_GetKeyFromName`), and formats bindings for display.
public enum KeyNames {
    /// Keys whose name does not depend on the keyboard layout, by Mac virtual key code.
    public static let special: [UInt16: String] = [
        36: "Return", 48: "Tab", 49: "Space", 51: "Backspace", 53: "Escape", 57: "CapsLock",
        114: "Insert", 115: "Home", 116: "PageUp", 117: "Delete", 119: "End", 121: "PageDown",
        123: "Left", 124: "Right", 125: "Down", 126: "Up",
        122: "F1", 120: "F2", 99: "F3", 118: "F4", 96: "F5", 97: "F6", 98: "F7", 100: "F8",
        101: "F9", 109: "F10", 103: "F11", 111: "F12", 105: "F13", 107: "F14", 113: "F15",
        65: "Keypad .", 67: "Keypad *", 69: "Keypad +", 71: "Numlock", 75: "Keypad /", 76: "Keypad Enter",
        78: "Keypad -", 81: "Keypad =", 82: "Keypad 0", 83: "Keypad 1", 84: "Keypad 2", 85: "Keypad 3",
        86: "Keypad 4", 87: "Keypad 5", 88: "Keypad 6", 89: "Keypad 7", 91: "Keypad 8", 92: "Keypad 9",
    ]

    /// Modifier keys, which can be bound on their own (Select is Right Shift by default).
    public static let modifiers: [UInt16: String] = [
        56: "Left Shift", 60: "Right Shift", 59: "Left Ctrl", 62: "Right Ctrl",
        58: "Left Alt", 61: "Right Alt", 55: "Left GUI", 54: "Right GUI",
    ]

    /// US-layout names by position, used when the layout gives no usable character.
    static let positional: [UInt16: String] = [
        0: "a", 1: "s", 2: "d", 3: "f", 4: "h", 5: "g", 6: "z", 7: "x", 8: "c", 9: "v", 11: "b", 12: "q",
        13: "w", 14: "e", 15: "r", 16: "y", 17: "t", 18: "1", 19: "2", 20: "3", 21: "4", 22: "6", 23: "5",
        24: "=", 25: "9", 26: "7", 27: "-", 28: "8", 29: "0", 30: "]", 31: "o", 32: "u", 33: "[", 34: "i",
        35: "p", 37: "l", 38: "j", 39: "'", 40: "k", 41: ";", 42: "\\", 43: ",", 44: "/", 45: "n",
        46: "m", 47: ".", 50: "`",
    ]

    /// The SDL name of a key press.
    ///
    /// - Parameters:
    ///   - keyCode: the Mac virtual key code.
    ///   - character: the key's character with no modifiers, from the current layout.
    ///     SDL names printable keys by their character, so this keeps non-US layouts right.
    /// - Returns: nil for keys the game cannot bind. `#` and `,` cannot be bound:
    ///   `#` starts a comment and `,` separates list items.
    public static func sdlName(keyCode: UInt16, character: String?) -> String? {
        if let name = special[keyCode] ?? modifiers[keyCode] { return name }
        var name = positional[keyCode]
        if let character, character.count == 1, let scalar = character.unicodeScalars.first,
           scalar.isASCII, scalar.value > 32, scalar.value < 127 {
            name = character.lowercased()
        }
        guard let name, name != "#", name != "," else { return nil }
        return name
    }

    /// Builds `Shift+Ctrl+Alt+Cmd+key`.
    public static func binding(key: String, shift: Bool, control: Bool, option: Bool, command: Bool = false) -> String {
        var prefix = ""
        if shift { prefix += "Shift+" }
        if control { prefix += "Ctrl+" }
        if option { prefix += "Alt+" }
        if command { prefix += "Cmd+" }
        return prefix + key
    }

    /// Formats `Shift+F1` as `⇧F1`, `Ctrl+Up` as `⌃↑`, `Cmd+=` as `⌘=` and `x` as `X`.
    public static func display(_ binding: String) -> String {
        var rest = Substring(binding.trimmingCharacters(in: .whitespaces))
        var symbols = ""
        while true {
            if let next = dropPrefix(rest, "Shift+") { symbols += "⇧"; rest = next }
            else if let next = dropPrefix(rest, "Ctrl+") { symbols += "⌃"; rest = next }
            else if let next = dropPrefix(rest, "Alt+") { symbols += "⌥"; rest = next }
            else if let next = dropPrefix(rest, "Cmd+") ?? dropPrefix(rest, "Gui+") { symbols += "⌘"; rest = next }
            else { break }
        }
        let key = String(rest)
        let pretty: String
        switch key.lowercased() {
        case "up": pretty = "↑"
        case "down": pretty = "↓"
        case "left": pretty = "←"
        case "right": pretty = "→"
        case "return": pretty = "Return"
        case "left alt": pretty = "Left Option"
        case "right alt": pretty = "Right Option"
        case "left gui": pretty = "Left Command"
        case "right gui": pretty = "Right Command"
        case "left ctrl": pretty = "Left Control"
        case "right ctrl": pretty = "Right Control"
        default: pretty = key.count == 1 ? key.uppercased() : key
        }
        return symbols + pretty
    }

    /// The same key with different spelling (`ctrl+X`, `Ctrl+x`) compares equal.
    public static func normalized(_ binding: String) -> String {
        binding.trimmingCharacters(in: .whitespaces).lowercased()
    }

    private static func dropPrefix(_ text: Substring, _ prefix: String) -> Substring? {
        guard text.lowercased().hasPrefix(prefix.lowercased()) else { return nil }
        return text.dropFirst(prefix.count)
    }
}

/// Gamepad button names the game reads (`ParseGamepadButtonName`).
public enum GamepadButtons {
    public static let all: [Choice] = [
        Choice("DpadUp", "D-pad up"), Choice("DpadDown", "D-pad down"),
        Choice("DpadLeft", "D-pad left"), Choice("DpadRight", "D-pad right"),
        Choice("A", "A"), Choice("B", "B"), Choice("X", "X"), Choice("Y", "Y"),
        Choice("Lb", "Left bumper (LB)"), Choice("Rb", "Right bumper (RB)"),
        Choice("L2", "Left trigger (L2)"), Choice("R2", "Right trigger (R2)"),
        Choice("L3", "Left stick press (L3)"), Choice("R3", "Right stick press (R3)"),
        Choice("Back", "Back / Select"), Choice("Start", "Start"), Choice("Guide", "Guide"),
    ]

    /// The list with `button` at `index`. A place that had the button gets the button that was
    /// at `index`: the game gives a controller button to one place only, the last one in the list.
    public static func assign(_ button: String, to index: Int, in list: [String]) -> [String] {
        var list = list
        if !button.isEmpty, let other = list.firstIndex(of: button) { list[other] = list[index] }
        list[index] = button
        return list
    }

    /// The letter that a Nintendo controller has on a button. The names go by the button's
    /// place as on an Xbox controller, where A and B, and X and Y, are the other way round.
    public static func nintendoLetter(_ button: String) -> String {
        ["A": "B", "B": "A", "X": "Y", "Y": "X"][button] ?? button
    }

    /// Maps spellings the game also accepts to the name used in the picker.
    public static func canonical(_ value: String) -> String {
        let trimmed = value.trimmingCharacters(in: .whitespaces)
        switch trimmed.lowercased() {
        case "l1": return "Lb"
        case "r1": return "Rb"
        default:
            return all.first { $0.value.caseInsensitiveCompare(trimmed) == .orderedSame }?.value ?? trimmed
        }
    }
}
