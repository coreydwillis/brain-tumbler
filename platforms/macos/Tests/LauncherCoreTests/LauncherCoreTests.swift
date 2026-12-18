import XCTest
@testable import LauncherCore

final class LauncherCoreTests: XCTestCase {
    func testRoomCodeRoundTrip() {
        let code = RoomCode.encode(ip: "192.168.1.42", port: 27777)
        XCTAssertEqual(code, "PSY-C0A8-012A-6C81")

        let decoded = RoomCode.decode(code!)
        XCTAssertEqual(decoded?.ip, "192.168.1.42")
        XCTAssertEqual(decoded?.port, 27777)

        let loose = RoomCode.decode("  psy-7f00-0001-6c81 ")
        XCTAssertEqual(loose?.ip, "127.0.0.1")
        XCTAssertEqual(loose?.port, 27777)

        let bareIP = RoomCode.decode("100.64.0.12")
        XCTAssertEqual(bareIP?.ip, "100.64.0.12")
        XCTAssertEqual(bareIP?.port, 27777)

        XCTAssertNil(RoomCode.decode("not-a-valid-code"))
    }

    func testParseLanBeacon() {
        let lobby = NetworkUtils.parseBeacon("PSYCOOP1|27777|3|16|hide_and_seek|CASA|HostRaz", senderIP: "192.168.1.10")
        XCTAssertNotNil(lobby)
        XCTAssertEqual(lobby?.hostIP, "192.168.1.10")
        XCTAssertEqual(lobby?.gamePort, 27777)
        XCTAssertEqual(lobby?.playerCount, 3)
        XCTAssertEqual(lobby?.gamemode, "hide_and_seek")
        XCTAssertEqual(lobby?.hostLevel, "CASA")
        XCTAssertEqual(lobby?.hostName, "HostRaz")
    }

    func testUpdatesSemverAndParsing() throws {
        XCTAssertTrue(Updates.isOutdated(current: "v0.5.0-alpha.3", latest: "v0.6.0-alpha.1"))
        XCTAssertTrue(Updates.isOutdated(current: "v0.6.0-alpha.1", latest: "v0.6.0"))
        XCTAssertFalse(Updates.isOutdated(current: "v0.6.0-alpha.1", latest: "v0.6.0-alpha.1"))
        XCTAssertFalse(Updates.isOutdated(current: "v0.6.0", latest: "v0.6.0-alpha.1"))

        let json = """
        [
          {
            "tag_name": "v0.7.0-alpha.1",
            "name": "psycoopdx v0.7.0-alpha.1",
            "draft": false,
            "prerelease": true,
            "html_url": "https://github.com/coreydwillis/psycoopdx/releases/tag/v0.7.0-alpha.1",
            "assets": [
              {
                "name": "PsyCoopDX_0.7.0_macOS.dmg",
                "browser_download_url": "https://example.com/PsyCoopDX_0.7.0_macOS.dmg"
              }
            ]
          }
        ]
        """.data(using: .utf8)!

        let upd = try Updates.parseLatestRelease(from: json, currentTag: "v0.6.0-alpha.1")
        XCTAssertNotNil(upd)
        XCTAssertEqual(upd?.tag, "v0.7.0-alpha.1")
        XCTAssertEqual(upd?.assetName, "PsyCoopDX_0.7.0_macOS.dmg")
    }
}
