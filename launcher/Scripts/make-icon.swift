// Draws Resources/AppIcon.icns: three beveled gold triangles (the Triforce)
// on a dark green rounded square. Also draws the iPad app's icon, the same picture
// on a full square, and the Apple TV app's icon and Top Shelf pictures, the same picture
// on a wide canvas (ios/Zelda3/Assets.xcassets).
// Run from the launcher folder: swift Scripts/make-icon.swift
import AppKit

func color(_ red: CGFloat, _ green: CGFloat, _ blue: CGFloat) -> NSColor {
    NSColor(srgbRed: red, green: green, blue: blue, alpha: 1)
}

func polygon(_ points: [NSPoint]) -> NSBezierPath {
    let path = NSBezierPath()
    path.move(to: points[0])
    for point in points.dropFirst() { path.line(to: point) }
    path.close()
    return path
}

/// How far the corners of a drawn triangle sit inside its cell, in parts of the cell's side.
let insetTop: CGFloat = 0.051
let insetBase: CGFloat = 0.027
let insetSide: CGFloat = 0.045

/// One triangle with three bevel facets around a gradient face.
/// `bottomLeft` is the corner of its cell, in AppKit coordinates (y grows upward).
func drawTriangle(bottomLeft: NSPoint, side: CGFloat) {
    let height = side * 3.0.squareRoot() / 2
    let top = NSPoint(x: bottomLeft.x + side / 2, y: bottomLeft.y + height - side * insetTop)
    let left = NSPoint(x: bottomLeft.x + side * insetSide, y: bottomLeft.y + side * insetBase)
    let right = NSPoint(x: bottomLeft.x + side - side * insetSide, y: bottomLeft.y + side * insetBase)
    let center = NSPoint(x: (top.x + left.x + right.x) / 3, y: (top.y + left.y + right.y) / 3)
    func inset(_ point: NSPoint) -> NSPoint {
        NSPoint(x: point.x + (center.x - point.x) * 0.2, y: point.y + (center.y - point.y) * 0.2)
    }
    let (innerTop, innerLeft, innerRight) = (inset(top), inset(left), inset(right))

    color(1.0, 0.95, 0.7).setFill()
    polygon([top, left, innerLeft, innerTop]).fill()
    color(0.92, 0.66, 0.2).setFill()
    polygon([top, right, innerRight, innerTop]).fill()
    color(0.62, 0.38, 0.05).setFill()
    polygon([left, right, innerRight, innerLeft]).fill()
    NSGradient(starting: color(1.0, 0.88, 0.45), ending: color(0.93, 0.66, 0.18))!
        .draw(in: polygon([innerTop, innerRight, innerLeft]), angle: -90)

    color(0.35, 0.2, 0.0).withAlphaComponent(0.55).setStroke()
    let outline = polygon([top, right, left])
    outline.lineWidth = side * 0.012
    outline.lineJoinStyle = .miter
    outline.stroke()
}

/// A bitmap, and the drawing context on it with 1024 units for the bitmap's height.
func canvas(_ width: Int, _ height: Int) -> NSBitmapImageRep {
    let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: width, pixelsHigh: height, bitsPerSample: 8,
                               samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB,
                               bytesPerRow: 0, bitsPerPixel: 0)!
    let scale = CGFloat(height) / 1024
    NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: rep)
    NSGraphicsContext.current?.cgContext.scaleBy(x: scale, y: scale)
    return rep
}

// The whole Triforce: an equilateral triangle 640 pt wide. A triangle has most of its area
// low: with its box in the middle of the square it looks too low. So the middle of the drawn
// box (not of the cells: the insets differ) sits `lift` above the middle of the square.
let side: CGFloat = 640
let height = side * 3.0.squareRoot() / 2
let lift: CGFloat = 24
let middle = NSPoint(x: 512, y: 512 + lift)

/// The green of the icon in `shape`, with a warm glow behind the triangles.
func drawBack(_ shape: NSBezierPath) {
    NSGraphicsContext.saveGraphicsState()
    shape.addClip()
    NSGradient(starting: color(0.1, 0.36, 0.25), ending: color(0.02, 0.1, 0.07))!.draw(in: shape, angle: -90)
    NSGradient(starting: color(1.0, 0.82, 0.35).withAlphaComponent(0.32),
               ending: color(1.0, 0.82, 0.35).withAlphaComponent(0))!
        .draw(fromCenter: middle, radius: 0, toCenter: middle, radius: 420, options: [])
    NSGraphicsContext.restoreGraphicsState()
}

func drawTriforce() {
    let drawnMiddle = (height - side / 2 * insetTop + side / 2 * insetBase) / 2
    let origin = NSPoint(x: middle.x - side / 2, y: middle.y - drawnMiddle)
    NSGraphicsContext.saveGraphicsState()
    let glow = NSShadow()
    glow.shadowBlurRadius = 30
    glow.shadowOffset = .zero
    glow.shadowColor = color(1.0, 0.8, 0.3).withAlphaComponent(0.55)
    glow.set()
    drawTriangle(bottomLeft: origin, side: side / 2)
    drawTriangle(bottomLeft: NSPoint(x: origin.x + side / 2, y: origin.y), side: side / 2)
    drawTriangle(bottomLeft: NSPoint(x: origin.x + side / 4, y: origin.y + height / 2), side: side / 2)
    NSGraphicsContext.restoreGraphicsState()
}

