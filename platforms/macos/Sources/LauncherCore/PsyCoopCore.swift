import Foundation
import Darwin

public struct CharacterOption: Identifiable, Hashable, Sendable {
    public let id: String
    public let displayName: String

    public init(id: String, displayName: String) {
        self.id = id
        self.displayName = displayName
    }
}

public struct GameModeOption: Identifiable, Hashable, Sendable {
    public let id: String
    public let displayName: String

    public init(id: String, displayName: String) {
        self.id = id
        self.displayName = displayName
    }
}

public struct LanLobby: Identifiable, Hashable, Sendable {
    public var id: String { "\(hostIP):\(gamePort)" }
    public let hostIP: String
    public let gamePort: UInt16
    public let playerCount: Int
    public let maxPlayers: Int
    public let gamemode: String
    public let hostLevel: String
    public let hostName: String
    public let lastSeen: Date

    public init(hostIP: String, gamePort: UInt16, playerCount: Int, maxPlayers: Int,
                gamemode: String, hostLevel: String, hostName: String, lastSeen: Date = Date()) {
        self.hostIP = hostIP
        self.gamePort = gamePort
        self.playerCount = playerCount
        self.maxPlayers = maxPlayers
        self.gamemode = gamemode
        self.hostLevel = hostLevel
        self.hostName = hostName
        self.lastSeen = lastSeen
    }
}

public struct StartLevelOption: Identifiable, Hashable, Sendable {
    public let id: String
    public let displayName: String

    public init(id: String, displayName: String) {
        self.id = id
        self.displayName = displayName
    }
}

public struct CoopLaunchConfig: Sendable {
    public var mode: String
    public var hostIP: String
    public var port: UInt16
    public var playerName: String
    public var character: String
    public var gamemode: String
    public var skipIntro: Bool
    public var keepCutscenes: Bool
    public var startLevel: String

    public init(mode: String = "host", hostIP: String = "127.0.0.1", port: UInt16 = 27777,
                playerName: String = "Raz", character: String = "raz", gamemode: String = "coop",
                skipIntro: Bool = true, keepCutscenes: Bool = false, startLevel: String = "CASA") {
        self.mode = mode
        self.hostIP = hostIP
        self.port = port
        self.playerName = playerName
        self.character = character
        self.gamemode = gamemode
        self.skipIntro = skipIntro
        self.keepCutscenes = keepCutscenes
        self.startLevel = startLevel
    }
}

public enum PsyCoopCatalog {
    public static let characters: [CharacterOption] = [
        .init(id: "raz", displayName: "Razputin Aquato"),
        .init(id: "lili", displayName: "Lili Zanotto"),
        .init(id: "dogen", displayName: "Dogen Boole"),
        .init(id: "sasha", displayName: "Sasha Nein"),
        .init(id: "milla", displayName: "Milla Vodello"),
        .init(id: "ford", displayName: "Ford Cruller"),
        .init(id: "oleander", displayName: "Coach Oleander"),
        .init(id: "boyd", displayName: "Boyd Cooper"),
    ]

    public static let gamemodes: [GameModeOption] = [
        .init(id: "coop", displayName: "Co-op Campaign (Open World)"),
        .init(id: "hide_and_seek", displayName: "Hide & Seek"),
        .init(id: "tag", displayName: "Tag"),
    ]

    public static let startLevels: [StartLevelOption] = [
        .init(id: "CASA", displayName: "Whispering Rock Campground (CASA)"),
        .init(id: "CAMA", displayName: "Main Lodge (CAMA)"),
        .init(id: "CAGP", displayName: "GPC & Wilderness (CAGP)"),
        .init(id: "MMI1", displayName: "The Milkman Conspiracy (MMI1)"),
        .init(id: "BVES", displayName: "Black Velvetopia (BVES)"),
        .init(id: "NIMP", displayName: "Sasha's Shooting Gallery (NIMP)"),
        .init(id: "MIFL", displayName: "Milla's Dance Party (MIFL)"),
    ]
}

public enum RoomCode {
    public static func encode(ip: String, port: UInt16) -> String? {
        guard port > 0, let octets = parseIPv4(ip) else { return nil }
        return String(format: "PSY-%02X%02X-%02X%02X-%04X", octets[0], octets[1], octets[2], octets[3], port)
    }

