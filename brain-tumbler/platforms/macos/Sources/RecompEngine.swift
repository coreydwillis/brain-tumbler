import CryptoKit
import Darwin
import Foundation

/// The version of the game to play: the player's Psychonauts.app, which was made for
/// Intel Macs, or Recomp, built on this Mac from the player's own Windows copy.
enum RecompEngineKind: String, CaseIterable, Equatable, Hashable {
    case original
    case recomp

    /// Used until the player picks one
    static func recommended(appleSilicon: Bool) -> RecompEngineKind { appleSilicon ? .recomp : .original }

    var title: String { self == .recomp ? "Recomp" : "Original Mac Version" }
}

enum RecompSourceKind: Equatable {
    case none
    case installedFolder(URL)
    case gogOfflineInstaller(URL)
    case gogMissingParts(URL)
}

/// What the Recomp build needs next, before any build that's running or has failed
enum RecompStep: Equatable {
    case ready
    case updateAvailable
    case readyToBuild
    case needsTools
    /// Nothing chosen and nothing found
    case needsCopy
    /// The chosen file or folder is gone, or has no Psychonauts in it
    case notFound
    case wrongVersion
    /// GOG's installer without its .bin files
    case missingParts(String)

    var title: String {
        switch self {
        case .ready, .updateAvailable: return "Ready to play"
        case .readyToBuild: return "Ready to build Recomp"
        case .needsTools: return "Recomp needs Apple's developer tools"
        case .needsCopy: return "Recomp needs the Windows version of Psychonauts"
        case .notFound: return "Psychonauts wasn't found there"
        case .wrongVersion: return "Recomp can't use this version of Psychonauts"
        case .missingParts: return "The GOG installer isn't complete"
        }
    }

    var detail: String {
        switch self {
        case .ready: return "Recomp is built and up to date."
        case .updateAvailable: return "A newer Recomp is available. Rebuild to get it, or keep playing this one."
        case .readyToBuild: return "This takes a few minutes, and only has to be done once per version."
        case .needsTools: return "They're free. Choose Install Tools, then come back here when they're installed."
        case .needsCopy: return "Save GOG's Windows installer to Downloads, or choose a Windows game folder."
        case .notFound: return "Choose GOG's Windows installer, or the folder with Psychonauts.exe."
        case .wrongVersion: return "It needs the Psychonauts.exe that Steam and GOG sell now."
        case .missingParts(let name): return "Put both .bin files in the same folder as \(name)."
        }
    }
}

/// What a Recomp build has and what it still needs
struct RecompReadiness: Equatable {
    /// Whether the player chose a Windows copy, or one was found
    let hasChosenSource: Bool
    let sourceKind: RecompSourceKind
    let hasSupportedWindowsExe: Bool
    let hasCachedBinary: Bool
    let hasUnpackedGame: Bool
    let missingSystemTools: [String]
    /// The finished build can load multiplayer. Older ones can't.
    let supportsLibrary: Bool
    /// Built from another revision than `RecompBuilder.pinnedDecompCommit`
    let buildOutdated: Bool

    /// Before the first check
    static let unknown = RecompReadiness(
        hasChosenSource: false, sourceKind: .none, hasSupportedWindowsExe: false, hasCachedBinary: false,
        hasUnpackedGame: false, missingSystemTools: [], supportsLibrary: false, buildOutdated: false)

    private var hasUsableSource: Bool {
        switch sourceKind {
        case .installedFolder: return hasSupportedWindowsExe
        case .gogOfflineInstaller: return true
        case .none, .gogMissingParts: return false
        }
    }

    /// The folder with the Windows game's files, once it's there
    var gameFolder: URL? {
        switch sourceKind {
        case .installedFolder(let folder): return hasSupportedWindowsExe ? folder : nil
        case .gogOfflineInstaller: return hasUnpackedGame ? RecompBuilder.extractedGameDataURL() : nil
        case .none, .gogMissingParts: return nil
        }
    }

    var canBuild: Bool { missingSystemTools.isEmpty && hasUsableSource }

    var canLaunch: Bool {
        guard hasCachedBinary else { return false }
        if case .gogOfflineInstaller = sourceKind { return hasUnpackedGame }
        return hasUsableSource
    }

    /// Whether there's no build yet, or an older one
    var wantsBuild: Bool { canBuild && (!canLaunch || buildOutdated) }

    var step: RecompStep {
        if canLaunch { return buildOutdated ? .updateAvailable : .ready }
        switch sourceKind {
        case .none: return hasChosenSource ? .notFound : .needsCopy
        case .gogMissingParts(let installer): return .missingParts(installer.lastPathComponent)
        case .installedFolder where !hasSupportedWindowsExe: return .wrongVersion
        case .installedFolder, .gogOfflineInstaller: return missingSystemTools.isEmpty ? .readyToBuild : .needsTools
        }
    }
}

struct RecompBuildProgress: Equatable, Sendable {
    var fraction: Double
    var stage: String

