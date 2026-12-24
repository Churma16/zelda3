// The on-screen controls: a D-pad and the SNES buttons over the game, for a player with no
// controller. `Host.h` declares these functions for the game's loop.
import SwiftUI

#if os(tvOS)
/// An Apple TV has no touch screen.
@_cdecl("Host_TouchButtons")
public func hostTouchButtons() -> Int32 { 0 }

/// A TV has no camera in its screen.
@_cdecl("Host_SideInsets")
public func hostSideInsets(_ insets: UnsafeMutablePointer<Float>) { (insets[0], insets[1]) = (0, 0) }
#else

/// When the controls show. Each device has its own choice, so it is in the app's defaults and
/// not in the game's settings file.
enum TouchControls: String, CaseIterable {
    case automatic = "Automatic", on = "On", off = "Off"

    static let key = "touchControls"

    /// An iPad is large to hold and play on, so its controls wait until the player wants them.
    @MainActor static var standard: Self { appScene?.traitCollection.userInterfaceIdiom == .pad ? .off : .automatic }

    @MainActor fileprivate static var shows: Bool {
        var letters = false
        switch UserDefaults.standard.string(forKey: key).flatMap(Self.init) ?? standard {
        case .automatic: return Host_Controller(&letters) == nil
        case .on: return true
        case .off: return false
        }
    }
}

@MainActor private let controls = ControlsView()

/// The game's loop asks this each frame: the buttons that are down, as the game's joypad bits.
@_cdecl("Host_TouchButtons")
public func hostTouchButtons() -> Int32 {
    MainActor.assumeIsolated {
        // The game makes a new window at each start. In the game's own view, the controls turn
        // and resize with the game, and the settings screen stays above them.
        if let game = gameView, controls.superview !== game {
            controls.frame = game.bounds
            controls.autoresizingMask = [.flexibleWidth, .flexibleHeight]
            game.addSubview(controls)
        }
        controls.isHidden = !TouchControls.shows
        return controls.take()
    }
}

/// The camera of an iPhone is at one side or at both, and it changes with the hinge of an iPhone
/// Duo and with the way the player holds the device.
@_cdecl("Host_SideInsets")
public func hostSideInsets(_ insets: UnsafeMutablePointer<Float>) {
    (insets[0], insets[1]) = MainActor.assumeIsolated {
        let safe = gameView?.safeAreaInsets ?? .zero, width = gameView?.bounds.width ?? 1
        return (Float(safe.left / width), Float(safe.right / width))
    }
}

/// One view reads all fingers, so a thumb can roll from one button to the next. A touch beside
/// the controls goes to the game's view, which shows the gear.
private final class ControlsView: UIView {
    /// The joypad's bits, in the order of `HandleCommand` in `src/main.c`.
    private static let keys: [(name: String, label: String, bit: Int32)] = [
        ("▲\u{FE0E}", "Up", 16), ("▼\u{FE0E}", "Down", 32), ("◀\u{FE0E}", "Left", 64), ("▶\u{FE0E}", "Right", 128),
        ("X", "X", 512), ("B", "B", 1), ("Y", "Y", 2), ("A", "A", 256),
        ("L", "L", 1024), ("R", "R", 2048), ("Select", "Select", 4), ("Start", "Start", 8),
    ]
    /// The D-pad's eight directions, clockwise from the right.
    private static let directions: [Int32] = [128, 128 | 32, 32, 32 | 64, 64, 64 | 16, 16, 16 | 128]

    private let views = keys.map { key in
        let view = UILabel()
        view.text = key.name
        view.accessibilityLabel = key.label
        view.accessibilityTraits = .button
        view.textAlignment = .center
        view.textColor = .white
        view.layer.borderColor = UIColor.white.withAlphaComponent(0.5).cgColor
        view.layer.borderWidth = 1.5
        view.clipsToBounds = true
        return view
    }
    /// The width of a round button. The rest of the layout follows from it.
    private var unit: CGFloat = 0
    /// The buttons that each finger holds, and the finger that is on the D-pad.
    private var held: [UITouch: Int32] = [:]
    private var padTouch: UITouch?
    /// The buttons that went down since the game's last frame. A short tap can end before it.
    private var pressed: Int32 = 0

