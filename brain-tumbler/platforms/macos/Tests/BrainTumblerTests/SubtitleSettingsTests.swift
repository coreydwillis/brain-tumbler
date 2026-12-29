import XCTest
@testable import BrainTumbler

final class SubtitleSettingsTests: XCTestCase {
    func testPreservesOtherAudioSettings() throws {
        let root = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        let bundle = root.appendingPathComponent("Psychonauts.app")
        try FileManager.default.createDirectory(at: bundle, withIntermediateDirectories: true)
        defer { try? FileManager.default.removeItem(at: root) }
        let file = bundle.appendingPathComponent("AudioSettings.ini")
        let initial = "[AudioSettings]\r\nMusicVolume=0.5\r\nShowSubtitles=true\r\n[Other]\r\nValue=9\r\n"
        try initial.write(to: file, atomically: true, encoding: .utf8)
        XCTAssertTrue(MacLauncherCore.loadShowSubtitles(gameDir: root.path))
        try MacLauncherCore.saveShowSubtitles(false, gameDir: root.path)
        XCTAssertFalse(MacLauncherCore.loadShowSubtitles(gameDir: root.path))
        XCTAssertEqual(try String(contentsOf: file, encoding: .utf8),
                       initial.replacingOccurrences(of: "ShowSubtitles=true", with: "ShowSubtitles=false"))
    }
}
