// swift-tools-version: 5.9
import PackageDescription

let package = Package(
    name: "BrainTumbler",
    platforms: [.macOS(.v14)],
    products: [.executable(name: "BrainTumbler", targets: ["BrainTumbler"])],
    targets: [.executableTarget(name: "BrainTumbler", path: "Sources")]
)
