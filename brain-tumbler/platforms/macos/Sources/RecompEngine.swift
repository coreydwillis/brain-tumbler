import CryptoKit
import Foundation

/// Selects whether Brain Tumbler launches the native macOS Psychonauts.app or the locally built
/// Apple Silicon (arm64 / Metal) static recompilation from an owned Windows Steam/GOG copy
/// or GOG offline backup installer files.
enum RecompEngineKind: String, CaseIterable, Equatable, Hashable {
    case native = "native"
    case recomp = "recomp"
}

enum RecompSourceKind: Equatable {
    case none
    case installedFolder(URL)
    case gogOfflineInstaller(URL)
    case gogMissingParts(URL)
}

/// Snapshot of local Apple Silicon recompilation readiness.
struct RecompReadiness: Equatable {
    let sourceKind: RecompSourceKind
    let hasSupportedWindowsExe: Bool
    let hasCachedBinary: Bool
    let missingSystemTools: [String]
    let willAutoProvisionTools: [String]
    let cachedBinaryURL: URL
    let gameDataDirURL: URL
    let saveDirURL: URL
    /// The finished build can load multiplayer. Older ones can't.
    let supportsLibrary: Bool
    /// Built from another revision than `RecompBuilder.pinnedDecompCommit`
    let buildOutdated: Bool

    var canBuild: Bool {
        guard missingSystemTools.isEmpty else { return false }
        switch sourceKind {
        case .installedFolder: return hasSupportedWindowsExe
        case .gogOfflineInstaller: return true
        case .none, .gogMissingParts: return false
        }
    }

    var canLaunch: Bool {
        guard hasCachedBinary else { return false }
        switch sourceKind {
        case .installedFolder:
            return hasSupportedWindowsExe
        case .gogOfflineInstaller:
            if let extracted = RecompBuilder.windowsExe(in: gameDataDirURL) {
                return RecompBuilder.isSupportedWindowsExe(extracted)
            }
            return false
        case .none, .gogMissingParts:
            return false
        }
    }
}

struct RecompBuildProgress: Equatable, Sendable {
    var fraction: Double
    var stage: String

    static let idle = RecompBuildProgress(fraction: 0.0, stage: "")
    static let starting = RecompBuildProgress(fraction: 0.02, stage: "Starting Apple Silicon build…")

    /// Advances build progress from a single log line emitted by RecompBuilder / build_recomp.sh / CMake.
    static func advance(from line: String, current: RecompBuildProgress) -> RecompBuildProgress {
        let trimmed = line.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return current }

