import XCTest
@testable import LauncherCore

final class DiscordJoinTests: XCTestCase {
    private func dispatch(_ evt: String, _ secret: String) -> String {
        "{\"cmd\":\"DISPATCH\",\"evt\":\"\(evt)\",\"data\":{\"secret\":\"\(secret)\"}}"
    }

    func testFramingRoundTrip() {
        var buf = DiscordJoin.encodeFrame(1, "{\"a\":1}")
        buf.append(DiscordJoin.encodeFrame(3, "{}"))
        let frames = DiscordJoin.decodeFrames(&buf)
        XCTAssertEqual(frames?.count, 2)
        XCTAssertEqual(frames?[0].0, 1)
        XCTAssertEqual(frames?[0].1, "{\"a\":1}")
        XCTAssertEqual(frames?[1].0, 3)
        XCTAssertTrue(buf.isEmpty)

        var partial = DiscordJoin.encodeFrame(1, "{\"a\":1}").prefix(9)
        XCTAssertEqual(DiscordJoin.decodeFrames(&partial)?.count, 0)

        var huge = Data([1, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0x7F])
        XCTAssertNil(DiscordJoin.decodeFrames(&huge))
    }

    func testOnlyValidInvitesPass() {
        let good = "braintumbler://psynet.example.com:27779/CAMP-482"
        XCTAssertEqual(DiscordJoin.inviteFromEvent(dispatch("ACTIVITY_JOIN", good)), good)
        XCTAssertNil(DiscordJoin.inviteFromEvent(dispatch("ACTIVITY_JOIN", "https://evil.example.com/x")))
        XCTAssertNil(DiscordJoin.inviteFromEvent(dispatch("ACTIVITY_JOIN", "braintumbler://psynet.example.com:27779/1234")))
        XCTAssertNil(DiscordJoin.inviteFromEvent(dispatch("ACTIVITY_SPECTATE", good)))
        XCTAssertNil(DiscordJoin.inviteFromEvent("not json"))
    }

    func testAppIdAndLaunchArgs() {
        XCTAssertTrue(DiscordJoin.isValidAppId("123456789012345678"))
        XCTAssertFalse(DiscordJoin.isValidAppId(""))
        XCTAssertFalse(DiscordJoin.isValidAppId("12345678901234567x"))
        XCTAssertTrue(DiscordJoin.isDiscordLaunchArg("--discord-join"))
        XCTAssertTrue(DiscordJoin.isDiscordLaunchArg("discord-123456789012345678://"))
        XCTAssertFalse(DiscordJoin.isDiscordLaunchArg("braintumbler://psynet.example.com/CAMP-482"))
        if DiscordJoin.appId.isEmpty {
            XCTAssertNil(DiscordJoin.start { _ in })
        }
    }

    func testIpcPaths() {
        let paths = DiscordJoin.ipcCandidatePaths(env: ["TMPDIR": "/var/folders/x/T/"])
        XCTAssertEqual(paths.first, "/var/folders/x/T/discord-ipc-0")
        XCTAssertTrue(paths.contains("/tmp/discord-ipc-9"))
    }

    func testAnInviteGoesToTheRunningGame() throws {
        let folder = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        defer { try? FileManager.default.removeItem(at: folder) }
        let file = folder.appendingPathComponent("join-request.txt")
        XCTAssertFalse(JoinRequest.give("braintumbler://a.example.com:1/CAMP-1", folder: folder, timeout: 0.3))
        XCTAssertFalse(FileManager.default.fileExists(atPath: file.path))
        let game = expectation(description: "the game takes it")
        DispatchQueue.global().async {
            for _ in 0..<100 {
                if let text = try? String(contentsOf: file, encoding: .utf8) {
                    XCTAssertEqual(text, "braintumbler://a.example.com:1/CAMP-1\n")
                    try? FileManager.default.removeItem(at: file)
                    game.fulfill()
                    return
                }
                Thread.sleep(forTimeInterval: 0.02)
            }
        }
        XCTAssertTrue(JoinRequest.give(" braintumbler://a.example.com:1/CAMP-1 ", folder: folder, timeout: 5))
        wait(for: [game], timeout: 5)
    }
}
