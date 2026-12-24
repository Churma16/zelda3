import AppKit
import LauncherCore
import SwiftUI

/// Development aid: `Zelda3Launcher --snapshot <folder>` shows the launcher,
/// its sheets and each Advanced Settings pane, saves each as a PNG and quits.
/// It draws the windows itself, so it needs no Screen Recording permission.
/// It only reads settings and files.
@MainActor
enum Snapshot {
    static func runIfRequested(_ model: AppModel, openWindow: OpenWindowAction) async {
        let arguments = ProcessInfo.processInfo.arguments
        guard let flag = arguments.firstIndex(of: "--snapshot"), flag + 1 < arguments.count else { return }
        let folder = URL(filePath: arguments[flag + 1], directoryHint: .isDirectory)
        try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)

        try? await Task.sleep(for: .seconds(1))
        guard let main = window(id: "main") else { fail("no launcher window") }

        // The window as it opens: the setup sheet shows by itself until setup is done.
        save(main, to: folder.appending(path: "first-open.png"))
        model.showSetup()
        try? await Task.sleep(for: .milliseconds(900))
        save(main, to: folder.appending(path: "setup.png"))
        model.sheet = .settings
        try? await Task.sleep(for: .milliseconds(900))
        save(main, to: folder.appending(path: "settings.png"))
        await saveEnd(of: main.attachedSheet, in: main, to: folder.appending(path: "settings-end.png"))
        model.sheet = nil
        try? await Task.sleep(for: .milliseconds(900))
        save(main, to: folder.appending(path: "launcher.png"))

        openWindow(id: "advanced")
        try? await Task.sleep(for: .milliseconds(900))
        guard let advanced = window(id: "advanced") else { fail("no Advanced Settings window") }
        let panes: [(String, AdvancedPane, CGFloat)] = IniSection.allCases.map { section in
            let height: CGFloat = switch section {
            case .keyMap: 2100
            case .features: 1000
            case .graphics: 1150
            case .gamepadMap: 760
            default: 860
            }
            return (section.rawValue.lowercased(), .settings(section), height)
        } + [("modern", .modern, 1500), ("game", .game, 860)]
        for (name, pane, height) in panes {
            model.advancedPane = pane
            advanced.setContentSize(NSSize(width: 980, height: height))
            try? await Task.sleep(for: .milliseconds(900))
            save(advanced, to: folder.appending(path: "advanced-\(name).png"))
            await saveEnd(of: advanced, in: advanced, to: folder.appending(path: "advanced-\(name)-end.png"))
        }
        exit(0)
    }

    /// Scrolls `view` to its end and saves `window`, when `view` is shorter than what it shows.
    private static func saveEnd(of view: NSWindow?, in window: NSWindow, to url: URL) async {
        guard let scroll = tallScrollView(in: view?.contentView) else { return }
        let document = scroll.documentView!
        let end = document.isFlipped ? document.frame.height - scroll.contentView.bounds.height : 0
        scroll.contentView.scroll(to: NSPoint(x: 0, y: end))
        scroll.reflectScrolledClipView(scroll.contentView)
        try? await Task.sleep(for: .milliseconds(500))
        save(window, to: url)
    }

    /// The first scroll view whose content is taller than what it shows.
    private static func tallScrollView(in view: NSView?) -> NSScrollView? {
        guard let view else { return nil }
        if let scroll = view as? NSScrollView, let document = scroll.documentView,
           document.frame.height > scroll.contentView.bounds.height + 1 {
            return scroll
        }
        for child in view.subviews {
            if let found = tallScrollView(in: child) { return found }
        }
        return nil
    }

    /// SwiftUI names each window after its scene id.
    private static func window(id: String) -> NSWindow? {
        NSApp.windows.first { $0.identifier?.rawValue == id && $0.contentView != nil }
    }

    private static func fail(_ message: String) -> Never {
        FileHandle.standardError.write(Data("snapshot: \(message)\n".utf8))
        exit(1)
    }

    /// Saves the window, with its sheet drawn on top when one is open.
    private static func save(_ window: NSWindow, to url: URL) {
        guard let base = render(window) else { return }
        let size = window.frame.size
        let scale = window.backingScaleFactor
        guard let output = NSBitmapImageRep(
            bitmapDataPlanes: nil, pixelsWide: Int(size.width * scale), pixelsHigh: Int(size.height * scale),
            bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
            colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0) else { return }
        output.size = size
        NSGraphicsContext.saveGraphicsState()
        NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: output)
        base.draw(in: NSRect(origin: .zero, size: size))
        if let sheet = window.attachedSheet, let sheetImage = render(sheet) {
            NSColor.black.withAlphaComponent(0.25).setFill()
            NSRect(origin: .zero, size: size).fill(using: .sourceAtop)
            let origin = NSPoint(x: sheet.frame.minX - window.frame.minX, y: sheet.frame.minY - window.frame.minY)
            sheetImage.draw(in: NSRect(origin: origin, size: sheet.frame.size))
        }
        NSGraphicsContext.restoreGraphicsState()
        try? output.representation(using: .png, properties: [:])?.write(to: url)
        print("snapshot: \(url.path(percentEncoded: false))")
    }

    private static func render(_ window: NSWindow) -> NSBitmapImageRep? {
        // The frame view holds the title bar and toolbar as well as the content.
        guard let view = window.contentView?.superview ?? window.contentView,
              let bitmap = view.bitmapImageRepForCachingDisplay(in: view.bounds) else { return nil }
        view.cacheDisplay(in: view.bounds, to: bitmap)
        return bitmap
    }
}
