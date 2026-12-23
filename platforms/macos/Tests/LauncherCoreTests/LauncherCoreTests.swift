import CryptoKit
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
        XCTAssertEqual(lobby?.joinable, false)   // versions up to 2.0 don't send a version
        let same = NetworkUtils.parseBeacon("PSYCOOP1|27777|3|16|coop|CASA|Raz|0|Camp|\(NetworkUtils.protocolVersion)", senderIP: "192.168.1.10")
        XCTAssertEqual(same?.joinable, true)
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
            "html_url": "https://github.com/coreydwillis/brain-tumbler/releases/tag/v0.7.0-alpha.1",
            "assets": [
              {
                "name": "PsyCoopDX_0.7.0_macOS.dmg",
                "browser_download_url": "https://github.com/coreydwillis/brain-tumbler/releases/download/v0.7.0-alpha.1/PsyCoopDX_0.7.0_macOS.dmg"
              }
            ]
          }
        ]
        """.data(using: .utf8)!

        XCTAssertNil(try Updates.parseLatestRelease(from: json, currentTag: "v0.6.0-alpha.1"))
        let upd = try Updates.parseLatestRelease(from: json, currentTag: "v0.6.0-alpha.1", includePrereleases: true)
        XCTAssertNotNil(upd)
        XCTAssertEqual(upd?.tag, "v0.7.0-alpha.1")
        XCTAssertEqual(upd?.assetName, "PsyCoopDX_0.7.0_macOS.dmg")
    }

    func testSignedReleaseFileList() async throws {
        let key = Curve25519.Signing.PrivateKey()
        let pub = key.publicKey.rawRepresentation.base64EncodedString()
        let digest = String(repeating: "ab", count: 32)
        let sums = Data("\(digest)  PsyCoopDX_9.9.9_macOS.dmg\n\(String(repeating: "cd", count: 32))  Other.flatpak\n".utf8)
        let sig = try key.signature(for: Updates.releaseMessage(tag: "v9.9.9", sums: sums)).base64EncodedString()
        XCTAssertEqual(try Updates.signedSHA256(sums: sums, signature: sig, assetName: "PsyCoopDX_9.9.9_macOS.dmg", tag: "v9.9.9", publicKeyBase64: pub), digest)
        XCTAssertThrowsError(try Updates.signedSHA256(sums: sums + Data("x".utf8), signature: sig, assetName: "PsyCoopDX_9.9.9_macOS.dmg", tag: "v9.9.9", publicKeyBase64: pub))
        XCTAssertThrowsError(try Updates.signedSHA256(sums: sums, signature: sig, assetName: "Missing.dmg", tag: "v9.9.9", publicKeyBase64: pub))
        XCTAssertThrowsError(try Updates.signedSHA256(sums: sums, signature: sig, assetName: "PsyCoopDX_9.9.9_macOS.dmg", tag: "v10.0.0", publicKeyBase64: pub))
        let other = Curve25519.Signing.PrivateKey().publicKey.rawRepresentation.base64EncodedString()
        XCTAssertThrowsError(try Updates.signedSHA256(sums: sums, signature: sig, assetName: "PsyCoopDX_9.9.9_macOS.dmg", tag: "v9.9.9", publicKeyBase64: other))

        let json = """
        [{"tag_name": "v9.9.9", "draft": false, "prerelease": false,
          "html_url": "https://github.com/coreydwillis/brain-tumbler/releases/tag/v9.9.9",
          "assets": [
            {"name": "PsyCoopDX_9.9.9_macOS.dmg", "digest": "sha256:\(String(repeating: "ef", count: 32))",
             "browser_download_url": "https://github.com/coreydwillis/brain-tumbler/releases/download/v9.9.9/PsyCoopDX_9.9.9_macOS.dmg"},
            {"name": "SHA256SUMS", "browser_download_url": "https://github.com/coreydwillis/brain-tumbler/releases/download/v9.9.9/SHA256SUMS"},
            {"name": "SHA256SUMS.sig", "browser_download_url": "https://github.com/coreydwillis/brain-tumbler/releases/download/v9.9.9/SHA256SUMS.sig"}
          ]}]
        """.data(using: .utf8)!
        let upd = try XCTUnwrap(try Updates.parseLatestRelease(from: json, currentTag: "v1.0.0"))
        XCTAssertEqual(upd.sumsURL?.lastPathComponent, "SHA256SUMS")
        XCTAssertEqual(upd.sigURL?.lastPathComponent, "SHA256SUMS.sig")
        XCTAssertEqual(upd.assetName, "PsyCoopDX_9.9.9_macOS.dmg")
        // Without a key, the hash GitHub reports is used as before.
        let unkeyed = try await Updates.expectedSHA256(for: upd, publicKeyBase64: "")
        XCTAssertEqual(unkeyed, String(repeating: "ef", count: 32))
        // Without either, there is nothing to verify the download with.
        let unchecked = ReleaseUpdate(tag: "v9.9.9", title: "", htmlURL: upd.htmlURL, assetName: upd.assetName,
                                      assetURL: upd.assetURL, prerelease: false)
        do {
            _ = try await Updates.expectedSHA256(for: unchecked, publicKeyBase64: "")
            XCTFail("a release without a checksum should be refused")
        } catch {}
        // With a key, a release without the signed list is refused.
        let unsigned = ReleaseUpdate(tag: "v9.9.9", title: "", htmlURL: upd.htmlURL, assetName: upd.assetName,
                                     assetURL: upd.assetURL, prerelease: false, sha256: upd.sha256)
        do {
            _ = try await Updates.expectedSHA256(for: unsigned, publicKeyBase64: pub)
            XCTFail("an unsigned release should be refused")
        } catch {}
        XCTAssertEqual(Updates.parseSums("\(digest) *a.dmg\r\nbad line\n")["a.dmg"], digest)
    }

    func testUpdatesSecurityRejectsUntrustedHostsAndTraversal() throws {
        XCTAssertTrue(Updates.isTrustedGitHubURL(URL(string: "https://github.com/coreydwillis/brain-tumbler")!))
        XCTAssertFalse(Updates.isTrustedGitHubURL(URL(string: "http://github.com/coreydwillis/brain-tumbler")!))
        XCTAssertFalse(Updates.isTrustedGitHubURL(URL(string: "https://example.com/evil.dmg")!))
        XCTAssertFalse(Updates.isTrustedGitHubURL(URL(string: "file:///etc/passwd")!))

        XCTAssertEqual(Updates.safeAssetFilename("../../evil.dmg", fallback: "fb.dmg"), "fb.dmg")
        XCTAssertEqual(Updates.safeAssetFilename(".hidden.dmg", fallback: "fb.dmg"), "fb.dmg")
        XCTAssertEqual(Updates.safeAssetFilename("PsyCoopDX_0.9.7_macOS.dmg", fallback: "fb.dmg"), "PsyCoopDX_0.9.7_macOS.dmg")

        let spoofed = """
        [
          {
            "tag_name": "v9.9.9",
            "html_url": "https://evil.example/phish",
            "assets": [
              {
                "name": "../../evil.dmg",
                "browser_download_url": "https://evil.example/evil.dmg"
              },
              {
                "name": "PsyCoopDX_9.9.9_macOS.dmg",
                "browser_download_url": "https://evil.example/PsyCoopDX_9.9.9_macOS.dmg"
              }
            ]
          }
        ]
        """.data(using: .utf8)!
        let upd = try Updates.parseLatestRelease(from: spoofed, currentTag: "v0.9.6")
        XCTAssertNotNil(upd)
        XCTAssertEqual(upd?.htmlURL.absoluteString, "https://github.com/coreydwillis/brain-tumbler/releases")
        XCTAssertNil(upd?.assetURL)
        XCTAssertNil(upd?.assetName)
    }

    func testRelayHostValidationAndJoinClassification() {
        // Bare port numbers like "27779" must be rejected!
        XCTAssertNil(NetworkUtils.parseHostPort("27779"))
        XCTAssertNil(NetworkUtils.parseHostPort("http://relay.example.com:27779"))
        XCTAssertNil(NetworkUtils.parseHostPort(":27779"))

        let parsed = NetworkUtils.parseHostPort("relay.example.com:27779")
        XCTAssertEqual(parsed?.host, "relay.example.com")
        XCTAssertEqual(parsed?.port, 27779)

        let defaultPort = NetworkUtils.parseHostPort("udp://100.64.1.2")
        XCTAssertEqual(defaultPort?.host, "100.64.1.2")
        XCTAssertEqual(defaultPort?.port, 27779)

        let gen = NetworkUtils.generateRoomCode()
        XCTAssertTrue(gen.contains("-"))
        XCTAssertGreaterThanOrEqual(gen.count, 7)

        let inv = NetworkUtils.classifyJoinTarget("PSY-7F00-0001-6C81")
        XCTAssertEqual(inv.kind, .inviteCode)
        XCTAssertTrue(inv.ready)
        XCTAssertEqual(inv.host, "127.0.0.1")
        XCTAssertEqual(inv.port, 27777)

        let ip = NetworkUtils.classifyJoinTarget("192.168.1.50:27778")
        XCTAssertEqual(ip.kind, .directIP)
        XCTAssertTrue(ip.ready)
        XCTAssertEqual(ip.port, 27778)

        let roomNoRelay = NetworkUtils.classifyJoinTarget("CAMP-482", relaySpec: "")
        XCTAssertEqual(roomNoRelay.kind, .roomCode)
        XCTAssertFalse(roomNoRelay.ready)

        let roomWithRelay = NetworkUtils.classifyJoinTarget("CAMP-482", relaySpec: "relay.example.com:27779")
        XCTAssertEqual(roomWithRelay.kind, .roomCode)
        XCTAssertTrue(roomWithRelay.ready)
        XCTAssertEqual(roomWithRelay.host, "relay.example.com")
        XCTAssertEqual(roomWithRelay.roomCode, "CAMP-482")

        // 1-step Online Invites (ROOM@host:port and psycoop://host:port/ROOM)
        XCTAssertEqual(NetworkUtils.formatOnlineInvite(roomCode: "CAMP-482", relaySpec: "relay.example.com:27779"), "CAMP-482@relay.example.com:27779")
        let onlineAt = NetworkUtils.parseOnlineInvite("CAMP-482@relay.example.com:27779")
        XCTAssertEqual(onlineAt?.roomCode, "CAMP-482")
        XCTAssertEqual(onlineAt?.host, "relay.example.com")
        XCTAssertEqual(onlineAt?.port, 27779)

        XCTAssertEqual(NetworkUtils.parseOnlineInvite("CAMP-482@relay.example.com:27779#ABCD-EFGH-JKLM-NPQR")?.host, "relay.example.com")
        let onlineURI = NetworkUtils.parseOnlineInvite("psycoop://relay.example.com:27779/CAMP-482")
        XCTAssertEqual(onlineURI?.roomCode, "CAMP-482")
        XCTAssertEqual(onlineURI?.host, "relay.example.com")
        XCTAssertEqual(onlineURI?.port, 27779)

        // Crafted URIs with control chars, newlines, or excessive length must be rejected
        XCTAssertNil(NetworkUtils.parseOnlineInvite("psycoop://relay.example.com:27779/CAMP-482\n&evil"))
        XCTAssertNil(NetworkUtils.parseOnlineInvite("CAMP-482\u{0000}@relay.example.com:27779"))
        XCTAssertNil(NetworkUtils.parseOnlineInvite("psycoop://\(String(repeating: "a", count: 400))/CAMP-482"))

        let pinned = NetworkUtils.classifyJoinTarget("CAMP-482@relay.example.com:27779#abcd-efgh-jkmn-pqrs")
        XCTAssertEqual(pinned.kind, .roomCode)
        XCTAssertEqual(pinned.roomCode, "CAMP-482")
        XCTAssertEqual(pinned.hostFingerprint, "ABCDEFGHJKMNPQRS")
        XCTAssertEqual(NetworkUtils.splitHostFingerprint("CAMP-1@h.example.com#ABCDEFGHJKMNPQR0").fingerprint, "")
        let classifiedOnline = NetworkUtils.classifyJoinTarget("CAMP-482@relay.example.com:27779", relaySpec: "")
        XCTAssertEqual(classifiedOnline.kind, .roomCode)
        XCTAssertTrue(classifiedOnline.ready)
        XCTAssertEqual(classifiedOnline.host, "relay.example.com")
        XCTAssertEqual(classifiedOnline.port, 27779)
        XCTAssertEqual(classifiedOnline.roomCode, "CAMP-482")

        let recents = NetworkUtils.recordRecentRelay(["old.example.com:27779", "27779"], relaySpec: "relay.example.com")
        XCTAssertEqual(recents, ["relay.example.com:27779", "old.example.com:27779"])
    }

    func testFindsAndChoosesTheGame() throws {
        let fm = FileManager.default
        let tmp = fm.temporaryDirectory.appendingPathComponent("psycoop-finder-\(UUID().uuidString)").standardizedFileURL
        defer { try? fm.removeItem(at: tmp) }
        let home = tmp.appendingPathComponent("home"), apps = tmp.appendingPathComponent("Applications")
        func install(_ app: URL) throws {
            let bin = app.appendingPathComponent("Contents/MacOS")
            try fm.createDirectory(at: bin, withIntermediateDirectories: true)
            XCTAssertTrue(fm.createFile(atPath: bin.appendingPathComponent("Psychonauts").path, contents: Data("x".utf8),
                                        attributes: [.posixPermissions: 0o755]))
        }
        func all() -> [GameCopy] { GameFinder.findAll(home: home, applications: apps, launcherDir: nil) }
        func known(given: URL? = nil, saved: String = "") -> String? {
            GameFinder.known(given: given, saved: saved, launcherDir: nil, all: all)?.path
        }
        try fm.createDirectory(at: apps, withIntermediateDirectories: true)
        XCTAssertEqual(all(), [])
        XCTAssertNil(known())
        XCTAssertNil(GameFinder.copy(near: apps))

        // The only copy starts without asking
        let first = apps.appendingPathComponent("Psychonauts.app")
        try install(first)
        XCTAssertEqual(known(), first.path)
        XCTAssertEqual(GameFinder.copy(near: apps)?.url.path, first.path)

        // A second one, in another Steam library, means the player chooses
        let library = tmp.appendingPathComponent("Library2")
        let second = library.appendingPathComponent("steamapps/common/Psychonauts/Psychonauts.app")
        try install(second)
        let steamapps = home.appendingPathComponent("Library/Application Support/Steam/steamapps")
        try fm.createDirectory(at: steamapps, withIntermediateDirectories: true)
        try "\"libraryfolders\" { \"1\" { \"path\" \"\(library.path)\" } }"
            .write(to: steamapps.appendingPathComponent("libraryfolders.vdf"), atomically: true, encoding: .utf8)
        XCTAssertEqual(all().map(\.url.path), [first.path, second.path])
        XCTAssertEqual(all().last?.store, "Steam")
        XCTAssertEqual(GameFinder.copy(near: library)?.url.path, second.path)
        XCTAssertNil(known())
        XCTAssertEqual(known(saved: second.path), second.path)
        XCTAssertEqual(known(given: first, saved: second.path), first.path)
        XCTAssertNil(known(saved: "/gone/Psychonauts.app"))
    }

    func testCleanUnsealedBundleRootPreservesContentsOnly() throws {
        let fm = FileManager.default
        let tmp = fm.temporaryDirectory.appendingPathComponent("psycoop-bundle-test-\(UUID().uuidString)", isDirectory: true)
        defer { try? fm.removeItem(at: tmp) }

        let contents = tmp.appendingPathComponent("Contents/MacOS", isDirectory: true)
        try fm.createDirectory(at: contents, withIntermediateDirectories: true)
        try "bin".write(to: contents.appendingPathComponent("Psychonauts"), atomically: true, encoding: .utf8)
        try "ds".write(to: tmp.appendingPathComponent(".DS_Store"), atomically: true, encoding: .utf8)
        try "ini".write(to: tmp.appendingPathComponent("psycoopdx.ini"), atomically: true, encoding: .utf8)
        let extraDir = tmp.appendingPathComponent("Support", isDirectory: true)
        try fm.createDirectory(at: extraDir, withIntermediateDirectories: true)

        let removed = Set(GameLauncher.cleanUnsealedBundleRoot(at: tmp))
        XCTAssertTrue(removed.contains(".DS_Store"))
        XCTAssertTrue(removed.contains("psycoopdx.ini"))
        XCTAssertTrue(removed.contains("Support"))
        XCTAssertTrue(fm.fileExists(atPath: contents.appendingPathComponent("Psychonauts").path))
        XCTAssertFalse(fm.fileExists(atPath: tmp.appendingPathComponent(".DS_Store").path))
        XCTAssertFalse(fm.fileExists(atPath: extraDir.path))
    }

    func testLevelCategoriesAndCoopSaveBrowser() throws {
        let catCodes = PsyCoopCatalog.levelCategories.flatMap { $0.levels.map { $0.id } }
        let flatCodes = PsyCoopCatalog.startLevels.map { $0.id }
        XCTAssertEqual(flatCodes.count, 48)
        XCTAssertEqual(catCodes.count, Set(catCodes).count)
        XCTAssertEqual(Set(catCodes), Set(flatCodes))
        XCTAssertEqual(PsyCoopCatalog.characters.count, 100)
        XCTAssertTrue(PsyCoopCatalog.characters.contains(where: { $0.id == "sheegor" }))
        XCTAssertTrue(PsyCoopCatalog.characters.contains(where: { $0.id == "matador" }))
        XCTAssertTrue(PsyCoopCatalog.characters.contains(where: { $0.id == "napoleon" }))
        XCTAssertTrue(PsyCoopCatalog.characters.contains(where: { $0.id == "bvraz" }))
        XCTAssertTrue(PsyCoopCatalog.characters.contains(where: { $0.id == "fredtshirt" }))
        XCTAssertTrue(PsyCoopCatalog.characters.contains(where: { $0.id == "tiger" }))
        XCTAssertTrue(PsyCoopCatalog.characters.contains(where: { $0.id == "edgar" }))
        XCTAssertTrue(PsyCoopCatalog.characters.contains(where: { $0.id == "crispin" }))
        XCTAssertTrue(PsyCoopCatalog.characters.contains(where: { $0.id == "kochamara" }))
        XCTAssertTrue(PsyCoopCatalog.characters.contains(where: { $0.id == "augustus" }))
        XCTAssertTrue(PsyCoopCatalog.characters.contains(where: { $0.id == "chops" }))

        let lockedLan = NetworkUtils.parseBeacon("PSYCOOP1|27777|2|16|coop|CAMA|RazHost|1|Secret Camp", senderIP: "192.168.1.25")
        XCTAssertNotNil(lockedLan)
        XCTAssertEqual(lockedLan?.hasPassword, true)
        XCTAssertEqual(lockedLan?.serverName, "Secret Camp")

        let fm = FileManager.default
        let tmp = fm.temporaryDirectory.appendingPathComponent("psycoop-save-test-\(UUID().uuidString)", isDirectory: true)
        try fm.createDirectory(at: tmp, withIntermediateDirectories: true)
        defer { try? fm.removeItem(at: tmp) }

        let saveFile = tmp.appendingPathComponent("slot1.psycoop")
        try "PSYCOOPSAVE1\nslot_id=slot1\nlast_level=MMI1\npsi_rank=21\n".write(to: saveFile, atomically: true, encoding: .utf8)
        let slots = CoopSaveBrowser.listSlots(in: tmp)
        XCTAssertEqual(slots.count, 4)
        XCTAssertTrue(slots[1].hasSave)
        XCTAssertTrue(slots[1].label.contains("Rank 21"))
        XCTAssertTrue(CoopSaveBrowser.deleteSlot("slot1", in: tmp))
        XCTAssertFalse(CoopSaveBrowser.listSlots(in: tmp)[1].hasSave)
    }

    func testAnimalPortraitIsDrawnFromItsModel() throws {
        func little<T: FixedWidthInteger>(_ value: T) -> Data { withUnsafeBytes(of: value.littleEndian) { Data($0) } }
        func entry(_ name: String) -> Data { little(UInt16(name.utf8.count + 1)) + Data(name.utf8) + Data([0]) }

        var ppf = Data("TPAK".utf8) + entry("textures\\characters\\salamander\\salamander.dds")
        for value: UInt32 in [0, 0, 0, 0, 16, 16, 1, 0, 0, 0, 0] { ppf += little(value) }
        for _ in 0..<256 { ppf += Data([5, 20, 100, 255]) }

        // One square on the point the camera looks at, with a front and a back
        var plb = Data("CYSP".utf8) + little(UInt32(4))
        for corner: (Float, Float) in [(17, 1), (43, 1), (17, 27), (43, 27)] {
            for value in [corner.0, corner.1, -16] { plb += little(value.bitPattern) }
            plb += little(UInt32(0))
        }
        plb += little(UInt32(0)) + little(UInt32(1)) + little(Float(1).bitPattern)
        for _ in 0..<8 { plb += little(Int16(16000)) }
        for value: UInt32 in [0, 10, 4] { plb += little(value) }
        for index: UInt16 in [0, 1, 2, 3, 3, 1, 1, 0, 3, 2] { plb += little(index) }
        plb += Data(repeating: 0, count: 64)
        ppf += Data("MPAK".utf8) + entry("characters\\salamander.plb") + little(UInt16(3)) + little(UInt32(plb.count)) + plb

        let path = "characters/salamander.plb"
        let png = try XCTUnwrap(CharacterPortraitExtractor.extractHeadDDS(from: ppf, wantedBasenames: [path])[path])
        XCTAssertTrue(png.starts(with: [0x89, 0x50, 0x4E, 0x47]))
    }

    func testCharacterPortraitExtractorCoversRosterAndDecodesDXT1() throws {
        XCTAssertEqual(CharacterPortraitExtractor.sources.count, PsyCoopCatalog.characters.count)
        for c in PsyCoopCatalog.characters {
            XCTAssertNotNil(CharacterPortraitExtractor.sources[c.id], "Missing portrait source for \(c.id)")
        }

        // Verify synthetic TPAK DXT1 16x16 sayline texture decodes into a valid PNG
        let name = "textures\\ui\\sayline heads\\raz.dds\0"
        let nameBytes = Array(name.utf8)
        var ppf = Data("TPAK".utf8)
        let slen = UInt16(nameBytes.count)
        ppf.append(UInt8(slen & 0xFF))
        ppf.append(UInt8((slen >> 8) & 0xFF))
        ppf.append(contentsOf: nameBytes)
        // 44-byte TPAK texture header: unk0(4), fmt=9(DXT1), f1=0, f2=0, w=16, h=16, mips=1, pad(16)
        func appendU32(_ v: UInt32) {
            ppf.append(UInt8(v & 0xFF))
            ppf.append(UInt8((v >> 8) & 0xFF))
            ppf.append(UInt8((v >> 16) & 0xFF))
            ppf.append(UInt8((v >> 24) & 0xFF))
        }
        appendU32(0)  // unk0
        appendU32(9)  // fmt = DXT1
        appendU32(0)  // f1
        appendU32(0)  // f2
        appendU32(16) // w
        appendU32(16) // h
        appendU32(1)  // mips
        ppf.append(Data(repeating: 0, count: 16)) // rest of 44-byte header
        // 4x4 DXT1 blocks * 8 bytes = 128 bytes
        ppf.append(Data(repeating: 0xFF, count: 128))
        ppf.append(Data("MPAK".utf8))

        let decoded = CharacterPortraitExtractor.extractHeadDDS(from: ppf, wantedBasenames: ["raz.dds"])
        let png = try XCTUnwrap(decoded["raz.dds"])
        XCTAssertTrue(png.starts(with: [0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A]))

        // Verify macOS .app bundle discovery (standard PCLevelPackFiles + arbitrary nested MacLevelPackFiles)
        let fm = FileManager.default
        let fakeApp = fm.temporaryDirectory.appendingPathComponent("FakePsy-\(UUID().uuidString).app", isDirectory: true)
        let packDir = fakeApp.appendingPathComponent("Contents/Resources/Data/MacLevelPackFiles", isDirectory: true)
        try fm.createDirectory(at: packDir, withIntermediateDirectories: true)
        try Data("TPAK".utf8).write(to: packDir.appendingPathComponent("common.ppf"))
        defer { try? fm.removeItem(at: fakeApp) }
        XCTAssertEqual(CharacterPortraitExtractor.findPackfilesDirectory(gameAppURL: fakeApp)?.standardizedFileURL, packDir.standardizedFileURL)
    }
}