    var percent: Int { Int((fraction * 100).rounded()) }

    static let idle = RecompBuildProgress(fraction: 0.0, stage: "")
    static let starting = RecompBuildProgress(fraction: 0.02, stage: "Starting…")

    /// Advances build progress from a single log line emitted by RecompBuilder / build_recomp.sh / CMake.
    static func advance(from line: String, current: RecompBuildProgress) -> RecompBuildProgress {
        let trimmed = line.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return current }

        var next = current
        if trimmed.contains("Downloading portable CMake") {
            next = RecompBuildProgress(fraction: max(current.fraction, 0.05), stage: "Downloading build tools…")
        } else if trimmed.contains("Preparing psychonauts-decomp") || trimmed.contains("Fetching pinned psychonauts-decomp") {
            next = RecompBuildProgress(fraction: max(current.fraction, 0.10), stage: "Downloading the Recomp source…")
        } else if trimmed.contains("Extracting GOG offline installer") {
            next = RecompBuildProgress(fraction: max(current.fraction, 0.14), stage: "Unpacking the GOG installer…")
        } else if trimmed.contains("Using previously extracted GOG game data") {
            next = RecompBuildProgress(fraction: max(current.fraction, 0.35), stage: "Checking the unpacked game…")
        } else if trimmed.hasSuffix("... OK.") || trimmed.hasPrefix("- \"") {
            if current.fraction >= 0.14 && current.fraction < 0.35 {
                next = RecompBuildProgress(
                    fraction: min(0.35, current.fraction + 0.0008),
                    stage: "Unpacking the GOG installer…"
                )
            }
        } else if trimmed.contains("Creating local Python virtual environment") || trimmed.contains("Installing translator dependencies") {
            next = RecompBuildProgress(fraction: max(current.fraction, 0.38), stage: "Setting up the translator…")
        } else if trimmed.hasPrefix("Translating ") {
            next = RecompBuildProgress(fraction: max(current.fraction, 0.42), stage: "Translating the game…")
        } else if trimmed.hasPrefix("Translated "), trimmed.hasSuffix("%"),
                  let pct = Int(trimmed.dropFirst("Translated ".count).dropLast()), (0...100).contains(pct) {
            next = RecompBuildProgress(
                fraction: max(current.fraction, 0.42 + 0.08 * (Double(pct) / 100.0)),
                stage: "Translating the game…"
            )
        } else if trimmed.contains("Configuring and building native binary") {
            next = RecompBuildProgress(fraction: max(current.fraction, 0.50), stage: "Preparing to compile…")
        } else if trimmed.contains("Built native recomp binary") {
            next = RecompBuildProgress(fraction: max(current.fraction, 0.96), stage: "Finishing…")
        } else if trimmed.hasPrefix("["), let pctEnd = trimmed.range(of: "%]") {
            let numStr = trimmed[trimmed.index(after: trimmed.startIndex)..<pctEnd.lowerBound]
                .trimmingCharacters(in: .whitespaces)
            if let pct = Int(numStr), (0...100).contains(pct) {
                let mapped = 0.50 + 0.45 * (Double(pct) / 100.0)
                next = RecompBuildProgress(
                    fraction: max(current.fraction, mapped),
                    stage: "Compiling…"
                )
            }
        }
        return next
    }
}

/// Lets the window cancel a running build, with every program it started.
final class RecompBuildJob: @unchecked Sendable {
    private let lock = NSLock()
    private var pid: pid_t = 0
    private var cancelled = false

    var isCancelled: Bool {
        lock.lock()
        defer { lock.unlock() }
        return cancelled
    }

    func started(_ pid: pid_t) {
        lock.lock()
        self.pid = pid
        let stopNow = cancelled
        lock.unlock()
        if stopNow { Self.stopTree(pid) }
    }

    func finished() {
        lock.lock()
        pid = 0
        lock.unlock()
    }

    /// `wait` stops the programs before it returns, for when the launcher is closing
    func cancel(wait: Bool = false) {
        lock.lock()
        cancelled = true
        let root = pid
        lock.unlock()
        guard root > 0 else { return }
        if wait {
            Self.stopTree(root)
        } else {
            DispatchQueue.global(qos: .userInitiated).async { Self.stopTree(root) }
        }
    }

    /// Pauses each program before looking for what it started, so nothing new starts meanwhile.
    /// Then ends them all with SIGTERM, which lets git remove its lock files.
    private static func stopTree(_ root: pid_t) {
        let tree = pauseTree(root)
        for pid in tree { kill(pid, SIGTERM) }
        for pid in tree { kill(pid, SIGCONT) }
    }

    private static func pauseTree(_ pid: pid_t) -> [pid_t] {
        kill(pid, SIGSTOP)
        return [pid] + children(of: pid).flatMap { pauseTree($0) }
    }

