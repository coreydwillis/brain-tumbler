import Foundation
import Darwin

/// Gives an invite to the game when it's already running, instead of starting a second copy. The
/// game takes the file and deletes it (src/core/menu_settings.h).
public enum JoinRequest {
    /// True once the game took the invite
    public static func give(_ invite: String, folder: URL, timeout: Double = 20) -> Bool {
        let file = folder.appendingPathComponent("join-request.txt")
        do {
            try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
            try (invite.trimmingCharacters(in: .whitespacesAndNewlines) + "\n").write(to: file, atomically: true, encoding: .utf8)
        } catch {
            return false
        }
        // A level that's loading takes it once it's done
        let deadline = Date().addingTimeInterval(timeout)
        while Date() < deadline {
            if !FileManager.default.fileExists(atPath: file.path) { return true }
            Thread.sleep(forTimeInterval: 0.1)
        }
        try? FileManager.default.removeItem(at: file)
        return false
    }
}

// Discord "Join" and "Invite to Join", like sm64coopdx. The game tells Discord which room it is in;
// when a friend presses Join, Discord starts this launcher (through the command registered below)
// and hands over the room's invite on its local socket. The invite goes through the normal invite
// parser, so a Discord join can do nothing a pasted braintumbler:// link couldn't.
// No Discord SDK is shipped; this is Discord's documented local RPC socket.
public enum DiscordJoin {
    // The Discord application that shows as "Playing Brain Tumbler". Public, not a secret. Empty keeps
    // Discord joins off. Keep in step with src/net/discord_presence.h and the other launchers.
    public static let appId = "1584431679290875946"

    static let opHandshake: UInt32 = 0, opFrame: UInt32 = 1, opClose: UInt32 = 2, opPing: UInt32 = 3, opPong: UInt32 = 4
    static let maxFrameBytes = 64 * 1024

    public static func isValidAppId(_ id: String) -> Bool {
        (17...20).contains(id.count) && id.unicodeScalars.allSatisfy { $0.value >= 48 && $0.value <= 57 }
    }

    public static func isDiscordLaunchArg(_ arg: String) -> Bool {
        let a = arg.trimmingCharacters(in: .whitespaces).lowercased()
        return a == "--discord-join" || (a.hasPrefix("discord-") && a.contains("://"))
    }

    public static func encodeFrame(_ op: UInt32, _ json: String) -> Data {
        let body = Data(json.utf8)
        var data = Data()
        var o = op.littleEndian, n = UInt32(body.count).littleEndian
        withUnsafeBytes(of: &o) { data.append(contentsOf: $0) }
        withUnsafeBytes(of: &n) { data.append(contentsOf: $0) }
        data.append(body)
        return data
    }

    /// Pops whole frames off buf; nil means a frame that can't be real (drop the connection).
    public static func decodeFrames(_ buf: inout Data) -> [(UInt32, String)]? {
        var out: [(UInt32, String)] = []
        while buf.count >= 8 {
            let bytes = [UInt8](buf.prefix(8))
            let op = UInt32(bytes[0]) | UInt32(bytes[1]) << 8 | UInt32(bytes[2]) << 16 | UInt32(bytes[3]) << 24
            let n = Int(UInt32(bytes[4]) | UInt32(bytes[5]) << 8 | UInt32(bytes[6]) << 16 | UInt32(bytes[7]) << 24)
            if n > maxFrameBytes || op > opPong { return nil }
            if buf.count < 8 + n { break }
            let body = buf.subdata(in: buf.startIndex + 8 ..< buf.startIndex + 8 + n)
            out.append((op, String(decoding: body, as: UTF8.self)))
            buf.removeFirst(8 + n)
        }
        return out
    }

    /// The invite from an ACTIVITY_JOIN event, only if it is a valid PsyNet invite.
    public static func inviteFromEvent(_ json: String) -> String? {
        guard let data = json.data(using: .utf8),
              let obj = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
              obj["cmd"] as? String == "DISPATCH", obj["evt"] as? String == "ACTIVITY_JOIN",
              let d = obj["data"] as? [String: Any], let secret = d["secret"] as? String,
              NetworkUtils.parseOnlineInvite(secret) != nil
        else { return nil }
        return secret.trimmingCharacters(in: .whitespacesAndNewlines)
    }

    public static func ipcCandidatePaths(env: [String: String] = ProcessInfo.processInfo.environment) -> [String] {
        var bases: [String] = []
        for key in ["XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP"] {
            if var v = env[key], !v.isEmpty {
                while v.count > 1 && v.hasSuffix("/") { v.removeLast() }
                if !bases.contains(v) { bases.append(v) }
            }
        }
        if !bases.contains("/tmp") { bases.append("/tmp") }
        var out: [String] = []
        for b in bases { for i in 0..<10 { out.append("\(b)/discord-ipc-\(i)") } }
        return out
    }

