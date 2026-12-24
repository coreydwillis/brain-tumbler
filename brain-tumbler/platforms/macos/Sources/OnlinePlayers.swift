import Foundation

/// Counts the players in public multiplayer games, for the front page. core/online.py does the same
/// on Linux and says how. `count` waits for the network, so call it off the main thread.
enum OnlinePlayers {
    static let defaultServer = "2.31.227.157:27779"
    static let serverURL = URL(string: "https://raw.githubusercontent.com/coreydwillis/brain-tumbler/main/deploy/psynet.txt")!
    static let request = "PSYRELAY1|LIST3|psychonauts"
    static let attempts = 3
    static let attemptSeconds = 1.2

    /// The first host:port in the text. Lines that start with # are comments.
    static func parseServer(_ text: String) -> String? {
        text.split(whereSeparator: \.isNewline)
            .map { $0.trimmingCharacters(in: .whitespaces) }
            .first { line in
                guard matches(line, "[A-Za-z0-9.-]{1,253}:[0-9]{1,5}"),
                      let port = Int(line.split(separator: ":")[1]) else { return false }
                return (1...65535).contains(port)
            }
    }

    /// The server multiplayer uses by default. BRAIN_TUMBLER_DIRECTORY replaces it, as it does in the game.
    static func findServer() async -> String {
        if let chosen = parseServer(ProcessInfo.processInfo.environment["BRAIN_TUMBLER_DIRECTORY"] ?? "") { return chosen }
        let request = URLRequest(url: serverURL, timeoutInterval: 5)
        guard let (data, response) = try? await URLSession.shared.data(for: request),
              (response as? HTTPURLResponse)?.statusCode == 200, data.count <= 512,
              let text = String(data: data, encoding: .ascii) else { return defaultServer }
        return parseServer(text) ?? defaultServer
    }

    /// Players in all public rooms, or nil when the server didn't give a complete list
    static func count(server: String) -> Int? {
        for _ in 0..<attempts {
            if let total = ask(server) { return total }
        }
        return nil
    }

    private static func ask(_ server: String) -> Int? {
        let address = server.split(separator: ":").map(String.init)
        guard address.count == 2 else { return nil }
        var hints = addrinfo()
        hints.ai_family = AF_INET
        hints.ai_socktype = SOCK_DGRAM
        var found: UnsafeMutablePointer<addrinfo>?
        guard getaddrinfo(address[0], address[1], &hints, &found) == 0, let target = found else { return nil }
        defer { freeaddrinfo(target) }
        let udp = socket(AF_INET, SOCK_DGRAM, 0)
        guard udp >= 0 else { return nil }
        defer { close(udp) }
        guard connect(udp, target.pointee.ai_addr, target.pointee.ai_addrlen) == 0 else { return nil }
        func say(_ text: String) {
            let bytes = Array(text.utf8)
            _ = send(udp, bytes, bytes.count, 0)
        }

        var rooms: [String: Int] = [:]
        var expected: Int?
        var answered = false
        var buffer = [UInt8](repeating: 0, count: 1024)
        let deadline = Date().addingTimeInterval(attemptSeconds)
        say(request)
        while true {
            let left = deadline.timeIntervalSinceNow
            guard left > 0 else { return nil }
            // At least 1 microsecond, because 0 would wait forever
            var wait = timeval(tv_sec: Int(left), tv_usec: Int32(max(1, left.truncatingRemainder(dividingBy: 1) * 1_000_000)))
            setsockopt(udp, SOL_SOCKET, SO_RCVTIMEO, &wait, socklen_t(MemoryLayout<timeval>.size))
            let size = recv(udp, &buffer, buffer.count, 0)
            guard size >= 0 else { return nil }
            let parts = String(decoding: buffer[0..<size], as: UTF8.self).components(separatedBy: "|")
            guard parts[0] == "PSYRELAY1", parts.count >= 3 else { continue }
            if parts[1] == "LIST_CHALLENGE", !answered, matches(parts[2], "[0-9]{1,20}-[0-9]{1,20}") {
                say("\(request)|\(parts[2])")
                answered = true
            } else if parts[1] == "LOBBY", parts.count >= 13, matches(parts[5], "[0-9]{1,3}") {
                rooms[parts[2]] = Int(parts[5])
            } else if parts[1] == "LIST_END", matches(parts[2], "[0-9]{1,4}") {
                expected = Int(parts[2])
            }
            // The end marker can arrive before some of the rooms
            if let expected, rooms.count >= expected { return rooms.values.reduce(0, +) }
        }
    }

    private static func matches(_ text: String, _ pattern: String) -> Bool {
        text.range(of: "\\A(?:\(pattern))\\z", options: .regularExpression) != nil
    }

    /// How long to wait before asking again: less while nobody is online, so the first player shows up soon
    static func refreshSeconds(_ players: Int?) -> UInt64 { players == 0 ? 10 : 30 }

    static func label(_ players: Int) -> String {
        switch players {
        case 0: return "No players online"
        case 1: return "1 player online"
        default: return "\(players) players online"
        }
    }
}
