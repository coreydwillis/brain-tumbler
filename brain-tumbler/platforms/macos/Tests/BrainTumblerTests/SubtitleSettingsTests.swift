import XCTest
@testable import BrainTumbler

final class SubtitleSettingsTests: XCTestCase {
    func testStreamingSettingsPreserveEachCopyAndValidateBounds() throws {
        let root = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        try FileManager.default.createDirectory(at: root, withIntermediateDirectories: true)
        defer { try? FileManager.default.removeItem(at: root) }
        let files = ["bundle.ini", "support.ini"].map { root.appendingPathComponent($0) }
        for file in files {
            try "[AudioSettings]\nPacketSize=1\nMusicPacketSize=bad\n[Other]\nValue=9\n".write(to: file, atomically: true, encoding: .utf8)
            let loaded = MacLauncherCore.loadAudioStreaming(from: file)
            XCTAssertEqual(loaded.0, 250)
            XCTAssertEqual(loaded.1, 350)
        }
        try MacLauncherCore.saveAudioStreaming(packet: 25, music: 1000, preload: false, urls: files)
        for file in files {
            let loaded = MacLauncherCore.loadAudioStreaming(from: file)
            XCTAssertEqual(loaded.0, 25)
            XCTAssertEqual(loaded.1, 1000)
            XCTAssertFalse(loaded.2)
            XCTAssertTrue(try String(contentsOf: file, encoding: .utf8).contains("[Other]\nValue=9"))
        }
        XCTAssertThrowsError(try MacLauncherCore.saveAudioStreaming(packet: 25, music: 1001, preload: true, urls: files))
        XCTAssertEqual(MacLauncherCore.loadAudioStreaming(from: files[0]).1, 1000)
    }
    func testUpdatesEachCopyWithoutReplacingOtherSettings() throws {
        let root = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        try FileManager.default.createDirectory(at: root, withIntermediateDirectories: true)
        defer { try? FileManager.default.removeItem(at: root) }
        let files = ["bundle.ini", "support.ini"].map { root.appendingPathComponent($0) }
        for (index, file) in files.enumerated() {
            try "[AudioSettings]\nMusicVolume=\(index)\nShowSubtitles=false\n".write(to: file, atomically: true, encoding: .utf8)
        }
        try MacLauncherCore.saveShowSubtitles(true, urls: files)
        for (index, file) in files.enumerated() {
            XCTAssertEqual(try String(contentsOf: file, encoding: .utf8),
                           "[AudioSettings]\nMusicVolume=\(index)\nShowSubtitles=true\n")
        }
    }

    func testPreservesOtherAudioSettings() throws {
        let root = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        let bundle = root.appendingPathComponent("Psychonauts.app")
        try FileManager.default.createDirectory(at: bundle, withIntermediateDirectories: true)
        defer { try? FileManager.default.removeItem(at: root) }
        let file = bundle.appendingPathComponent("AudioSettings.ini")
        let initial = "[AudioSettings]\r\nMusicVolume=0.5\r\nShowSubtitles=true\r\n[Other]\r\nValue=9\r\n"
        try initial.write(to: file, atomically: true, encoding: .utf8)
        XCTAssertTrue(MacLauncherCore.loadShowSubtitles(from: file))
        try MacLauncherCore.saveShowSubtitles(false, urls: [file])
        XCTAssertFalse(MacLauncherCore.loadShowSubtitles(from: file))
        XCTAssertEqual(try String(contentsOf: file, encoding: .utf8),
                       initial.replacingOccurrences(of: "ShowSubtitles=true", with: "ShowSubtitles=false"))
    }
    func testVolumeRoundTripPreservesOtherSettings() throws {
        let file = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        defer { try? FileManager.default.removeItem(at: file) }
        try "[AudioSettings]\nShowSubtitles=true\n[Other]\nValue=9\n".write(to: file, atomically: true, encoding: .utf8)
        let values = [0.2, 0.4, 0.6, 0.8]
        try MacLauncherCore.saveAudioVolumes(values, urls: [file])
        XCTAssertEqual(MacLauncherCore.loadAudioVolumes(from: file), values)
        XCTAssertTrue(MacLauncherCore.loadShowSubtitles(from: file))
        XCTAssertTrue(try String(contentsOf: file, encoding: .utf8).contains("[Other]\nValue=9"))
        XCTAssertThrowsError(try MacLauncherCore.saveAudioVolumes([2], urls: [file]))
    }
}
