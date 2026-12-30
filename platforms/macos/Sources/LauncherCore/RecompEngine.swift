import CryptoKit
import Foundation

/// Selects whether the launcher starts the store's native macOS build or the locally built
/// Apple Silicon (arm64 / Metal) static recompilation from a Windows Steam/GOG copy.
public enum GameEngineKind: String, Codable, CaseIterable, Equatable, Hashable {
    case native = "native"
    case recomp = "recomp"
}

/// Snapshot of local Apple Silicon recompilation readiness.
public struct RecompReadiness: Equatable {
    public let hasSupportedWindowsExe: Bool
    public let hasCachedBinary: Bool
    public let missingTools: [String]
    public let cachedBinaryURL: URL
    public let saveDirURL: URL

    public var canLaunch: Bool { hasSupportedWindowsExe && hasCachedBinary }
    public var canBuild: Bool { hasSupportedWindowsExe && missingTools.isEmpty }
}

/// Helpers for detecting an owned Windows Psychonauts folder, verifying its SHA-256,
/// managing the local Apple Silicon recomp cache, and constructing build/launch commands.
public enum RecompEngine {
    /// Pinned Steam/GOG Windows Psychonauts.exe SHA-256 (byte-identical across both stores).
    public static let expectedWindowsExeSHA256 =
        "cec69da17e9a5a385f88b8667f9370bf25198a12604a4c251459f68ca077a7e3"

    /// Pinned reviewed commit of coreydwillis/psychonauts-decomp used by the local recomp builder.
    public static let pinnedDecompCommit = "2ed1a474285b53460d7357539558d1f66a796e23"

    public static let requiredTools = ["git", "python3", "cmake", "clang", "clang++"]

    /// Finds Psychonauts.exe (case-insensitive) inside `folder`, or returns `folder` if it already
    /// points directly to the executable file.
    public static func windowsExe(in url: URL) -> URL? {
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

    /// Computes lowercase hex SHA-256 by streaming in 1 MiB chunks.
    /// Returns nil on any open or read error rather than hashing a partial file.
    public static func sha256(of file: URL) -> String? {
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
        let digest = hasher.finalize()
        return digest.map { String(format: "%02x", $0) }.joined()
    }

    /// Returns true only when `file` matches the pinned Steam/GOG Windows Psychonauts.exe digest.
    public static func isSupportedWindowsExe(_ file: URL) -> Bool {
        sha256(of: file) == expectedWindowsExeSHA256
    }

    /// Default per-user Application Support root for Brain Tumbler recomp artifacts.
    public static func defaultAppSupport() -> URL {
        FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first
            ?? FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent("Library/Application Support")
    }

    public static func cacheRoot(appSupport: URL = defaultAppSupport()) -> URL {
        appSupport.appendingPathComponent("BrainTumbler/recomp", isDirectory: true)
    }

    public static func cachedBinaryURL(appSupport: URL = defaultAppSupport()) -> URL {
        cacheRoot(appSupport: appSupport).appendingPathComponent("psychonauts")
    }

    public static func saveDirURL(appSupport: URL = defaultAppSupport()) -> URL {
        appSupport.appendingPathComponent("BrainTumbler/saves", isDirectory: true)
    }

    /// A build that can load our library contains this. The number is the one in src/adapter/recomp_plugin.h.
    public static let pluginVersion = "RECOMP_PLUGIN_VERSION=3"

    /// Whether the finished build can load multiplayer. An older one would refuse to start with it.
    public static func supportsLibrary(appSupport: URL = defaultAppSupport()) -> Bool {
        guard let program = try? Data(contentsOf: cachedBinaryURL(appSupport: appSupport), options: .mappedIfSafe) else { return false }
        return program.range(of: Data(pluginVersion.utf8)) != nil
    }

    /// The settings in a DisplaySettings.ini that Recomp takes from the environment
    public static func displayEnvironment(_ ini: String) -> [String: String] {
        var env: [String: String] = [:]
        for line in ini.components(separatedBy: .newlines) {
            guard let eq = line.firstIndex(of: "=") else { continue }
            let value = line[line.index(after: eq)...].trimmingCharacters(in: .whitespaces).lowercased()
            let on = ["true", "1", "yes"].contains(value) ? "1" : "0"
            switch line[..<eq].trimmingCharacters(in: .whitespaces).lowercased() {
            case "fullscreen": env["PSY_RECOMP_FULLSCREEN"] = on
            case "vsync": env["PSY_RECOMP_VSYNC"] = on
            case "framelimit": env["PSY_FRAME_LIMIT"] = ["60", "120", "144", "240"].contains(value) ? value : "0"
            default: break
            }
        }
        return env
    }

    /// Default search paths including Homebrew prefixes (which Finder-launched apps omit from PATH).
    public static func defaultToolSearchPaths() -> [String] {
        let envPaths = (ProcessInfo.processInfo.environment["PATH"] ?? "")
            .split(separator: ":").map(String.init)
        let extras = ["/opt/homebrew/bin", "/usr/local/bin", "/usr/bin", "/bin"]
        var seen = Set<String>()
        var result: [String] = []
        for dir in envPaths + extras where !dir.isEmpty && seen.insert(dir).inserted {
            result.append(dir)
        }
        return result
    }

    /// Returns any required host build tools not found in `searchPaths`.
    public static func missingTools(
        searchPaths: [String] = defaultToolSearchPaths()
    ) -> [String] {
        let fm = FileManager.default
        return requiredTools.filter { tool in
            !searchPaths.contains { dir in
                fm.isExecutableFile(atPath: URL(fileURLWithPath: dir).appendingPathComponent(tool).path)
            }
        }
    }

    /// Evaluates whether the local Apple Silicon recomp binary is ready to launch or build.
    public static func readiness(
        windowsGameDir: URL?,
        appSupport: URL = defaultAppSupport(),
        searchPaths: [String]? = nil
    ) -> RecompReadiness {
        let bin = cachedBinaryURL(appSupport: appSupport)
        let saves = saveDirURL(appSupport: appSupport)
        let hasBin = FileManager.default.isExecutableFile(atPath: bin.path)
        let hasExe: Bool
        if let dir = windowsGameDir, let exe = windowsExe(in: dir) {
            hasExe = isSupportedWindowsExe(exe)
        } else {
            hasExe = false
        }
        let missing = searchPaths.map { missingTools(searchPaths: $0) } ?? missingTools()
        return RecompReadiness(
            hasSupportedWindowsExe: hasExe,
            hasCachedBinary: hasBin,
            missingTools: missing,
            cachedBinaryURL: bin,
            saveDirURL: saves
        )
    }

    /// Command arguments passed to the locally built `psychonauts` recomp executable.
    public static func launchArguments(gameDir: URL, saveDir: URL, extraArgs: [String] = []) -> [String] {
        [gameDir.path, saveDir.path] + extraArgs
    }

    /// Command used to invoke `recomp/build_recomp.sh` from a local `psychonauts-decomp` checkout.
    public static func buildCommand(
        decompRepo: URL,
        windowsGameDir: URL,
        outputBinary: URL
    ) -> (executable: String, arguments: [String]) {
        let script = decompRepo.appendingPathComponent("recomp/build_recomp.sh").path
        return ("/usr/bin/env", ["bash", script, windowsGameDir.path, outputBinary.path])
    }
}