    private static func children(of pid: pid_t) -> [pid_t] {
        let process = Process()
        process.executableURL = URL(fileURLWithPath: "/usr/bin/pgrep")
        process.arguments = ["-P", String(pid)]
        let pipe = Pipe()
        process.standardOutput = pipe
        process.standardError = FileHandle.nullDevice
        guard (try? process.run()) != nil else { return [] }
        let output = String(decoding: pipe.fileHandleForReading.readDataToEndOfFile(), as: UTF8.self)
        process.waitUntilExit()
        return output.split(whereSeparator: \.isNewline).compactMap { pid_t($0) }
    }
}

/// Manages auto-detection, local verification, automatic tool provisioning (bundled innoextract +
/// portable universal CMake), GOG offline installer unpacking, building, and launching of Recomp,
/// for the processor this Mac has.
enum RecompBuilder {
    /// Pinned Steam/GOG Windows Psychonauts.exe SHA-256 (byte-identical across both stores).
    static let expectedWindowsExeSHA256 =
        "cec69da17e9a5a385f88b8667f9370bf25198a12604a4c251459f68ca077a7e3"

    /// Pinned reviewed commit of coreydwillis/psychonauts-decomp.
    static let pinnedDecompCommit = "2ed1a474285b53460d7357539558d1f66a796e23"

    /// Core Apple Command Line Tools (auto-provisioned tools like cmake/innoextract are handled automatically).
    static let systemTools = ["git", "python3", "clang", "clang++"]

    static let engineDefaultsKey = "braintumbler.engineKind"
    static let windowsDirDefaultsKey = "braintumbler.windowsGameDir"
    /// The revision whose build was cancelled or failed. It isn't started again without being asked.
    static let skippedBuildDefaultsKey = "braintumbler.recompSkippedBuild"

    /// Set while a build runs, so a second window doesn't start another. Main thread only.
    static var isRunning = false
    static var isQuitting = false

    static func defaultAppSupport() -> URL {
        FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first
            ?? FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent("Library/Application Support")
    }

    /// Uses ~/Library/Caches (no spaces in path) for rebuildable build workspaces and downloaded
    /// portable tools so CMake/venv scripts never trip on the space in "Application Support".
    static func defaultCaches() -> URL {
        FileManager.default.urls(for: .cachesDirectory, in: .userDomainMask).first
            ?? FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent("Library/Caches")
    }

    static func toolsRootURL(caches: URL = defaultCaches()) -> URL {
        caches.appendingPathComponent("BrainTumbler/tools", isDirectory: true)
    }

    static func bundledToolsDir() -> URL? {
        guard let res = Bundle.main.resourceURL else { return nil }
        let dir = res.appendingPathComponent("tools/\(hostArch)", isDirectory: true)
        return FileManager.default.fileExists(atPath: dir.path) ? dir : nil
    }

    static func decompRepoURL(caches: URL = defaultCaches()) -> URL {
        caches.appendingPathComponent("BrainTumbler/decomp", isDirectory: true)
    }

    static func cachedBinaryURL(appSupport: URL = defaultAppSupport()) -> URL {
        appSupport.appendingPathComponent("BrainTumbler/recomp/psychonauts")
    }

    /// Holds the psychonauts-decomp revision the cached binary was built from.
    static func buildCommitURL(appSupport: URL = defaultAppSupport()) -> URL {
        cachedBinaryURL(appSupport: appSupport).appendingPathExtension("commit")
    }

    static func builtCommit(appSupport: URL = defaultAppSupport()) -> String? {
        try? String(contentsOf: buildCommitURL(appSupport: appSupport), encoding: .utf8)
            .trimmingCharacters(in: .whitespacesAndNewlines)
    }

    static func hasBuildCache(caches: URL = defaultCaches()) -> Bool {
        [decompRepoURL(caches: caches), toolsRootURL(caches: caches)]
            .contains { FileManager.default.fileExists(atPath: $0.path) }
    }

    /// Deletes the downloaded source, tools and compiled files. The finished build, game files and
    /// saves stay.
    static func clearBuildCache(caches: URL = defaultCaches(), appSupport: URL = defaultAppSupport()) throws {
        // A build that stopped partway leaves its output beside the finished one
        let unfinished = cachedBinaryURL(appSupport: appSupport).appendingPathExtension("new")
        for item in [decompRepoURL(caches: caches), toolsRootURL(caches: caches), unfinished]
        where FileManager.default.fileExists(atPath: item.path) {
            try FileManager.default.removeItem(at: item)
        }
    }

    /// Whether a build has unpacked GOG's installer completely
    static func hasUnpackedGame(appSupport: URL = defaultAppSupport()) -> Bool {
        let folder = extractedGameDataURL(appSupport: appSupport)
        return FileManager.default.fileExists(atPath: folder.appendingPathComponent(".extract-complete").path)
            && (windowsExe(in: folder).map(isSupportedWindowsExe) ?? false)
    }

