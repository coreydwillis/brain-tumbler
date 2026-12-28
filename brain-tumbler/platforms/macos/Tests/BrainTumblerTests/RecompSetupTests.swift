import XCTest
@testable import BrainTumbler

/// Which version starts, how a Windows copy is found, and what the launcher asks for next. No game files needed.
final class RecompSetupTests: XCTestCase {
    private var home: URL!

    override func setUpWithError() throws {
        home = FileManager.default.temporaryDirectory.appendingPathComponent("recomp-setup-\(UUID().uuidString)")
        try FileManager.default.createDirectory(at: home, withIntermediateDirectories: true)
    }

    override func tearDownWithError() throws {
        try FileManager.default.removeItem(at: home)
    }

    @discardableResult
    private func file(_ path: String, _ bytes: [UInt8] = [1]) throws -> URL {
        let url = home.appendingPathComponent(path)
        try FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
        try Data(bytes).write(to: url)
        return url
    }

    private func readiness(
        chosen: Bool = true, _ source: RecompSourceKind, supported: Bool = false, built: Bool = false,
        unpacked: Bool = false, missing: [String] = [], outdated: Bool = false
    ) -> RecompReadiness {
        RecompReadiness(hasChosenSource: chosen, sourceKind: source, hasSupportedWindowsExe: supported, hasCachedBinary: built,
                        hasUnpackedGame: unpacked, missingSystemTools: missing, supportsLibrary: built, buildOutdated: outdated)
    }

    func testDefaultVersion() {
        XCTAssertEqual(RecompEngineKind.recommended(appleSilicon: true), .recomp)
        XCTAssertEqual(RecompEngineKind.recommended(appleSilicon: false), .original)
        // 2.1.4 and older saved this for the original. Everyone starts with the recommended version once.
        XCTAssertNil(RecompEngineKind(rawValue: "native"))
    }

    func testFindsInstallerInDownloads() throws {
        XCTAssertNil(RecompBuilder.autoDetectWindowsSource(home: home))
        let installer = try file("Downloads/setup_psychonauts_2.2.0.13.exe")
        try file("Downloads/setup_psychonauts_2.2.0.13-1.bin")
        // Empty until Firefox has the whole file
        try file("Downloads/setup_psychonauts_2.2.0.13-2.bin", [])
        let part = RecompBuilder.autoDetectWindowsSource(home: home)
        XCTAssertEqual(part?.lastPathComponent, installer.lastPathComponent)
        XCTAssertFalse(RecompBuilder.isComplete(installer))

        try file("Downloads/setup_psychonauts_2.2.0.13-2.bin")
        XCTAssertTrue(RecompBuilder.isComplete(installer))
    }

    func testFindsInstallerInItsOwnFolder() throws {
        // A complete installer comes before one that isn't
        try file("Desktop/setup_psychonauts_1.exe")
        for name in ["setup_psychonauts_2.exe", "setup_psychonauts_2-1.bin", "setup_psychonauts_2-2.bin"] {
            try file("Downloads/Psychonauts GOG/\(name)")
        }
        XCTAssertEqual(RecompBuilder.autoDetectWindowsSource(home: home)?.lastPathComponent, "setup_psychonauts_2.exe")
    }

    func testOtherVersionsOfTheGameAreNotFound() throws {
        let game = try file("Games/Psychonauts/Psychonauts.exe")
        XCTAssertNil(RecompBuilder.autoDetectWindowsSource(home: home))
        XCTAssertFalse(RecompBuilder.isComplete(game.deletingLastPathComponent()))
    }

    func testAnUnfinishedUnpackingIsNotUsed() throws {
        let gone = home.appendingPathComponent("Downloads/setup_psychonauts_2.exe")
        let unpacked = RecompBuilder.extractedGameDataURL(appSupport: home)
        try file("BrainTumbler/game-data/Psychonauts.exe")
        try file("BrainTumbler/game-data/.extract-complete")
        // Not the file that Recomp is made from
        XCTAssertFalse(RecompBuilder.hasUnpackedGame(appSupport: home))
        XCTAssertEqual(RecompBuilder.usableSource(gone, appSupport: home), gone)
        XCTAssertNotEqual(RecompBuilder.usableSource(gone, appSupport: home), unpacked)
    }

