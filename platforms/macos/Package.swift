// swift-tools-version:5.9
// Multiplayer's macOS launcher. Build the app with ./build.sh.
import PackageDescription

let package = Package(
    name: "BrainTumblerMultiplayer",
    platforms: [.macOS(.v13)],
    products: [
        .executable(name: "BrainTumblerMultiplayer", targets: ["BrainTumblerMultiplayer"]),
    ],
    targets: [
        .target(name: "LauncherCore", path: "Sources/LauncherCore"),
        .executableTarget(name: "BrainTumblerMultiplayer", dependencies: ["LauncherCore"], path: "Sources/BrainTumblerMultiplayer"),
        .testTarget(name: "LauncherCoreTests", dependencies: ["LauncherCore"], path: "Tests/LauncherCoreTests"),
    ]
)