    /// The copy to build from and play. If the chosen one is gone, that's the game a build unpacked
    /// earlier, so GOG's installer can be deleted from Downloads.
    static func usableSource(_ chosen: URL?, appSupport: URL = defaultAppSupport()) -> URL? {
        switch detectSource(at: chosen) {
        case .installedFolder, .gogOfflineInstaller: return chosen
        case .none, .gogMissingParts:
            return hasUnpackedGame(appSupport: appSupport) ? extractedGameDataURL(appSupport: appSupport) : chosen
        }
    }

    private static func isWorkingSource(_ source: URL) -> Bool {
        switch detectSource(at: source) {
        case .installedFolder(let folder): return windowsExe(in: folder).map(isSupportedWindowsExe) ?? false
        case .gogOfflineInstaller: return true
        case .none, .gogMissingParts: return false
        }
    }

    static func hasEarlierWork(caches: URL = defaultCaches(), appSupport: URL = defaultAppSupport()) -> Bool {
        hasBuildCache(caches: caches) || [
            cachedBinaryURL(appSupport: appSupport), buildCommitURL(appSupport: appSupport),
            extractedGameDataURL(appSupport: appSupport),
        ].contains { FileManager.default.fileExists(atPath: $0.path) }
    }

    /// Deletes everything earlier builds made: the build cache, the finished build and the unpacked
    /// GOG files. Saves stay. The unpacked files stay too unless `source` is a working copy of the
    /// game somewhere else, because they could be the only copy.
    static func deleteEarlierWork(
        source: URL?, caches: URL = defaultCaches(), appSupport: URL = defaultAppSupport()
    ) throws {
        try clearBuildCache(caches: caches, appSupport: appSupport)
        var items = [cachedBinaryURL(appSupport: appSupport), buildCommitURL(appSupport: appSupport)]
        let gameData = extractedGameDataURL(appSupport: appSupport)
        if let source, isWorkingSource(source),
           !(source.resolvingSymlinksInPath().path + "/").hasPrefix(gameData.resolvingSymlinksInPath().path + "/") {
            items.append(gameData)
        }
        for item in items where FileManager.default.fileExists(atPath: item.path) {
            try FileManager.default.removeItem(at: item)
        }
    }

    static func extractedGameDataURL(appSupport: URL = defaultAppSupport()) -> URL {
        appSupport.appendingPathComponent("BrainTumbler/game-data", isDirectory: true)
    }

    static func saveDirURL(appSupport: URL = defaultAppSupport()) -> URL {
        appSupport.appendingPathComponent("BrainTumbler/saves", isDirectory: true)
    }

    /// Looks for a Windows copy of Psychonauts, or GOG's installer for it, where players usually have one.
    /// If there's only an installer without its .bin files, it returns that.
    static func autoDetectWindowsSource(home: URL = FileManager.default.homeDirectoryForCurrentUser) -> URL? {
        var folders: [URL] = []
        for name in ["Downloads", "Desktop", "Documents"] {
            let folder = home.appendingPathComponent(name, isDirectory: true)
            let inside = (try? FileManager.default.contentsOfDirectory(atPath: folder.path)) ?? []
            folders.append(folder)
            folders += inside.sorted().filter { $0.lowercased().contains("psychonauts") }
                .map { folder.appendingPathComponent($0, isDirectory: true) }
        }
        folders += ["Games/Psychonauts", "GOG Games/Psychonauts", "Games/Heroic/Psychonauts",
                    "Library/Application Support/Steam/steamapps/common/Psychonauts"]
            .map { home.appendingPathComponent($0, isDirectory: true) }

        var incomplete: URL?
        for folder in folders {
            switch detectSource(at: folder) {
            case .gogOfflineInstaller(let installer): return installer
            case .gogMissingParts(let installer): incomplete = incomplete ?? installer
            case .installedFolder(let game):
                if let exe = windowsExe(in: game), isSupportedWindowsExe(exe) { return game }
            case .none: continue
            }
        }
        return incomplete
    }

    static func defaultToolSearchPaths() -> [String] {
        var dirs: [String] = []
        if let bundled = bundledToolsDir() {
            dirs.append(bundled.path)
        }
        let managedCmakeBin = toolsRootURL().appendingPathComponent("cmake/CMake.app/Contents/bin").path
        dirs.append(managedCmakeBin)
        let envPaths = (ProcessInfo.processInfo.environment["PATH"] ?? "")
            .split(separator: ":").map(String.init)
        let extras = ["/opt/homebrew/bin", "/usr/local/bin", "/usr/bin", "/bin"]
        var seen = Set<String>()
        var result: [String] = []
        for dir in dirs + envPaths + extras where !dir.isEmpty && seen.insert(dir).inserted {
            result.append(dir)
        }
        return result
    }

    static func hasXcodeCommandLineTools() -> Bool {
        let proc = Process()
        proc.executableURL = URL(fileURLWithPath: "/usr/bin/xcode-select")
        proc.arguments = ["-p"]
        proc.standardOutput = FileHandle.nullDevice
        proc.standardError = FileHandle.nullDevice
        do {
            try proc.run()
            proc.waitUntilExit()
            return proc.terminationStatus == 0
        } catch {
            return false
        }
    }

