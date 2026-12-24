// swift-tools-version: 6.0
import PackageDescription

let package = Package(
    name: "Zelda3Launcher",
    platforms: [.macOS(.v15), .iOS("27.0"), .tvOS("27.0")],
    // For the iPad app and the Apple TV app (`ios/`), which share this code.
    products: [.library(name: "LauncherCore", targets: ["LauncherCore"])],
    targets: [
        // Settings file model, settings schema, key names and game folder checks.
        // No UI code, so the tests can cover all of it.
        .target(name: "LauncherCore"),
        // The way into the game that the one-app build links into the app's program.
        .target(name: "GameMode"),
        // The SwiftUI app.
        .executableTarget(name: "Zelda3Launcher", dependencies: ["LauncherCore", "GameMode"]),
        .testTarget(name: "LauncherCoreTests", dependencies: ["LauncherCore"]),
    ]
)
