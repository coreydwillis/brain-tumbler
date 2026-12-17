// swift-tools-version:5.9
// psycoopdx native macOS launcher. Build the .app and .dmg with ./build.sh --dmg.
import PackageDescription

let package = Package(
    name: "PsyCoopDX",
    platforms: [.macOS(.v13)],
    products: [
        .executable(name: "PsyCoopDX", targets: ["PsyCoopDX"]),
    ],
    targets: [
        .target(name: "LauncherCore", path: "Sources/LauncherCore"),
        .executableTarget(name: "PsyCoopDX", dependencies: ["LauncherCore"], path: "Sources/PsyCoopDX"),
        .testTarget(name: "LauncherCoreTests", dependencies: ["LauncherCore"], path: "Tests/LauncherCoreTests"),
    ]
)
