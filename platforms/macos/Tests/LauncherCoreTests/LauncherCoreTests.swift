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
}
