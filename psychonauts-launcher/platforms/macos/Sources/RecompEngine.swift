import CryptoKit
import Foundation

/// Selects whether Brain Tumbler launches the native macOS Psychonauts.app or the locally built
/// Apple Silicon (arm64 / Metal) static recompilation from an owned Windows Steam/GOG copy.
enum RecompEngineKind: String, CaseIterable, Equatable, Hashable {
    case native = "native"
    case recomp = "recomp"
}

/// Snapshot of local Apple Silicon recompilation readiness.
struct RecompReadiness: Equatable {
    let hasSupportedWindowsExe: Bool
    let hasCachedBinary: Bool
    let missingTools: [String]
    let cachedBinaryURL: URL
    let saveDirURL: URL

    var canLaunch: Bool { hasSupportedWindowsExe && hasCachedBinary }
    var canBuild: Bool { hasSupportedWindowsExe && missingTools.isEmpty }
}

/// Manages local verification, building, and launching of the Apple Silicon static recompilation.
enum RecompBuilder {
    /// Pinned Steam/GOG Windows Psychonauts.exe SHA-256 (byte-identical across both stores).
    static let expectedWindowsExeSHA256 =
        "cec69da17e9a5a385f88b8667f9370bf25198a12604a4c251459f68ca077a7e3"

    /// Pinned reviewed commit of coreydwillis/psychonauts-decomp.
    static let pinnedDecompCommit = "bb12d507e14b0921974b558a5e40340bffbb2475"

    static let requiredTools = ["git", "python3", "cmake", "clang", "clang++"]

    static let engineDefaultsKey = "braintumbler.engineKind"
    static let windowsDirDefaultsKey = "braintumbler.windowsGameDir"

    static func defaultAppSupport() -> URL {
        FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first
            ?? FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent("Library/Application Support")
    }

    static func decompRepoURL(appSupport: URL = defaultAppSupport()) -> URL {
        appSupport.appendingPathComponent("BrainTumbler/decomp", isDirectory: true)
    }

    static func cachedBinaryURL(appSupport: URL = defaultAppSupport()) -> URL {
        appSupport.appendingPathComponent("BrainTumbler/recomp/psychonauts")
    }

    static func saveDirURL(appSupport: URL = defaultAppSupport()) -> URL {
        appSupport.appendingPathComponent("BrainTumbler/saves", isDirectory: true)
    }

    static func defaultToolSearchPaths() -> [String] {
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

    static func missingTools(searchPaths: [String] = defaultToolSearchPaths()) -> [String] {
        let fm = FileManager.default
        return requiredTools.filter { tool in
            !searchPaths.contains { dir in
                fm.isExecutableFile(atPath: URL(fileURLWithPath: dir).appendingPathComponent(tool).path)
            }
        }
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

    static func readiness(windowsGameDir: URL?) -> RecompReadiness {
        let bin = cachedBinaryURL()
        let saves = saveDirURL()
        let hasBin = FileManager.default.isExecutableFile(atPath: bin.path)
            && (!isAppleSiliconHost() || binaryHasArm64Slice(bin))
        let hasExe: Bool
        if let dir = windowsGameDir, let exe = windowsExe(in: dir) {
            hasExe = isSupportedWindowsExe(exe)
        } else {
            hasExe = false
        }
        return RecompReadiness(
            hasSupportedWindowsExe: hasExe,
            hasCachedBinary: hasBin,
            missingTools: missingTools(),
            cachedBinaryURL: bin,
            saveDirURL: saves
        )
    }

    /// Runs the local Apple Silicon recomp build off the main thread, streaming log chunks to `onLog`
    /// and invoking `onFinish` with nil on success or an error message on failure.
    static func build(
        windowsGameDir: URL,
        onLog: @escaping @Sendable (String) -> Void,
        onFinish: @escaping @Sendable (String?) -> Void
    ) {
        let appSupport = defaultAppSupport()
        let decompRepo = decompRepoURL(appSupport: appSupport)
        let outputBin = cachedBinaryURL(appSupport: appSupport)

        DispatchQueue.global(qos: .userInitiated).async {
            let script = """
            set -euo pipefail
            export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:$PATH"
            DECOMP_DIR="$1"
            GAME_DIR="$2"
            OUT_BIN="$3"
            DECOMP_COMMIT="$4"
            mkdir -p "$(dirname "$DECOMP_DIR")" "$(dirname "$OUT_BIN")"
            if [ ! -d "$DECOMP_DIR/.git" ]; then
                echo "Initializing psychonauts-decomp..."
                git init "$DECOMP_DIR"
                git -C "$DECOMP_DIR" remote add origin https://github.com/coreydwillis/psychonauts-decomp.git
            fi
            echo "Fetching pinned psychonauts-decomp commit $DECOMP_COMMIT..."
            git -C "$DECOMP_DIR" fetch --depth 1 origin "$DECOMP_COMMIT"
            git -C "$DECOMP_DIR" checkout --force FETCH_HEAD
            if [ "$(sysctl -n hw.optional.arm64 2>/dev/null || echo 0)" != "1" ]; then
                echo "Error: Apple Silicon Recomp requires an Apple Silicon (arm64) Mac." >&2
                exit 1
            fi
            echo "Building native arm64 Apple Silicon binary..."
            /usr/bin/arch -arm64 /bin/bash "$DECOMP_DIR/recomp/build_recomp.sh" "$GAME_DIR" "$OUT_BIN"
            if ! lipo -archs "$OUT_BIN" 2>/dev/null | grep -qw arm64; then
                echo "Error: expected arm64 binary at $OUT_BIN" >&2
                exit 1
            fi
            """

            let process = Process()
            process.executableURL = URL(fileURLWithPath: "/bin/bash")
            process.arguments = [
                "-c", script, "--",
                decompRepo.path, windowsGameDir.path, outputBin.path, pinnedDecompCommit
            ]

            let pipe = Pipe()
            process.standardOutput = pipe
            process.standardError = pipe

            pipe.fileHandleForReading.readabilityHandler = { handle in
                let data = handle.availableData
                guard !data.isEmpty, let chunk = String(data: data, encoding: .utf8) else { return }
                onLog(chunk)
            }

            do {
                try process.run()
                process.waitUntilExit()
                pipe.fileHandleForReading.readabilityHandler = nil
                let exitCode = process.terminationStatus
                if exitCode == 0 {
                    onFinish(nil)
                } else {
                    onFinish("Build exited with status \(exitCode). Check the log below.")
                }
            } catch {
                pipe.fileHandleForReading.readabilityHandler = nil
                onFinish(error.localizedDescription)
            }
        }
    }

    static func launch(windowsGameDir: URL) throws -> pid_t {
        let bin = cachedBinaryURL()
        let saves = saveDirURL()
        guard FileManager.default.isExecutableFile(atPath: bin.path) else {
            throw NSError(
                domain: "BrainTumbler",
                code: 10,
                userInfo: [NSLocalizedDescriptionKey: "Build the Apple Silicon version first before launching."]
            )
        }
        try FileManager.default.createDirectory(at: saves, withIntermediateDirectories: true)
        let proc = Process()
        proc.executableURL = bin
        proc.arguments = [windowsGameDir.path, saves.path]
        proc.currentDirectoryURL = windowsGameDir
        try proc.run()
        return proc.processIdentifier
    }
}
