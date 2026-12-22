// swift-tools-version: 5.9
import PackageDescription

let package = Package(
    name: "PsychonautsLauncher",
    platforms: [.macOS(.v14)],
    products: [.executable(name: "PsychonautsLauncher", targets: ["PsychonautsLauncher"])],
    targets: [.executableTarget(name: "PsychonautsLauncher", path: "Sources")]
)
