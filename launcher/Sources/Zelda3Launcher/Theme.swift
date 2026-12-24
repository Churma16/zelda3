import SwiftUI

/// Colors and controls for the launcher window.
enum Theme {
    static let gold = Color(red: 1.0, green: 0.84, blue: 0.38)
    static let goldDeep = Color(red: 0.86, green: 0.6, blue: 0.16)
    static let ink = Color(red: 0.2, green: 0.12, blue: 0.0)
    static let forestTop = Color(red: 0.05, green: 0.2, blue: 0.15)
    static let forestBottom = Color(red: 0.01, green: 0.06, blue: 0.05)

    static let goldFill = LinearGradient(colors: [Color(red: 1.0, green: 0.9, blue: 0.55), goldDeep],
                                         startPoint: .top, endPoint: .bottom)
}

/// The Triforce: three gold triangles with beveled edges.
struct TriforceEmblem: View {
    /// The bevel width as a part of one triangle's side.
    var bevel: CGFloat = 0.09
    var glow = true

    var body: some View {
        Canvas { context, size in
            let side = min(size.width, size.height / (3.0.squareRoot() / 2))
            let height = side * 3.0.squareRoot() / 2
            let origin = CGPoint(x: (size.width - side) / 2, y: (size.height - height) / 2)
            let half = side / 2
            let gap = side * 0.012
            let corners = [
                CGPoint(x: origin.x + half / 2, y: origin.y),
                CGPoint(x: origin.x, y: origin.y + height / 2),
                CGPoint(x: origin.x + half, y: origin.y + height / 2),
            ]
            for corner in corners {
                drawTriangle(in: &context, topLeft: corner, side: half, gap: gap)
            }
        }
        .aspectRatio(2 / 3.0.squareRoot(), contentMode: .fit)
        .shadow(color: glow ? Theme.gold.opacity(0.45) : .clear, radius: 28)
    }

    private func drawTriangle(in context: inout GraphicsContext, topLeft: CGPoint, side: CGFloat, gap: CGFloat) {
        let height = side * 3.0.squareRoot() / 2
        let top = CGPoint(x: topLeft.x + side / 2, y: topLeft.y + gap * 1.7)
        let left = CGPoint(x: topLeft.x + gap * 1.5, y: topLeft.y + height - gap * 0.9)
        let right = CGPoint(x: topLeft.x + side - gap * 1.5, y: topLeft.y + height - gap * 0.9)
        let center = CGPoint(x: (top.x + left.x + right.x) / 3, y: (top.y + left.y + right.y) / 3)
        func inset(_ point: CGPoint) -> CGPoint {
            let amount = bevel * 2.2
            return CGPoint(x: point.x + (center.x - point.x) * amount, y: point.y + (center.y - point.y) * amount)
        }
        let (innerTop, innerLeft, innerRight) = (inset(top), inset(left), inset(right))

        func facet(_ points: [CGPoint], _ color: Color) {
            var path = Path()
            path.addLines(points)
            path.closeSubpath()
            context.fill(path, with: .color(color))
        }
        facet([top, left, innerLeft, innerTop], Color(red: 1.0, green: 0.95, blue: 0.7))
        facet([top, right, innerRight, innerTop], Color(red: 0.92, green: 0.66, blue: 0.2))
        facet([left, right, innerRight, innerLeft], Color(red: 0.66, green: 0.42, blue: 0.07))

        var face = Path()
        face.addLines([innerTop, innerRight, innerLeft])
        face.closeSubpath()
        context.fill(face, with: .linearGradient(
            Gradient(colors: [Color(red: 1.0, green: 0.88, blue: 0.45), Color(red: 0.93, green: 0.68, blue: 0.2)]),
            startPoint: innerTop, endPoint: CGPoint(x: innerTop.x, y: innerLeft.y)))
    }
}

/// The launcher's big buttons.
struct LauncherButtonStyle: ButtonStyle {
    var prominent = false

    func makeBody(configuration: Configuration) -> some View {
        LauncherButton(configuration: configuration, prominent: prominent)
    }

    private struct LauncherButton: View {
        let configuration: ButtonStyleConfiguration
        let prominent: Bool
        @Environment(\.isEnabled) private var isEnabled
        @State private var hovering = false

        var body: some View {
            let shape = RoundedRectangle(cornerRadius: 10, style: .continuous)
            configuration.label
                .font(.system(size: prominent ? 17 : 14, weight: .bold))
                .labelStyle(.titleAndIcon)
                .padding(.horizontal, prominent ? 34 : 18)
                .frame(minWidth: prominent ? 150 : 0, minHeight: prominent ? 48 : 40)
                .foregroundStyle(prominent ? Theme.ink : .white)
                .background {
                    if prominent {
                        shape.fill(Theme.goldFill)
                    } else {
                        shape.fill(.white.opacity(hovering ? 0.18 : 0.11))
                    }
                }
                .overlay(shape.strokeBorder(.white.opacity(prominent ? 0.45 : 0.16), lineWidth: 1))
                .brightness(prominent && hovering ? 0.05 : 0)
                .shadow(color: prominent && isEnabled ? Theme.gold.opacity(0.35) : .clear, radius: 14, y: 2)
                .scaleEffect(configuration.isPressed ? 0.97 : 1)
                .opacity(isEnabled ? 1 : 0.45)
                .contentShape(shape)
                .onHover { hovering = $0 }
                .animation(.easeOut(duration: 0.12), value: configuration.isPressed)
        }
    }
}
