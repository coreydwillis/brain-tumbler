import XCTest
@testable import BrainTumbler

final class SettingsSearchTests: XCTestCase {
    func testRankingAndAliases() {
        XCTAssertTrue(SettingsSearch.find("  ?! ").isEmpty)
        XCTAssertEqual(SettingsSearch.find("GAMMA").first?.title, "Gamma")
        XCTAssertEqual(SettingsSearch.find("fps cap").first?.title, "Frame Limit")
        XCTAssertEqual(SettingsSearch.find("god mode").first?.title, "Invincibility")
        XCTAssertEqual(SettingsSearch.find("rumble gamepad").first?.tab, "controls")
        XCTAssertLessThanOrEqual(SettingsSearch.find("camera").count, 12)
    }
}