    public static func decode(_ input: String) -> (ip: String, port: UInt16)? {
        let trimmed = input.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return nil }

        let upper = trimmed.uppercased()
        if upper.hasPrefix("PSY-") {
            let hex = String(upper.dropFirst(4)).replacingOccurrences(of: "-", with: "").replacingOccurrences(of: " ", with: "")
            guard hex.count == 12 else { return nil }
            let chars = Array(hex)
            func hexByte(_ idx: Int) -> UInt8? {
                UInt8(String(chars[idx..<(idx + 2)]), radix: 16)
            }
            guard let a = hexByte(0), let b = hexByte(2), let c = hexByte(4), let d = hexByte(6),
                  let port = UInt16(String(chars[8..<12]), radix: 16), port > 0 else {
                return nil
            }
            return ("\(a).\(b).\(c).\(d)", port)
        }

        var ipPart = trimmed
        var port: UInt16 = 27777
        if let colon = trimmed.lastIndex(of: ":") {
            ipPart = String(trimmed[..<colon])
            let portStr = String(trimmed[trimmed.index(after: colon)...])
            guard let p = UInt16(portStr), p > 0 else { return nil }
            port = p
        }
        guard parseIPv4(ipPart) != nil else { return nil }
        return (ipPart, port)
    }

    private static func parseIPv4(_ ip: String) -> [UInt8]? {
        let parts = ip.split(separator: ".", omittingEmptySubsequences: false)
        guard parts.count == 4 else { return nil }
        var out: [UInt8] = []
        for p in parts {
            guard !p.isEmpty, p.allSatisfy(\.isNumber), let v = UInt8(p) else { return nil }
            out.append(v)
        }
        return out
    }
}

public enum NetworkUtils {
    public static func detectLanIP() -> String {
        let s = socket(AF_INET, SOCK_DGRAM, 0)
        guard s >= 0 else { return "127.0.0.1" }
        defer { close(s) }

        var dest = sockaddr_in()
        dest.sin_len = UInt8(MemoryLayout<sockaddr_in>.size)
        dest.sin_family = sa_family_t(AF_INET)
        dest.sin_port = UInt16(80).bigEndian
        inet_pton(AF_INET, "192.0.2.1", &dest.sin_addr)

        let connected = withUnsafePointer(to: &dest) {
            $0.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                connect(s, $0, socklen_t(MemoryLayout<sockaddr_in>.size))
            }
        }
        guard connected == 0 else { return "127.0.0.1" }

        var local = sockaddr_in()
        var len = socklen_t(MemoryLayout<sockaddr_in>.size)
        let ok = withUnsafeMutablePointer(to: &local) {
            $0.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                getsockname(s, $0, &len)
            }
        }
        guard ok == 0 else { return "127.0.0.1" }

        var buf = [CChar](repeating: 0, count: Int(INET_ADDRSTRLEN))
        var addr = local.sin_addr
        guard inet_ntop(AF_INET, &addr, &buf, socklen_t(INET_ADDRSTRLEN)) != nil else {
            return "127.0.0.1"
        }
        return String(cString: buf)
    }

    public static func parseBeacon(_ payload: String, senderIP: String, now: Date = Date()) -> LanLobby? {
        let parts = payload.trimmingCharacters(in: .whitespacesAndNewlines).components(separatedBy: "|")
        guard parts.count >= 7, parts[0] == "PSYCOOP1",
              let port = UInt16(parts[1]), port > 0,
              let count = Int(parts[2]),
              let maxP = Int(parts[3]) else {
            return nil
        }
        return LanLobby(
            hostIP: senderIP,
            gamePort: port,
            playerCount: count,
            maxPlayers: maxP,
            gamemode: parts[4],
            hostLevel: parts[5],
            hostName: parts[6],
            lastSeen: now
        )
    }
}

public final class LanLobbyScanner {
    private var sock: Int32 = -1
    private var lobbies: [String: LanLobby] = [:]

    public init() {}
    deinit { stop() }

    @discardableResult
    public func start(port: UInt16 = 27778) -> Bool {
        stop()
        let s = socket(AF_INET, SOCK_DGRAM, 0)
        guard s >= 0 else { return false }

        var reuse: Int32 = 1
        setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &reuse, socklen_t(MemoryLayout<Int32>.size))
        setsockopt(s, SOL_SOCKET, SO_REUSEPORT, &reuse, socklen_t(MemoryLayout<Int32>.size))
        let flags = fcntl(s, F_GETFL, 0)
        if flags >= 0 { _ = fcntl(s, F_SETFL, flags | O_NONBLOCK) }

