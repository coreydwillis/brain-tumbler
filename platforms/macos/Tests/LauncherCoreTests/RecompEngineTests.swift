import Foundation
import XCTest
@testable import LauncherCore

final class RecompEngineTests: XCTestCase {
    private func makeTempDir() throws -> URL {
        let url = FileManager.default.temporaryDirectory
            .appendingPathComponent("brain-tumbler-multiplayer-recomp-test-\(UUID().uuidString)", isDirectory: true)
        try FileManager.default.createDirectory(at: url, withIntermediateDirectories: true)
        addTeardownBlock { try? FileManager.default.removeItem(at: url) }
        return url
    }

    func testEngineKindRawValues() {
        XCTAssertEqual(GameEngineKind(rawValue: "native"), .native)
        XCTAssertEqual(GameEngineKind(rawValue: "recomp"), .recomp)
        XCTAssertNil(GameEngineKind(rawValue: "unknown"))
    }

    func testWindowsExeDetectionCaseInsensitive() throws {
        let dir = try makeTempDir()
        XCTAssertNil(RecompEngine.windowsExe(in: dir))

        let exe = dir.appendingPathComponent("psychonauts.exe")
        try Data("stub".utf8).write(to: exe)
        XCTAssertEqual(RecompEngine.windowsExe(in: dir)?.lastPathComponent.lowercased(), "psychonauts.exe")
        XCTAssertEqual(RecompEngine.windowsExe(in: exe)?.path, exe.path)
        XCTAssertFalse(RecompEngine.isSupportedWindowsExe(exe))
    }

    func testSha256MatchesKnownDigest() throws {
        let dir = try makeTempDir()
        let file = dir.appendingPathComponent("sample.bin")
        try Data("abc".utf8).write(to: file)
        XCTAssertEqual(
            RecompEngine.sha256(of: file),
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
        )
    }

    func testCacheAndLaunchPaths() throws {
        let appSupport = try makeTempDir()
        let gameDir = appSupport.appendingPathComponent("WindowsGame", isDirectory: true)
        let bin = RecompEngine.cachedBinaryURL(appSupport: appSupport)
        let saves = RecompEngine.saveDirURL(appSupport: appSupport)
        XCTAssertTrue(bin.path.hasSuffix("/BrainTumbler/recomp/psychonauts"))
        XCTAssertTrue(saves.path.hasSuffix("/BrainTumbler/saves"))

        let args = RecompEngine.launchArguments(gameDir: gameDir, saveDir: saves, extraArgs: ["-windowed"])
        XCTAssertEqual(args, [gameDir.path, saves.path, "-windowed"])

        let build = RecompEngine.buildCommand(
            decompRepo: appSupport.appendingPathComponent("decomp"),
            windowsGameDir: gameDir,
            outputBinary: bin
        )
        XCTAssertEqual(build.executable, "/usr/bin/env")
        XCTAssertEqual(build.arguments.first, "bash")
        XCTAssertTrue(build.arguments[1].hasSuffix("/recomp/build_recomp.sh"))
        XCTAssertEqual(build.arguments[2], gameDir.path)
        XCTAssertEqual(build.arguments[3], bin.path)
    }

    func testMultiplayerNeedsABuildThatCanLoadIt() throws {
        let appSupport = try makeTempDir()
        let bin = RecompEngine.cachedBinaryURL(appSupport: appSupport)
        XCTAssertFalse(RecompEngine.supportsMultiplayer(appSupport: appSupport))
        try FileManager.default.createDirectory(at: bin.deletingLastPathComponent(), withIntermediateDirectories: true)
        try Data("older build RECOMP_PLUG\0".utf8).write(to: bin)
        XCTAssertFalse(RecompEngine.supportsMultiplayer(appSupport: appSupport))
        try Data("newer build RECOMP_PLUGIN\0 and more".utf8).write(to: bin)
        XCTAssertTrue(RecompEngine.supportsMultiplayer(appSupport: appSupport))
    }

    func testDisplaySettingsForRecomp() {
        let ini = "[DisplaySettings]\nFullScreen=true\r\nVSync=false\nGammaCorrection=1.250000\n"
        XCTAssertEqual(RecompEngine.displayEnvironment(ini), [
            "PSY_RECOMP_FULLSCREEN": "1", "PSY_RECOMP_VSYNC": "0", "PSY_RECOMP_GAMMA": "1.250000",
        ])
        XCTAssertEqual(RecompEngine.displayEnvironment("GammaCorrection=bright"), [:])
    }

    func testReadinessReportsMissingToolsAndBinary() throws {
        let appSupport = try makeTempDir()
        let emptyBinDir = try makeTempDir()
        let status = RecompEngine.readiness(
            windowsGameDir: nil,
            appSupport: appSupport,
            searchPaths: [emptyBinDir.path]
        )
        XCTAssertFalse(status.hasSupportedWindowsExe)
        XCTAssertFalse(status.hasCachedBinary)
        XCTAssertFalse(status.canLaunch)
        XCTAssertFalse(status.canBuild)
        XCTAssertEqual(status.missingTools, RecompEngine.requiredTools)
    }

    func testDisplaySettingsComeFromTheNewestCopy() throws {
        let dir = try makeTempDir()
        let shared = dir.appendingPathComponent("shared.ini")
        XCTAssertEqual(BrainTumblerBridge.launcherDisplaySettings(gameDir: "", shared: shared), shared)

        let app = dir.appendingPathComponent("Psychonauts.app", isDirectory: true)
        let program = app.appendingPathComponent("Contents/MacOS/Psychonauts")
        try FileManager.default.createDirectory(at: program.deletingLastPathComponent(), withIntermediateDirectories: true)
        try Data("stub".utf8).write(to: program)
        try FileManager.default.setAttributes([.posixPermissions: 0o755], ofItemAtPath: program.path)
        try Data("VSync=true".utf8).write(to: app.appendingPathComponent("DisplaySettings.ini"))
        let found = BrainTumblerBridge.launcherDisplaySettings(gameDir: dir.path, shared: shared)
        XCTAssertEqual(try String(contentsOf: found, encoding: .utf8), "VSync=true")

        try Data("VSync=false".utf8).write(to: shared)
        try FileManager.default.setAttributes([.modificationDate: Date().addingTimeInterval(60)], ofItemAtPath: shared.path)
        XCTAssertEqual(BrainTumblerBridge.launcherDisplaySettings(gameDir: dir.path, shared: shared), shared)
    }
}