    static func hasTool(_ tool: String, searchPaths: [String] = defaultToolSearchPaths()) -> Bool {
        let fm = FileManager.default
        let cltTools: Set<String> = ["git", "python3", "clang", "clang++"]
        for dir in searchPaths {
            let path = URL(fileURLWithPath: dir).appendingPathComponent(tool).path
            if fm.isExecutableFile(atPath: path) {
                // /usr/bin shims for git/python3/clang exist even when Xcode CLT is not installed
                if dir == "/usr/bin" && cltTools.contains(tool) {
                    if hasXcodeCommandLineTools() { return true }
                    continue
                }
                return true
            }
        }
        return false
    }

    static func windowsExe(in url: URL) -> URL? {
        let fm = FileManager.default
        var isDir: ObjCBool = false
        guard fm.fileExists(atPath: url.path, isDirectory: &isDir) else { return nil }
        if !isDir.boolValue {
            return url.lastPathComponent.lowercased() == "psychonauts.exe" ? url : nil
        }
        guard let entries = try? fm.contentsOfDirectory(atPath: url.path) else { return nil }
        if let match = entries.first(where: { $0.lowercased() == "psychonauts.exe" }) {
            let candidate = url.appendingPathComponent(match)
            if fm.fileExists(atPath: candidate.path, isDirectory: &isDir), !isDir.boolValue {
                return candidate
            }
        }
        return nil
    }

    /// Finds a GOG offline backup installer (`setup_psychonauts_*.exe`) in `url` (file or folder).
    static func gogInstallerExe(in url: URL) -> URL? {
        let fm = FileManager.default
        var isDir: ObjCBool = false
        guard fm.fileExists(atPath: url.path, isDirectory: &isDir) else { return nil }
        if !isDir.boolValue {
            let name = url.lastPathComponent.lowercased()
            return name.hasPrefix("setup_psychonauts") && name.hasSuffix(".exe") ? url : nil
        }
        guard let entries = try? fm.contentsOfDirectory(atPath: url.path) else { return nil }
        if let match = entries.sorted().first(where: {
            let low = $0.lowercased()
            return low.hasPrefix("setup_psychonauts") && low.hasSuffix(".exe")
        }) {
            let candidate = url.appendingPathComponent(match)
            if fm.fileExists(atPath: candidate.path, isDirectory: &isDir), !isDir.boolValue {
                return candidate
            }
        }
        return nil
    }

    static func hasGogParts(for installerExe: URL) -> Bool {
        let base = installerExe.deletingPathExtension().lastPathComponent
        let dir = installerExe.deletingLastPathComponent()
        let part1 = dir.appendingPathComponent("\(base)-1.bin")
        let part2 = dir.appendingPathComponent("\(base)-2.bin")
        // Firefox puts an empty file here until the download is done
        return [part1, part2].allSatisfy {
            ((try? FileManager.default.attributesOfItem(atPath: $0.path))?[.size] as? Int ?? 0) > 0
        }
    }

    static func detectSource(at url: URL?) -> RecompSourceKind {
        guard let url else { return .none }
        if let exe = windowsExe(in: url) {
            return .installedFolder(exe.deletingLastPathComponent())
        }
        if let gog = gogInstallerExe(in: url) {
            return hasGogParts(for: gog) ? .gogOfflineInstaller(gog) : .gogMissingParts(gog)
        }
        return .none
    }

    /// Whether a found copy can be used as it is
    static func isComplete(_ source: URL) -> Bool { isWorkingSource(source) }

    static func sha256(of file: URL) -> String? {
        guard let handle = try? FileHandle(forReadingFrom: file) else { return nil }
        defer { try? handle.close() }
        var hasher = SHA256()
        do {
            while true {
                guard let chunk = try handle.read(upToCount: 1 << 20), !chunk.isEmpty else { break }
                hasher.update(data: chunk)
            }
        } catch {
            return nil
        }
        return hasher.finalize().map { String(format: "%02x", $0) }.joined()
    }

    static func isSupportedWindowsExe(_ file: URL) -> Bool {
        sha256(of: file) == expectedWindowsExeSHA256
    }

    /// Also true when the launcher itself runs through Rosetta
    static let isAppleSiliconHost: Bool = {
        var value: Int32 = 0
        var size = MemoryLayout<Int32>.size
        return sysctlbyname("hw.optional.arm64", &value, &size, nil, 0) == 0 && value == 1
    }()

    static var hostArch: String { isAppleSiliconHost ? "arm64" : "x86_64" }

    /// Whether a build is for this Mac's processor. One moved over from an older Mac may not be.
    static func isBuilt(for arch: String, _ binary: URL) -> Bool {
        guard let file = try? FileHandle(forReadingFrom: binary) else { return false }
        defer { try? file.close() }
        // A 64-bit Mach-O file starts with its magic number and then the processor type
        guard let header = try? file.read(upToCount: 8), header.count == 8 else { return false }
        let processor: UInt8 = arch == "arm64" ? 0x0c : 0x07
        return Array(header) == [0xcf, 0xfa, 0xed, 0xfe, processor, 0, 0, 1]
    }