    /// Tells the Discord desktop app how to start multiplayer when a friend presses Join.
    @discardableResult
    public static func registerLaunchHandler(executable: String? = Bundle.main.executablePath,
                                             home: URL = FileManager.default.homeDirectoryForCurrentUser) -> URL? {
        guard isValidAppId(appId), let exe = executable else { return nil }
        let dir = home.appendingPathComponent("Library/Application Support/discord/games", isDirectory: true)
        let file = dir.appendingPathComponent("\(appId).json")
        let quoted = "\"" + exe.replacingOccurrences(of: "\\", with: "\\\\").replacingOccurrences(of: "\"", with: "\\\"") + "\" --discord-join"
        guard let json = try? JSONSerialization.data(withJSONObject: ["command": quoted]) else { return nil }
        do {
            try FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
            if (try? Data(contentsOf: file)) != json { try json.write(to: file, options: .atomic) }
            return file
        } catch {
            return nil
        }
    }

    public final class Listener {
        private let appId: String
        private let onInvite: (String) -> Void
        private let lock = NSLock()
        private var stopped = false
        private var fd: Int32 = -1

        public init(appId: String = DiscordJoin.appId, onInvite: @escaping (String) -> Void) {
            self.appId = appId
            self.onInvite = onInvite
        }

        public func start() {
            let t = Thread { [weak self] in self?.run() }
            t.name = "discord-join"
            t.start()
        }

        public func stop() {
            lock.lock()
            stopped = true
            let f = fd
            fd = -1
            lock.unlock()
            if f >= 0 { Darwin.shutdown(f, SHUT_RDWR); close(f) }
        }

        private var isStopped: Bool { lock.lock(); defer { lock.unlock() }; return stopped }

        private func run() {
            while !isStopped {
                session()
                lock.lock()
                if fd >= 0 { close(fd); fd = -1 }
                lock.unlock()
                for _ in 0..<35 where !isStopped { Thread.sleep(forTimeInterval: 1) }
            }
        }

        private func connect() -> Int32 {
            for path in DiscordJoin.ipcCandidatePaths() where FileManager.default.fileExists(atPath: path) {
                let s = socket(AF_UNIX, SOCK_STREAM, 0)
                if s < 0 { continue }
                var one: Int32 = 1
                setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, socklen_t(MemoryLayout<Int32>.size))
                var addr = sockaddr_un()
                addr.sun_family = sa_family_t(AF_UNIX)
                let bytes = Array(path.utf8)
                guard bytes.count < MemoryLayout.size(ofValue: addr.sun_path) else { close(s); continue }
                withUnsafeMutableBytes(of: &addr.sun_path) { raw in
                    raw.copyBytes(from: bytes)
                    raw[bytes.count] = 0
                }
                let ok = withUnsafePointer(to: &addr) {
                    $0.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                        Darwin.connect(s, $0, socklen_t(MemoryLayout<sockaddr_un>.size)) == 0
                    }
                }
                if ok { return s }
                close(s)
            }
            return -1
        }

        private func send(_ s: Int32, _ data: Data) -> Bool {
            data.withUnsafeBytes { raw -> Bool in
                var off = 0
                while off < raw.count {
                    let n = Darwin.send(s, raw.baseAddress!.advanced(by: off), raw.count - off, 0)
                    if n <= 0 { return false }
                    off += n
                }
                return true
            }
        }

        private func session() {
            let s = connect()
            if s < 0 { return }
            lock.lock()
            if stopped { lock.unlock(); close(s); return }
            fd = s
            lock.unlock()
            guard send(s, DiscordJoin.encodeFrame(DiscordJoin.opHandshake, "{\"v\":1,\"client_id\":\"\(appId)\"}")) else { return }
            var buf = Data()
            var subscribed = false
            let capacity = 4096
            var chunk = [UInt8](repeating: 0, count: capacity)
            while !isStopped {
                let n = recv(s, &chunk, capacity, 0)
                if n <= 0 { return }
                buf.append(contentsOf: chunk[0..<n])
                guard let frames = DiscordJoin.decodeFrames(&buf) else { return }
                for (op, json) in frames {
                    switch op {
                    case DiscordJoin.opPing:
                        _ = send(s, DiscordJoin.encodeFrame(DiscordJoin.opPong, json))
                    case DiscordJoin.opClose:
                        return
                    case DiscordJoin.opFrame:
                        if !subscribed && json.contains("\"READY\"") {
                            subscribed = true
                            _ = send(s, DiscordJoin.encodeFrame(DiscordJoin.opFrame,
                                "{\"cmd\":\"SUBSCRIBE\",\"evt\":\"ACTIVITY_JOIN\",\"nonce\":\"1\"}"))
                        } else if let invite = DiscordJoin.inviteFromEvent(json) {
                            onInvite(invite)
                        }
                    default:
                        break
                    }
                }
            }
        }
    }

    /// Starts listening for Discord joins; nil when no Discord application is set up.
    public static func start(onInvite: @escaping (String) -> Void) -> Listener? {
        guard isValidAppId(appId) else { return nil }
        let l = Listener(onInvite: onInvite)
        l.start()
        return l
    }
}
