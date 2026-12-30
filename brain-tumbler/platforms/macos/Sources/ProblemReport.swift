#if canImport(CommonCrypto)
import CommonCrypto
#endif
import Foundation

/// A problem report without private details, for the player to attach to an issue. Nothing is sent.
///
/// problem-report.json lists what is left out. Linux (core/problem_report.py) and Windows (ProblemReport.cs) read
/// the same file and do the same steps. tests/test_problem_report.py runs all three on the same made-up logs, and
/// compiles this file without the rest of the app.
struct ProblemReport {
    private struct Removal {
        let find: NSRegularExpression
        let put: String
    }

    private static let intro = """
        Brain Tumbler problem report

        Names, chat, addresses, room codes, invites and passwords were taken out. Read it through before you post it.
        Brain Tumbler hasn't sent it to anyone.

        """
    private static let logLines = 1500
    private static let maxBytes: UInt64 = 2 * 1024 * 1024

    private let removals: [Removal]
    private let settings: [(String, [String: Any])]
    private let session: String
    private let sessionWithoutNames: String

    /// Fails when a rule can't be read, because a report without it could have private details in it
    init(rules: Data) throws {
        guard let json = try JSONSerialization.jsonObject(with: rules) as? [String: Any],
              let remove = json["remove"] as? [[String: Any]], !remove.isEmpty,
              let normal = json["settings"] as? [String: [String: Any]],
              let session = json["session"] as? String,
              let sessionWithoutNames = json["session_without_names"] as? String else {
            throw CocoaError(.fileReadCorruptFile)
        }
        removals = try remove.map { rule in
            guard let find = rule["find"] as? String, let put = rule["put"] as? String else { throw CocoaError(.fileReadCorruptFile) }
            return Removal(find: try NSRegularExpression(pattern: find, options: .caseInsensitive), put: put)
        }
        settings = ["enhanced_graphics", "controls", "gameplay", "fixes"].compactMap { part in normal[part].map { (part, $0) } }
        self.session = session
        self.sessionWithoutNames = sessionWithoutNames
    }

    private static func lines(_ text: String) -> [String] {
        text.replacingOccurrences(of: "\r", with: "").components(separatedBy: "\n")
    }

    private static func replace(_ regex: NSRegularExpression, in line: String, with put: (NSTextCheckingResult, NSString) -> String) -> String {
        let whole = line as NSString
        let matches = regex.matches(in: line, range: NSRange(location: 0, length: whole.length))
        guard !matches.isEmpty else { return line }
        var out = ""
        var end = 0
        for match in matches {
            out += whole.substring(with: NSRange(location: end, length: match.range.location - end)) + put(match, whole)
            end = match.range.location + match.range.length
        }
        return out + whole.substring(from: end)
    }

    func clean(_ text: String, home: String) -> String {
        let own = home.count > 3 ? try? NSRegularExpression(
            pattern: NSRegularExpression.escapedPattern(for: home) + "(?=[\\\\/\\s'\":;,)]|$)", options: .caseInsensitive) : nil
        return Self.lines(text).map { original in
            var line = original
            if let own { line = Self.replace(own, in: line) { _, _ in "(home)" } }
            for removal in removals {
                line = Self.replace(removal.find, in: line) { match, whole in whole.substring(with: match.range(at: 1)) + removal.put }
            }
            return line
        }.joined(separator: "\n")
    }

    /// The sessions of a multiplayer log that the game kept names out of
    func withoutNames(_ log: String) -> String {
        var kept: [String] = []
        var leftOut = 0
        var keep = false
        for line in Self.lines(log) {
            if line.hasPrefix(session) {
                keep = line.hasSuffix(sessionWithoutNames)
                if !keep { leftOut += 1 }
            }
            if keep { kept.append(line) }
        }
        if leftOut > 0 { kept.insert("(\(leftOut) from an older version left out, because names are in them)", at: 0) }
        return kept.joined(separator: "\n")
    }

    static func lastLines(_ text: String, _ count: Int = logLines) -> String {
        let all = lines(trimmed(text))
        guard all.count > count else { return all.joined(separator: "\n") }
        return "(\(all.count - count) earlier lines left out)\n" + all.suffix(count).joined(separator: "\n")
    }

    private static func trimmed(_ text: String) -> String {
        text.replacingOccurrences(of: "\r", with: "").trimmingCharacters(in: CharacterSet(charactersIn: "\n"))
    }

    /// A setting as text. Nil for anything that could be more than a choice from a list. `like` says whether it's on or
    /// off, because JSON's true and 1 look the same here.
    private static func shown(_ value: Any?, like normal: Any) -> String? {
        if let text = value as? String {
            return text.range(of: "\\A[a-z0-9_]{1,20}\\z", options: .regularExpression) != nil ? text : nil
        }
        guard let number = value as? NSNumber else { return nil }
        if isBool(normal) { return number.boolValue ? "on" : "off" }
        var text = String(format: "%.2f", number.doubleValue)
        while text.hasSuffix("0") { text.removeLast() }
        if text.hasSuffix(".") { text.removeLast() }
        return text
    }