    init() {
        super.init(frame: .zero)
        isMultipleTouchEnabled = true
        views.forEach(addSubview)
        showHeld()
    }

    required init?(coder: NSCoder) { fatalError("not in a storyboard") }

    /// The buttons for the game's next frame.
    func take() -> Int32 {
        if isHidden, !held.isEmpty {
            (held, padTouch) = ([:], nil)
            showHeld()
        }
        defer { pressed = 0 }
        return isHidden ? 0 : pressed | down
    }

    private var down: Int32 { held.values.reduce(0, |) }

    /// The thumbs' places: at the sides, 28% up the screen, or as low as a small screen needs.
    override func layoutSubviews() {
        let area = bounds.inset(by: safeAreaInsets)
        unit = min(60, area.height / 6.5, area.width / 12)
        let left = area.minX + unit * 1.6, right = area.maxX - unit * 1.6
        let y = area.maxY - max(unit * 1.6, area.height * 0.28)
        // Places a button by its middle. The width and the height are in units.
        func place(_ index: Int, _ x: CGFloat, _ y: CGFloat, _ width: CGFloat = 1, _ height: CGFloat = 1) {
            let view = views[index]
            view.bounds.size = CGSize(width: unit * width, height: unit * height)
            view.center = CGPoint(x: x, y: y)
            view.layer.cornerRadius = unit * (index < 4 ? 0.2 : height / 2)
            view.font = .systemFont(ofSize: unit * (index < 10 ? 0.4 : 0.24), weight: .bold)
        }
        let step = unit * 0.95
        for (first, x) in [(0, left), (4, right)] {
            place(first, x, y - step)
            place(first + 1, x, y + step)
            place(first + 2, x - step, y)
            place(first + 3, x + step, y)
        }
        place(8, left, y - unit * 2.1, 1.6, 0.65)
        place(9, right, y - unit * 2.1, 1.6, 0.65)
        place(10, left + unit * 2.4, area.maxY - unit * 0.4, 1.2, 0.5)
        place(11, right - unit * 2.4, area.maxY - unit * 0.4, 1.2, 0.5)
    }

    /// The D-pad's middle: between its up and down buttons.
    private func fromPad(_ point: CGPoint) -> CGPoint {
        CGPoint(x: point.x - views[0].center.x, y: point.y - views[2].center.y)
    }

    private func isOnPad(_ point: CGPoint) -> Bool {
        let from = fromPad(point)
        return hypot(from.x, from.y) < unit * 1.7
    }

    /// The button under the finger, with some space around it. The D-pad has its own rule.
    private func button(at point: CGPoint) -> Int32 {
        let near = unit * 0.15
        return views.indices.dropFirst(4).first { views[$0].frame.insetBy(dx: -near, dy: -near).contains(point) }.map { Self.keys[$0].bit } ?? 0
    }

    override func point(inside point: CGPoint, with event: UIEvent?) -> Bool { isOnPad(point) || button(at: point) != 0 }

    override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
        if padTouch == nil { padTouch = touches.first { isOnPad($0.location(in: self)) } }
        touchesMoved(touches, with: event)
    }

    override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {
        for touch in touches {
            let point = touch.location(in: self)
            guard touch === padTouch else {
                held[touch] = button(at: point)
                continue
            }
            // The thumb steers from the D-pad's middle, also when it slides off the D-pad.
            let from = fromPad(point)
            let eighth = Int((atan2(from.y, from.x) / (.pi / 4)).rounded()) & 7
            held[touch] = hypot(from.x, from.y) < unit * 0.25 ? 0 : Self.directions[eighth]
        }
        pressed |= down
        showHeld()
    }

    override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {
        for touch in touches {
            held[touch] = nil
            if touch === padTouch { padTouch = nil }
        }
        showHeld()
    }

    override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) { touchesEnded(touches, with: event) }

    private func showHeld() {
        for (view, key) in zip(views, Self.keys) {
            view.backgroundColor = down & key.bit != 0 ? .white.withAlphaComponent(0.55) : .black.withAlphaComponent(0.35)
        }
    }
}
#endif