        var addr = sockaddr_in()
        addr.sin_len = UInt8(MemoryLayout<sockaddr_in>.size)
        addr.sin_family = sa_family_t(AF_INET)
        addr.sin_addr.s_addr = INADDR_ANY.bigEndian
        addr.sin_port = port.bigEndian

        let bound = withUnsafePointer(to: &addr) {
            $0.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                bind(s, $0, socklen_t(MemoryLayout<sockaddr_in>.size))
            }
        }
        guard bound == 0 else {
            close(s)
            return false
        }
        sock = s
        return true
    }

    public func stop() {
        if sock >= 0 {
            close(sock)
            sock = -1
        }
    }

    public func poll(timeoutSeconds: TimeInterval = 6.0) -> [LanLobby] {
        let now = Date()
        if sock >= 0 {
            var buf = [UInt8](repeating: 0, count: 512)
            while true {
                var src = sockaddr_in()
                var srcLen = socklen_t(MemoryLayout<sockaddr_in>.size)
                let n = withUnsafeMutablePointer(to: &src) {
                    $0.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                        recvfrom(sock, &buf, buf.count, 0, $0, &srcLen)
                    }
                }
                if n <= 0 { break }
                var ipBuf = [CChar](repeating: 0, count: Int(INET_ADDRSTRLEN))
                var sinAddr = src.sin_addr
                inet_ntop(AF_INET, &sinAddr, &ipBuf, socklen_t(INET_ADDRSTRLEN))
                let senderIP = String(cString: ipBuf)
                if let text = String(bytes: buf[0..<n], encoding: .utf8),
                   let lobby = NetworkUtils.parseBeacon(text, senderIP: senderIP, now: now) {
                    lobbies[lobby.id] = lobby
                }
            }
        }
        lobbies = lobbies.filter { now.timeIntervalSince($0.value.lastSeen) <= timeoutSeconds }
        return lobbies.values.sorted { ($0.hostName.lowercased(), $0.hostIP) < ($1.hostName.lowercased(), $1.hostIP) }
    }
}

public enum GameLauncher {
    public static func defaultAppURL() -> URL {
        URL(fileURLWithPath: "/Applications/Psychonauts.app")
    }

    public static func bundledDylibURL() -> URL? {
        if let res = Bundle.main.resourceURL {
            let candidate = res.appendingPathComponent("libpsycoopdx.dylib")
            if FileManager.default.fileExists(atPath: candidate.path) {
                return candidate
            }
        }
        return nil
    }

    public static func launch(appURL: URL, config: CoopLaunchConfig) throws {
        let binaryURL = appURL.appendingPathComponent("Contents/MacOS/Psychonauts")
        guard FileManager.default.isExecutableFile(atPath: binaryURL.path) else {
            throw NSError(
                domain: "psycoopdx",
                code: 1,
                userInfo: [NSLocalizedDescriptionKey: "Could not find Psychonauts binary at \(binaryURL.path). Install your GOG macOS Psychonauts.app first."]
            )
        }

        let proc = Process()
        proc.executableURL = binaryURL
        proc.currentDirectoryURL = binaryURL.deletingLastPathComponent()

        var env = ProcessInfo.processInfo.environment
        env["PSYCOOP_MODE"] = config.mode
        env["PSYCOOP_HOST"] = config.hostIP
        env["PSYCOOP_PORT"] = String(config.port)
        env["PSYCOOP_NAME"] = config.playerName
        env["PSYCOOP_CHAR"] = config.character
        env["PSYCOOP_GAMEMODE"] = config.gamemode
        env["PSYCOOP_SKIP_INTRO"] = config.skipIntro ? "1" : "0"
        env["PSYCOOP_KEEP_CUTSCENES"] = config.keepCutscenes ? "1" : "0"
        env["PSYCOOP_START_LEVEL"] = config.startLevel
        if let dylib = bundledDylibURL() {
            env["DYLD_INSERT_LIBRARIES"] = dylib.path
        }
        proc.environment = env
        try proc.run()
    }
}