    private static func isBool(_ value: Any) -> Bool {
        guard let number = value as? NSNumber else { return false }
        return String(cString: number.objCType) == "c"
    }

    func changedSettings(_ config: [String: Any]) -> String {
        var out: [String] = []
        for (part, normal) in settings {
            guard let saved = config[part] as? [String: Any] else { continue }
            for name in normal.keys.sorted() {
                if let value = Self.shown(saved[name], like: normal[name]!), value != Self.shown(normal[name]!, like: normal[name]!) {
                    out.append("\(part).\(name): \(value)")
                }
            }
        }
        return out.isEmpty ? "None" : out.joined(separator: "\n")
    }

    func compose(facts: [(String, String)], sections: [(String, String)], home: String) -> String {
        var text = Self.intro + "\n" + facts.map { "\($0.0): \($0.1)\n" }.joined()
        for (title, body) in sections {
            let body = Self.trimmed(body)
            text += "\n== \(title) ==\n\(body.isEmpty ? "Empty" : body)\n"
        }
        return clean(text, home: home)
    }

    /// Nil when there's no such file
    private static func endOf(_ url: URL) -> String? {
        guard let file = try? FileHandle(forReadingFrom: url) else { return nil }
        defer { try? file.close() }
        guard let size = try? file.seekToEnd() else { return nil }
        try? file.seek(toOffset: size > maxBytes ? size - maxBytes : 0)
        return String(decoding: (try? file.readToEnd()) ?? Data(), as: UTF8.self)
    }

    private static let pcCdUnpatchedExeSha256 = "4226fa1cb2011dcecea77cf6f37238743d64b67e47aa577fe4f1caf0833de39a"
    private static let pcCd104ExeSha256 = "8909288f52714bc5aac19ac5a190c64dcbd2b159cff4db8d83a5e20680cfd3a5"

    private static func sha256File(_ url: URL) -> String? {
        #if canImport(CommonCrypto)
        guard let data = try? Data(contentsOf: url) else { return nil }
        var digest = [UInt8](repeating: 0, count: Int(CC_SHA256_DIGEST_LENGTH))
        data.withUnsafeBytes { bytes in
            _ = CC_SHA256(bytes.baseAddress, CC_LONG(data.count), &digest)
        }
        return digest.map { String(format: "%02x", $0) }.joined()
        #else
        return nil
        #endif
    }

    static func store(_ gameDir: String) -> String {
        guard !gameDir.isEmpty, FileManager.default.fileExists(atPath: gameDir) else { return "Not found" }
        let path = gameDir.lowercased()
        if path.contains("steamapps") { return "Steam" }
        // GOG's app has its number in a file name, wherever the app is
        let resources = (try? FileManager.default.contentsOfDirectory(atPath: gameDir + "/Contents/Resources")) ?? []
        if path.contains("gog") || resources.contains(where: { $0.lowercased().hasPrefix("goggame-") }) {
            return "GOG"
        }
        let exe = URL(fileURLWithPath: gameDir).appendingPathComponent("Psychonauts.exe")
        if FileManager.default.fileExists(atPath: exe.path), let digest = sha256File(exe) {
            if digest == pcCdUnpatchedExeSha256 { return "PC CD (unpatched)" }
            if digest == pcCd104ExeSha256 { return "PC CD (1.04)" }
        }
        return "Unknown store"
    }

    /// `saves` is Recomp's folder, which has its own log
    func make(version: String, system: String, game: String, config: URL, saves: URL) -> String {
        let home = FileManager.default.homeDirectoryForCurrentUser
        let saved = (try? Data(contentsOf: config)).flatMap { try? JSONSerialization.jsonObject(with: $0) } as? [String: Any]
        var sections = [("Settings that aren't on their default", changedSettings(saved ?? [:]))]
        let data = home.appendingPathComponent("Library/Application Support/Psychonauts")
        if let display = Self.endOf(data.appendingPathComponent("DisplaySettings.ini")) {
            sections.append(("DisplaySettings.ini", Self.lastLines(display, 40)))
        }
        for (title, url) in [("brain-tumbler.log", home.appendingPathComponent("Library/Logs/brain-tumbler.log")),
                             ("brain-tumbler.log from Recomp", saves.appendingPathComponent("brain-tumbler.log"))] {
            if let log = Self.endOf(url) { sections.append((title, Self.lastLines(withoutNames(log)))) }
        }
        if let log = Self.endOf(data.appendingPathComponent("psygraphics.log")) {
            sections.append(("psygraphics.log", Self.lastLines(log)))
        }
        return compose(facts: [("Brain Tumbler", version), ("System", system), ("Game", game)], sections: sections, home: home.path)
    }
}