        var next = current
        if trimmed.contains("Downloading portable CMake") {
            next = RecompBuildProgress(fraction: max(current.fraction, 0.05), stage: "Downloading portable CMake…")
        } else if trimmed.contains("Preparing psychonauts-decomp") || trimmed.contains("Fetching pinned psychonauts-decomp") {
            next = RecompBuildProgress(fraction: max(current.fraction, 0.10), stage: "Fetching psychonauts-decomp…")
        } else if trimmed.contains("Extracting GOG offline installer") {
            next = RecompBuildProgress(fraction: max(current.fraction, 0.14), stage: "Extracting GOG offline installer…")
        } else if trimmed.contains("Using previously extracted GOG game data") {
            next = RecompBuildProgress(fraction: max(current.fraction, 0.35), stage: "Using extracted GOG game data…")
        } else if trimmed.hasSuffix("... OK.") || trimmed.hasPrefix("- \"") {
            if current.fraction >= 0.14 && current.fraction < 0.35 {
                next = RecompBuildProgress(
                    fraction: min(0.35, current.fraction + 0.0008),
                    stage: "Extracting GOG game files…"
                )
            }
        } else if trimmed.contains("Creating local Python virtual environment") || trimmed.contains("Installing translator dependencies") {
            next = RecompBuildProgress(fraction: max(current.fraction, 0.38), stage: "Installing Python dependencies…")
        } else if trimmed.hasPrefix("Translating ") {
            next = RecompBuildProgress(fraction: max(current.fraction, 0.42), stage: "Translating Psychonauts.exe into C…")
        } else if trimmed.hasPrefix("Translated "), trimmed.hasSuffix("%"),
                  let pct = Int(trimmed.dropFirst("Translated ".count).dropLast()), (0...100).contains(pct) {
            next = RecompBuildProgress(
                fraction: max(current.fraction, 0.42 + 0.08 * (Double(pct) / 100.0)),
                stage: "Translating Psychonauts.exe into C…"
            )
        } else if trimmed.contains("Configuring and building native binary") {
            next = RecompBuildProgress(fraction: max(current.fraction, 0.50), stage: "Configuring native CMake build (SDL3)…")
        } else if trimmed.contains("Built native recomp binary") {
            next = RecompBuildProgress(fraction: max(current.fraction, 0.96), stage: "Verifying & signing native binary…")
        } else if trimmed.hasPrefix("["), let pctEnd = trimmed.range(of: "%]") {
            let numStr = trimmed[trimmed.index(after: trimmed.startIndex)..<pctEnd.lowerBound]
                .trimmingCharacters(in: .whitespaces)
            if let pct = Int(numStr), (0...100).contains(pct) {
                let mapped = 0.50 + 0.45 * (Double(pct) / 100.0)
                next = RecompBuildProgress(
                    fraction: max(current.fraction, mapped),
                    stage: "Compiling native binary…"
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

    func cancel() {
        lock.lock()
        cancelled = true
        let root = pid
        lock.unlock()
        guard root > 0 else { return }
        DispatchQueue.global(qos: .userInitiated).async { Self.stopTree(root) }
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
/// portable universal CMake), GOG offline installer unpacking, building, and launching of the
/// Apple Silicon static recompilation.
enum RecompBuilder {
    /// Pinned Steam/GOG Windows Psychonauts.exe SHA-256 (byte-identical across both stores).
    static let expectedWindowsExeSHA256 =
        "cec69da17e9a5a385f88b8667f9370bf25198a12604a4c251459f68ca077a7e3"

    /// Pinned reviewed commit of coreydwillis/psychonauts-decomp.
    static let pinnedDecompCommit = "d598579912870dda2ac49e54222e87c484f53509"

    /// Core Apple Command Line Tools (auto-provisioned tools like cmake/innoextract are handled automatically).
    static let systemTools = ["git", "python3", "clang", "clang++"]

    static let engineDefaultsKey = "braintumbler.engineKind"
    static let windowsDirDefaultsKey = "braintumbler.windowsGameDir"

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
        let dir = res.appendingPathComponent("tools", isDirectory: true)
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

    /// Auto-detects an installed Windows Psychonauts folder or GOG offline backup installer
    /// in common user folders (Downloads, Desktop, Documents, Steam/GOG folders).
    static func autoDetectWindowsSource() -> URL? {
        let home = FileManager.default.homeDirectoryForCurrentUser
        let candidates = [
            home.appendingPathComponent("Downloads", isDirectory: true),
            home.appendingPathComponent("Desktop", isDirectory: true),
            home.appendingPathComponent("Documents", isDirectory: true),
            home.appendingPathComponent("Games/Psychonauts", isDirectory: true),
            home.appendingPathComponent("GOG Games/Psychonauts", isDirectory: true),
            home.appendingPathComponent("Library/Application Support/Steam/steamapps/common/Psychonauts", isDirectory: true),
        ]
        for dir in candidates {
            switch detectSource(at: dir) {
            case .gogOfflineInstaller(let exe):
                return exe
            case .installedFolder(let folder):
                if let exe = windowsExe(in: folder), isSupportedWindowsExe(exe) {
                    return folder
                }
            case .none, .gogMissingParts:
                continue
            }
        }
        return nil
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
        let fm = FileManager.default
        return fm.fileExists(atPath: part1.path) && fm.fileExists(atPath: part2.path)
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

    static func isAppleSiliconHost() -> Bool {
        let proc = Process()
        proc.executableURL = URL(fileURLWithPath: "/usr/sbin/sysctl")
        proc.arguments = ["-n", "hw.optional.arm64"]
        let pipe = Pipe()
        proc.standardOutput = pipe
        proc.standardError = FileHandle.nullDevice
        do {
            try proc.run()
            proc.waitUntilExit()
            let out = String(data: pipe.fileHandleForReading.readDataToEndOfFile(), encoding: .utf8)?
                .trimmingCharacters(in: .whitespacesAndNewlines)
            return out == "1"
        } catch {
            #if arch(arm64)
            return true
            #else
            return false
            #endif
        }
    }

    static func binaryHasArm64Slice(_ binary: URL) -> Bool {
        let proc = Process()
        proc.executableURL = URL(fileURLWithPath: "/usr/bin/lipo")
        proc.arguments = ["-archs", binary.path]
        let pipe = Pipe()
        proc.standardOutput = pipe
        proc.standardError = FileHandle.nullDevice
        do {
            try proc.run()
            proc.waitUntilExit()
            guard proc.terminationStatus == 0 else { return false }
            let archs = String(data: pipe.fileHandleForReading.readDataToEndOfFile(), encoding: .utf8)?
                .split(whereSeparator: \.isWhitespace).map(String.init) ?? []
            return archs.contains("arm64")
        } catch {
            return false
        }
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
        switch detectSource(at: windowsSource) {
        case .installedFolder(let folder): return folder
        case .gogOfflineInstaller: return extractedGameDataURL()
        case .none, .gogMissingParts: return nil
        }
    }

    static func readiness(windowsGameDir: URL?) -> RecompReadiness {
        let bin = cachedBinaryURL()
        let gameData = extractedGameDataURL()
        let saves = saveDirURL()
        let hasBin = FileManager.default.isExecutableFile(atPath: bin.path)
            && (!isAppleSiliconHost() || binaryHasArm64Slice(bin))
        let source = detectSource(at: windowsGameDir)
        let hasExe: Bool
        let needsInnoextract: Bool
        switch source {
        case .installedFolder(let folder):
            if let exe = windowsExe(in: folder) {
                hasExe = isSupportedWindowsExe(exe)
            } else {
                hasExe = false
            }
            needsInnoextract = false
        case .gogOfflineInstaller, .gogMissingParts:
            hasExe = false
            needsInnoextract = true
        case .none:
            hasExe = false
            needsInnoextract = false
        }
        let paths = defaultToolSearchPaths()
        let missingSys = systemTools.filter { !hasTool($0, searchPaths: paths) }
        var autoProvision: [String] = []
        if !hasTool("cmake", searchPaths: paths) {
            autoProvision.append("cmake")
        }
        if needsInnoextract && !hasTool("innoextract", searchPaths: paths) {
            autoProvision.append("innoextract")
        }
        return RecompReadiness(
            sourceKind: source,
            hasSupportedWindowsExe: hasExe,
            hasCachedBinary: hasBin,
            missingSystemTools: missingSys,
            willAutoProvisionTools: autoProvision,
            cachedBinaryURL: bin,
            gameDataDirURL: gameData,
            saveDirURL: saves,
            supportsLibrary: hasBin && supportsLibrary(bin),
            buildOutdated: hasBin && builtCommit() != pinnedDecompCommit
        )
    }

    /// Runs the local Apple Silicon recomp build off the main thread, automatically provisioning
    /// portable CMake (and using bundled or Homebrew innoextract) so the user never has to run
    /// Terminal commands.
    static func build(
        windowsSource: URL,
        job: RecompBuildJob,
        onLog: @escaping @Sendable (String) -> Void,
        onProgress: @escaping @Sendable (RecompBuildProgress) -> Void = { _ in },
        onFinish: @escaping @Sendable (String?) -> Void
    ) {
        let appSupport = defaultAppSupport()
        let caches = defaultCaches()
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

            export PATH="$TOOLS_DIR/cmake/CMake.app/Contents/bin:/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:$PATH"
            if [ -n "$BUNDLED_DIR" ] && [ -d "$BUNDLED_DIR" ]; then
                export PATH="$BUNDLED_DIR:$PATH"
            fi

            mkdir -p "$(dirname "$DECOMP_DIR")" "$(dirname "$OUT_BIN")" "$EXTRACT_DIR" "$TOOLS_DIR"

            if [ "$(sysctl -n hw.optional.arm64 2>/dev/null || echo 0)" != "1" ]; then
                echo "Error: Apple Silicon Recomp requires an Apple Silicon (arm64) Mac." >&2
                exit 1
            fi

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

            echo "Building native arm64 Apple Silicon binary..."
            /usr/bin/arch -arm64 /bin/bash "$DECOMP_DIR/recomp/build_recomp.sh" "$SOURCE_PATH" "$OUT_BIN.new" "$EXTRACT_DIR"
            rm -rf "$EXTRACT_DIR/tmp"
            if [ "$IS_GOG_SOURCE" = "1" ]; then
                touch "$EXTRACT_DIR/.extract-complete"
            fi
            if ! lipo -archs "$OUT_BIN.new" 2>/dev/null | grep -qw arm64; then
                echo "Error: expected arm64 binary at $OUT_BIN.new" >&2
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
                pinnedDecompCommit, toolsDir.path, bundledDir, expectedWindowsExeSHA256, isGogSource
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
                    onFinish("Build cancelled.")
                } else if exitCode == 0 {
                    try Data(pinnedDecompCommit.utf8).write(to: buildCommitURL(appSupport: appSupport))
                    onProgress(RecompBuildProgress(fraction: 1.0, stage: "Apple Silicon build complete!"))
                    onFinish(nil)
                } else {
                    onFinish("Build exited with status \(exitCode). Open the build log for details.")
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
                userInfo: [NSLocalizedDescriptionKey: "Build the Apple Silicon version first before launching."]
            )
        }
        guard let runtimeGameDir = runtimeGameDir(windowsSource: windowsSource) else {
            throw NSError(
                domain: "BrainTumbler",
                code: 11,
                userInfo: [NSLocalizedDescriptionKey: "Choose a valid Windows Psychonauts folder or GOG offline installer first."]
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
                userInfo: [NSLocalizedDescriptionKey: "Rebuild the Apple Silicon version first. This build can't start the museum or leftover levels."]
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