    /// Opens Apple's own installer for the Command Line Tools
    static func installSystemTools() throws {
        let process = Process()
        process.executableURL = URL(fileURLWithPath: "/usr/bin/xcode-select")
        process.arguments = ["--install"]
        process.standardOutput = FileHandle.nullDevice
        process.standardError = FileHandle.nullDevice
        try process.run()
    }

    /// Recomp and the library it loads have to agree on this number, in src/adapter/recomp_plugin.h. A finished
    /// build contains this text.
    static let pluginVersion = "RECOMP_PLUGIN_VERSION=3"

    /// Whether a build can load our library, which has multiplayer, the gameplay options and fixes, and some of the
    /// graphics options. An older one would refuse to start with it.
    static func supportsLibrary(_ binary: URL) -> Bool {
        guard let program = try? Data(contentsOf: binary, options: .mappedIfSafe) else { return false }
        return program.range(of: Data(pluginVersion.utf8)) != nil
    }

    /// The folder with the Windows game's files: the chosen copy, or what was unpacked from its installer
    static func runtimeGameDir(windowsSource: URL) -> URL? {
        switch detectSource(at: usableSource(windowsSource)) {
        case .installedFolder(let folder): return folder
        case .gogOfflineInstaller: return extractedGameDataURL()
        case .none, .gogMissingParts: return nil
        }
    }

    static func readiness(windowsGameDir: URL?) -> RecompReadiness {
        let bin = cachedBinaryURL()
        let hasBin = FileManager.default.isExecutableFile(atPath: bin.path) && isBuilt(for: hostArch, bin)
        let source = detectSource(at: usableSource(windowsGameDir))
        var hasExe = false
        if case .installedFolder(let folder) = source {
            hasExe = windowsExe(in: folder).map(isSupportedWindowsExe) ?? false
        }
        let paths = defaultToolSearchPaths()
        return RecompReadiness(
            hasChosenSource: windowsGameDir != nil,
            sourceKind: source,
            hasSupportedWindowsExe: hasExe,
            hasCachedBinary: hasBin,
            hasUnpackedGame: hasUnpackedGame(),
            missingSystemTools: systemTools.filter { !hasTool($0, searchPaths: paths) },
            supportsLibrary: hasBin && supportsLibrary(bin),
            buildOutdated: hasBin && builtCommit() != pinnedDecompCommit
        )
    }