/// A picture for the Apple TV: the canvas is wide, with the Triforce in its middle. The icon
/// has two layers, which tvOS moves apart when the icon has the focus: `back` is the green,
/// `front` the Triforce on nothing. A Top Shelf picture has both.
func renderWide(_ width: Int, _ height: Int, back: Bool, front: Bool) -> NSBitmapImageRep {
    NSGraphicsContext.saveGraphicsState()
    defer { NSGraphicsContext.restoreGraphicsState() }
    let rep = canvas(width, height)
    // The canvas in units, and the Triforce a little larger than on the square.
    let (units, grow) = (1024 * CGFloat(width) / CGFloat(height), 1.1)
    let place = NSAffineTransform()
    place.translateX(by: units / 2, yBy: 512)
    place.scale(by: grow)
    place.translateX(by: -512, yBy: -512)
    place.concat()
    let whole = NSRect(x: 512 - units / 2 / grow, y: 512 - 512 / grow, width: units / grow, height: 1024 / grow)
    if back { drawBack(NSBezierPath(rect: whole)) }
    if front { drawTriforce() }
    return rep
}

/// `fullSquare`: an iOS icon. The square fills the canvas, and the system rounds its corners.
func render(_ pixels: Int, fullSquare: Bool = false) -> NSBitmapImageRep {
    NSGraphicsContext.saveGraphicsState()
    let rep = canvas(pixels, pixels)

    // Apple's Mac icon grid: an 824 pt rounded square centered on a 1024 pt canvas.
    let frame = NSRect(x: 100, y: 100, width: 824, height: 824)
    var square = NSBezierPath(roundedRect: frame, xRadius: 185, yRadius: 185)
    if fullSquare {
        let grow = NSAffineTransform()
        grow.translateX(by: 512, yBy: 512)
        grow.scale(by: 1024 / frame.width)
        grow.translateX(by: -512, yBy: -512)
        grow.concat()
        square = NSBezierPath(rect: frame)
    }
    NSGraphicsContext.saveGraphicsState()
    let shadow = NSShadow()
    shadow.shadowBlurRadius = 24
    shadow.shadowOffset = NSSize(width: 0, height: -10)
    shadow.shadowColor = NSColor.black.withAlphaComponent(0.3)
    shadow.set()
    color(0.03, 0.14, 0.1).setFill()
    square.fill()
    NSGraphicsContext.restoreGraphicsState()

    drawBack(square)
    drawTriforce()
    NSGraphicsContext.restoreGraphicsState()
    return rep
}

/// Writes a PNG, or a JPEG for a name with `.jpg`: a large picture with no clear parts is far smaller so.
func write(_ rep: NSBitmapImageRep, _ path: String) {
    let data = path.hasSuffix(".jpg") ? rep.representation(using: .jpeg, properties: [.compressionFactor: 0.9])
        : rep.representation(using: .png, properties: [:])
    try! data!.write(to: URL(filePath: path))
}

let iconset = URL(filePath: NSTemporaryDirectory()).appending(path: "AppIcon.iconset")
try? FileManager.default.removeItem(at: iconset)
try! FileManager.default.createDirectory(at: iconset, withIntermediateDirectories: true)
for points in [16, 32, 128, 256, 512] {
    for factor in [1, 2] {
        let name = factor == 1 ? "icon_\(points)x\(points).png" : "icon_\(points)x\(points)@2x.png"
        try! render(points * factor).representation(using: .png, properties: [:])!.write(to: iconset.appending(path: name))
    }
}
let assets = "../ios/Zelda3/Assets.xcassets/"
write(render(1024, fullSquare: true), assets + "AppIcon.appiconset/AppIcon.png")
// The Apple TV: the icon's two layers in each size, and the two Top Shelf pictures.
let tv = assets + "App Icon & Top Shelf Image.brandassets/"
for (stack, file, width, height) in [("App Icon", "icon", 400, 240), ("App Icon", "icon@2x", 800, 480),
                                     ("App Icon - App Store", "icon", 1280, 768)] {
    write(renderWide(width, height, back: false, front: true), tv + "\(stack).imagestack/Front.imagestacklayer/Content.imageset/\(file).png")
    write(renderWide(width, height, back: true, front: false), tv + "\(stack).imagestack/Back.imagestacklayer/Content.imageset/\(file).png")
}
for (shelf, width) in [("Top Shelf Image", 1920), ("Top Shelf Image Wide", 2320)] {
    write(renderWide(width, 720, back: true, front: true), tv + "\(shelf).imageset/shelf.jpg")
    write(renderWide(width * 2, 1440, back: true, front: true), tv + "\(shelf).imageset/shelf@2x.jpg")
}
// A full-size preview, for checking the drawing.
if let preview = CommandLine.arguments.dropFirst().first {
    write(render(1024), preview)
}
let iconutil = Process()
iconutil.executableURL = URL(filePath: "/usr/bin/iconutil")
iconutil.arguments = ["-c", "icns", iconset.path, "-o", "Resources/AppIcon.icns"]
try! iconutil.run()
iconutil.waitUntilExit()
print(iconutil.terminationStatus == 0 ? "Wrote Resources/AppIcon.icns" : "iconutil failed")