    func testBuildIsForThisProcessor() throws {
        let arm = try file("arm", [0xcf, 0xfa, 0xed, 0xfe, 0x0c, 0, 0, 1, 0])
        let intel = try file("intel", [0xcf, 0xfa, 0xed, 0xfe, 0x07, 0, 0, 1, 0])
        XCTAssertTrue(RecompBuilder.isBuilt(for: "arm64", arm))
        XCTAssertFalse(RecompBuilder.isBuilt(for: "x86_64", arm))
        XCTAssertTrue(RecompBuilder.isBuilt(for: "x86_64", intel))
        XCTAssertFalse(RecompBuilder.isBuilt(for: "arm64", intel))
        XCTAssertFalse(RecompBuilder.isBuilt(for: "arm64", try file("short", [0xcf])))
    }

    func testNextStep() {
        let folder = RecompSourceKind.installedFolder(home)
        let installer = RecompSourceKind.gogOfflineInstaller(home.appendingPathComponent("setup_psychonauts_2.exe"))
        XCTAssertEqual(readiness(chosen: false, .none).step, .needsCopy)
        XCTAssertEqual(readiness(.none).step, .notFound)
        XCTAssertEqual(readiness(folder).step, .wrongVersion)
        XCTAssertEqual(readiness(.gogMissingParts(home.appendingPathComponent("setup_psychonauts_2.exe"))).step,
                       .missingParts("setup_psychonauts_2.exe"))
        XCTAssertEqual(readiness(folder, supported: true).step, .readyToBuild)
        XCTAssertEqual(readiness(installer, missing: ["git"]).step, .needsTools)
        XCTAssertEqual(readiness(folder, supported: true, built: true).step, .ready)
        XCTAssertEqual(readiness(folder, supported: true, built: true, outdated: true).step, .updateAvailable)
        // The installer alone isn't a game to play
        XCTAssertEqual(readiness(installer, built: true).step, .readyToBuild)
        XCTAssertEqual(readiness(installer, built: true, unpacked: true).step, .ready)
    }

    func testMultiplayerAndLeftoverLevelsUseTheGamesFolder() {
        let installer = RecompSourceKind.gogOfflineInstaller(home.appendingPathComponent("setup_psychonauts_2.exe"))
        XCTAssertEqual(readiness(.installedFolder(home), supported: true).gameFolder, home)
        XCTAssertNil(readiness(.installedFolder(home)).gameFolder)
        XCTAssertNil(readiness(installer).gameFolder)
        XCTAssertEqual(readiness(installer, unpacked: true).gameFolder, RecompBuilder.extractedGameDataURL())
        XCTAssertNil(readiness(.none).gameFolder)
    }

    func testWhatAnOlderBuildCanStillStart() {
        func title(_ play: RecompPlay, library: Bool = false, original: Bool = false) -> String? {
            RecompUpdateOffer.make(for: play, supportsLibrary: library, hasOriginal: original).playTitle
        }
        XCTAssertEqual(title(.multiplayer, library: true), "Play This Build")
        XCTAssertEqual(title(.level, library: true), "Play This Build")
        XCTAssertEqual(title(.story), "Play This Build")
        XCTAssertNil(title(.level))
        XCTAssertNil(title(.multiplayer))
        XCTAssertEqual(title(.multiplayer, original: true), "Play the Original")
    }

    func testBuildsOnlyWhenThereIsSomethingNew() {
        let folder = RecompSourceKind.installedFolder(home)
        XCTAssertTrue(readiness(folder, supported: true).wantsBuild)
        XCTAssertTrue(readiness(folder, supported: true, built: true, outdated: true).wantsBuild)
        XCTAssertFalse(readiness(folder, supported: true, built: true).wantsBuild)
        XCTAssertFalse(readiness(folder, supported: true, missing: ["clang"]).wantsBuild)
        XCTAssertFalse(readiness(.none).wantsBuild)
        XCTAssertFalse(RecompReadiness.unknown.wantsBuild)
    }
}