    /// Builds Recomp off the main thread, automatically provisioning
    /// portable CMake (and using bundled or Homebrew innoextract) so the user never has to run
    /// Terminal commands.
    static func build(
        windowsSource chosen: URL,
        job: RecompBuildJob,
        onLog: @escaping @Sendable (String) -> Void,
        onProgress: @escaping @Sendable (RecompBuildProgress) -> Void = { _ in },
        onFinish: @escaping @Sendable (String?) -> Void
    ) {
        let appSupport = defaultAppSupport()
        let caches = defaultCaches()
        let windowsSource = usableSource(chosen, appSupport: appSupport) ?? chosen
        let arch = hostArch
        let decompRepo = decompRepoURL(caches: caches)
        let outputBin = cachedBinaryURL(appSupport: appSupport)
        let gameData = extractedGameDataURL(appSupport: appSupport)
        let toolsDir = toolsRootURL(caches: caches)
        let bundledDir = bundledToolsDir()?.path ?? ""
        let isGogSource: String
        if case .gogOfflineInstaller = detectSource(at: windowsSource) {
            isGogSource = "1"
        } else {
            isGogSource = "0"
        }

        DispatchQueue.global(qos: .userInitiated).async {
            let script = """
            set -euo pipefail
            DECOMP_DIR="$1"
            SOURCE_PATH="$2"
            OUT_BIN="$3"
            EXTRACT_DIR="$4"
            DECOMP_COMMIT="$5"
            TOOLS_DIR="$6"
            BUNDLED_DIR="$7"
            EXPECTED_SHA256="$8"
            IS_GOG_SOURCE="$9"
            ARCH="${10}"

            export PATH="$TOOLS_DIR/cmake/CMake.app/Contents/bin:/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:$PATH"
            if [ -n "$BUNDLED_DIR" ] && [ -d "$BUNDLED_DIR" ]; then
                export PATH="$BUNDLED_DIR:$PATH"
            fi

            mkdir -p "$(dirname "$DECOMP_DIR")" "$(dirname "$OUT_BIN")" "$EXTRACT_DIR" "$TOOLS_DIR"

            # Automatically fetch official universal macOS CMake (verified against pinned SHA-256)
            if ! command -v cmake >/dev/null 2>&1; then
                echo "Downloading portable CMake for macOS..."
                CMAKE_VER="3.31.6"
                CMAKE_SHA256="330b9514f5112e5ed4fb08b8b05803b776fd9b539a6ae12927d14dcc0ee2ba8d"
                CMAKE_TGZ="$TOOLS_DIR/cmake-${CMAKE_VER}.tar.gz"
                curl -fsSL --retry 3 "https://github.com/Kitware/CMake/releases/download/v${CMAKE_VER}/cmake-${CMAKE_VER}-macos-universal.tar.gz" -o "$CMAKE_TGZ"
                echo "${CMAKE_SHA256}  ${CMAKE_TGZ}" | shasum -a 256 -c - >/dev/null || {
                    rm -f "$CMAKE_TGZ"
                    echo "Error: downloaded CMake archive did not match expected SHA-256." >&2
                    exit 1
                }
                rm -rf "$TOOLS_DIR/cmake"
                mkdir -p "$TOOLS_DIR/cmake"
                tar -xzf "$CMAKE_TGZ" --strip-components=1 -C "$TOOLS_DIR/cmake"
                rm -f "$CMAKE_TGZ"
                export PATH="$TOOLS_DIR/cmake/CMake.app/Contents/bin:$PATH"
            fi

            # Automatically install innoextract/unar via Homebrew only if not bundled and not already installed
            if ! command -v innoextract >/dev/null 2>&1; then
                if command -v brew >/dev/null 2>&1; then
                    echo "Installing innoextract via Homebrew..."
                    brew install innoextract
                fi
            fi

            # If a previous GOG extraction failed partway, wipe stale tmp/partial files before retrying
            if [ "$IS_GOG_SOURCE" = "1" ]; then
                MARKER="$EXTRACT_DIR/.extract-complete"
                if [ ! -f "$MARKER" ] || [ ! -f "$EXTRACT_DIR/Psychonauts.exe" ]; then
                    rm -rf "$EXTRACT_DIR"
                    mkdir -p "$EXTRACT_DIR"
                else
                    CUR_SHA="$(shasum -a 256 "$EXTRACT_DIR/Psychonauts.exe" | awk '{print $1}')"
                    if [ "$CUR_SHA" != "$EXPECTED_SHA256" ]; then
                        rm -rf "$EXTRACT_DIR"
                        mkdir -p "$EXTRACT_DIR"
                    fi
                fi
            fi

            if [ ! -d "$DECOMP_DIR/.git" ]; then
                echo "Preparing psychonauts-decomp..."
                git init -q "$DECOMP_DIR"
                git -C "$DECOMP_DIR" remote add origin https://github.com/coreydwillis/psychonauts-decomp.git
            fi
            echo "Fetching pinned psychonauts-decomp commit $DECOMP_COMMIT..."
            git -C "$DECOMP_DIR" fetch --depth 1 origin "$DECOMP_COMMIT"
            git -C "$DECOMP_DIR" checkout -q --force FETCH_HEAD

            # Files compiled on an older Mac can be for another processor
            ARCH_FILE="$DECOMP_DIR/build/brain-tumbler-arch"
            if [ -d "$DECOMP_DIR/build" ] && [ "$(cat "$ARCH_FILE" 2>/dev/null || true)" != "$ARCH" ]; then
                rm -rf "$DECOMP_DIR/build" "$DECOMP_DIR/.venv"
            fi
            mkdir -p "$DECOMP_DIR/build"
            echo "$ARCH" > "$ARCH_FILE"

            echo "Building for $ARCH..."
            /usr/bin/arch "-$ARCH" /bin/bash "$DECOMP_DIR/recomp/build_recomp.sh" "$SOURCE_PATH" "$OUT_BIN.new" "$EXTRACT_DIR"
            rm -rf "$EXTRACT_DIR/tmp"
            if [ "$IS_GOG_SOURCE" = "1" ]; then
                touch "$EXTRACT_DIR/.extract-complete"
            fi
            if ! lipo -archs "$OUT_BIN.new" 2>/dev/null | grep -qw "$ARCH"; then
                echo "Error: $OUT_BIN.new isn't built for $ARCH." >&2
                exit 1
            fi
            codesign --force --sign - "$OUT_BIN.new"
            # Replaced in one step, so a cancelled build leaves the old one whole
            mv -f "$OUT_BIN.new" "$OUT_BIN"
            """

            let process = Process()
            process.executableURL = URL(fileURLWithPath: "/bin/bash")
            process.arguments = [
                "-c", script, "--",
                decompRepo.path, windowsSource.path, outputBin.path, gameData.path,
                pinnedDecompCommit, toolsDir.path, bundledDir, expectedWindowsExeSHA256, isGogSource, arch
            ]

            let pipe = Pipe()
            process.standardInput = FileHandle.nullDevice
            process.standardOutput = pipe
            process.standardError = pipe

            do {
                try process.run()
                job.started(process.processIdentifier)
                var progress = RecompBuildProgress.starting
                onProgress(progress)
                var lineBuffer = ""
                let handle = pipe.fileHandleForReading
                while true {
                    let data = handle.availableData
                    if data.isEmpty { break }
                    let chunk = String(decoding: data, as: UTF8.self)
                    onLog(chunk)
                    lineBuffer += chunk
                    while let nl = lineBuffer.firstIndex(of: "\n") {
                        let line = String(lineBuffer[..<nl])
                        lineBuffer.removeSubrange(...nl)
                        let updated = RecompBuildProgress.advance(from: line, current: progress)
                        if updated != progress {
                            progress = updated
                            onProgress(progress)
                        }
                    }
                }
                if !lineBuffer.isEmpty {
                    let updated = RecompBuildProgress.advance(from: lineBuffer, current: progress)
                    if updated != progress {
                        progress = updated
                        onProgress(progress)
                    }
                }
                process.waitUntilExit()
                job.finished()
                let exitCode = process.terminationStatus
                if job.isCancelled {
                    onFinish("The build was cancelled.")
                } else if exitCode == 0 {
                    try Data(pinnedDecompCommit.utf8).write(to: buildCommitURL(appSupport: appSupport))
                    onProgress(RecompBuildProgress(fraction: 1.0, stage: "Finished"))
                    onFinish(nil)
                } else {
                    onFinish("The build stopped with an error (\(exitCode)). The build log says why.")
                }
            } catch {
                onFinish(error.localizedDescription)
            }
        }
    }

    /// The library that Recomp loads, from the multiplayer app inside this one. It's written again next to the build,
    /// because macOS refuses to load a library that was downloaded.
    static func stageLibrary() -> URL? {
        guard let bundled = Multiplayer.findApp()?.appendingPathComponent("Contents/Resources/libbraintumbler_recomp.dylib"),
              let library = try? Data(contentsOf: bundled) else { return nil }
        let staged = cachedBinaryURL().deletingLastPathComponent().appendingPathComponent(bundled.lastPathComponent)
        do {
            try library.write(to: staged, options: .atomic)
            return staged
        } catch {
            return nil
        }
    }

    /// Starts single player with the options in `environmentOverrides`. With `needsLibrary`, it doesn't start without
    /// the library.
    static func launch(
        windowsSource: URL,
        displaySettingsINI: String? = nil,
        environmentOverrides: [String: String] = [:],
        extraArgs: [String] = [],
        needsLibrary: Bool = false
    ) throws -> pid_t {
        let bin = cachedBinaryURL()
        let saves = saveDirURL()
        guard FileManager.default.isExecutableFile(atPath: bin.path) else {
            throw NSError(
                domain: "BrainTumbler",
                code: 10,
                userInfo: [NSLocalizedDescriptionKey: "Build Recomp first."]
            )
        }
        guard let runtimeGameDir = runtimeGameDir(windowsSource: windowsSource) else {
            throw NSError(
                domain: "BrainTumbler",
                code: 11,
                userInfo: [NSLocalizedDescriptionKey: "Choose your Windows copy of Psychonauts first."]
            )
        }
        try FileManager.default.createDirectory(at: saves, withIntermediateDirectories: true)
        if let ini = displaySettingsINI {
            let iniURL = saves.appendingPathComponent("DisplaySettings.ini")
            try ini.write(to: iniURL, atomically: true, encoding: .utf8)
        }
        var env = ProcessInfo.processInfo.environment
        env.removeValue(forKey: "RECOMP_PLUGIN")
        env.removeValue(forKey: "BRAIN_TUMBLER_MULTIPLAYER")
        for (k, v) in environmentOverrides {
            env[k] = v
        }
        if supportsLibrary(bin) {
            guard let library = stageLibrary() else {
                throw NSError(
                    domain: "BrainTumbler",
                    code: 13,
                    userInfo: [NSLocalizedDescriptionKey: "Part of Brain Tumbler is missing, so your options can't be used. Install it again."]
                )
            }
            env["RECOMP_PLUGIN"] = library.path
        } else if needsLibrary {
            throw NSError(
                domain: "BrainTumbler",
                code: 12,
                userInfo: [NSLocalizedDescriptionKey: "Rebuild Recomp first. This build can't start the museum or leftover levels."]
            )
        }
        let proc = Process()
        proc.executableURL = bin
        proc.arguments = [runtimeGameDir.path, saves.path] + extraArgs
        proc.currentDirectoryURL = runtimeGameDir
        proc.environment = env
        let logsDir = FileManager.default.homeDirectoryForCurrentUser
            .appendingPathComponent("Library/Logs/BrainTumbler", isDirectory: true)
        try? FileManager.default.createDirectory(at: logsDir, withIntermediateDirectories: true)
        let logURL = logsDir.appendingPathComponent("recomp.log")
        FileManager.default.createFile(atPath: logURL.path, contents: nil)
        if let logHandle = try? FileHandle(forWritingTo: logURL) {
            proc.standardOutput = logHandle
            proc.standardError = logHandle
        }
        try proc.run()
        return proc.processIdentifier
    }
}
