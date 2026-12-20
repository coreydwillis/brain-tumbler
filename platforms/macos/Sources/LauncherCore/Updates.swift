import AppKit
import CryptoKit
import Foundation

public struct ReleaseUpdate: Sendable, Equatable {
    public let tag: String
    public let title: String
    public let htmlURL: URL
    public let assetName: String?
    public let assetURL: URL?
    public let prerelease: Bool
    public let sha256: String?

    public init(tag: String, title: String, htmlURL: URL, assetName: String?, assetURL: URL?, prerelease: Bool, sha256: String? = nil) {
        self.tag = tag
        self.title = title
        self.htmlURL = htmlURL
        self.assetName = assetName
        self.assetURL = assetURL
        self.prerelease = prerelease
        self.sha256 = sha256
    }
}

public enum Updates {
    public static let repo = "coreydwillis/psycoopdx"
    public static let releasesURL = URL(string: "https://api.github.com/repos/\(repo)/releases?per_page=10")!

    private static let trustedHosts: Set<String> = [
        "github.com",
        "api.github.com",
        "objects.githubusercontent.com",
        "release-assets.githubusercontent.com",
        "github-releases.githubusercontent.com",
    ]

    public static func isTrustedGitHubURL(_ url: URL) -> Bool {
        guard url.scheme?.lowercased() == "https",
              let host = url.host?.lowercased() else {
            return false
        }
        return trustedHosts.contains(host)
    }

    public static func safeAssetFilename(_ raw: String?, fallback: String) -> String {
        guard let raw else { return fallback }
        let trimmed = raw.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty, !trimmed.hasPrefix("."),
              !trimmed.contains(".."), !trimmed.contains("/"), !trimmed.contains("\\") else {
            return fallback
        }
        let allowed = CharacterSet(charactersIn: "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-")
        guard trimmed.unicodeScalars.allSatisfy({ allowed.contains($0) }) else {
            return fallback
        }
        return trimmed
    }

    public static func semverTuple(_ tag: String) -> (Int, Int, Int, Int, Int) {
        var clean = tag.trimmingCharacters(in: .whitespacesAndNewlines)
        if clean.hasPrefix("v") || clean.hasPrefix("V") {
            clean.removeFirst()
        }
        let pattern = #"^(\d+)\.(\d+)\.(\d+)(?:[-.]?(alpha|beta|rc)\.?(\d+)?)?"#
        guard let regex = try? NSRegularExpression(pattern: pattern, options: [.caseInsensitive]),
              let match = regex.firstMatch(in: clean, range: NSRange(clean.startIndex..., in: clean)) else {
            return (0, 0, 0, 0, 0)
        }
        func intGroup(_ idx: Int) -> Int {
            guard let r = Range(match.range(at: idx), in: clean) else { return 0 }
            return Int(clean[r]) ?? 0
        }
        var kindRank = 3
        if let r = Range(match.range(at: 4), in: clean) {
            switch clean[r].lowercased() {
            case "rc": kindRank = 2
            case "beta": kindRank = 1
            default: kindRank = 0
            }
        }
        return (intGroup(1), intGroup(2), intGroup(3), kindRank, intGroup(5))
    }

    public static func isOutdated(current: String, latest: String) -> Bool {
        semverTuple(latest) > semverTuple(current)
    }

    public static func parseLatestRelease(from jsonData: Data, currentTag: String, includePrereleases: Bool = true) throws -> ReleaseUpdate? {
        guard let list = try JSONSerialization.jsonObject(with: jsonData) as? [[String: Any]] else {
            return nil
        }
        var bestRel: ReleaseUpdate? = nil
        var bestVer = semverTuple(currentTag)
        for rel in list {
            if (rel["draft"] as? Bool) == true { continue }
            let isPre = (rel["prerelease"] as? Bool) == true
            if isPre && !includePrereleases { continue }
            guard let tag = rel["tag_name"] as? String, !tag.isEmpty else { continue }
            let ver = semverTuple(tag)
            guard ver > bestVer else { continue }

            let title = (rel["name"] as? String) ?? "psycoopdx \(tag)"
            let fallbackHTML = URL(string: "https://github.com/\(repo)/releases")!
            let htmlStr = (rel["html_url"] as? String) ?? ""
            let parsedHTML = URL(string: htmlStr)
            let htmlURL = (parsedHTML != nil && isTrustedGitHubURL(parsedHTML!)) ? parsedHTML! : fallbackHTML

            var assetName: String?
            var assetURL: URL?
            var assetSha256: String?
            if let assets = rel["assets"] as? [[String: Any]] {
                for a in assets {
                    if let rawName = a["name"] as? String,
                       let dl = a["browser_download_url"] as? String,
                       let u = URL(string: dl),
                       isTrustedGitHubURL(u) {
                        let safeName = safeAssetFilename(rawName, fallback: "")
                        if !safeName.isEmpty && safeName.lowercased().hasSuffix(".dmg") {
                            assetName = safeName
                            assetURL = u
                            if let digest = a["digest"] as? String,
                               digest.lowercased().hasPrefix("sha256:") {
                                let hex = String(digest.dropFirst(7)).trimmingCharacters(in: .whitespacesAndNewlines).lowercased()
                                if !hex.isEmpty {
                                    assetSha256 = hex
                                }
                            }
                            break
                        }
                    }
                }
            }
            bestVer = ver
            bestRel = ReleaseUpdate(tag: tag, title: title, htmlURL: htmlURL,
                                    assetName: assetName, assetURL: assetURL, prerelease: isPre, sha256: assetSha256)
        }
        return bestRel
    }

    public static func check(currentTag: String) async throws -> ReleaseUpdate? {
        var req = URLRequest(url: releasesURL, timeoutInterval: 15)
        req.setValue("psycoopdx", forHTTPHeaderField: "User-Agent")
        req.setValue("application/vnd.github+json", forHTTPHeaderField: "Accept")
        let (data, response) = try await URLSession.shared.data(for: req)
        if let http = response as? HTTPURLResponse, http.statusCode != 200 {
            throw NSError(domain: "psycoopdx", code: http.statusCode,
                          userInfo: [NSLocalizedDescriptionKey: "GitHub Releases returned HTTP \(http.statusCode)"])
        }
        return try parseLatestRelease(from: data, currentTag: currentTag)
    }

    /// Downloads the .dmg, mounts it silently, replaces the running .app bundle, and relaunches.
    /// Returns true if installing and relaunching; false if falling back to opening the release page in browser.
    @discardableResult
    public static func downloadAndInstallDMG(_ update: ReleaseUpdate) async throws -> Bool {
        guard let assetURL = update.assetURL, isTrustedGitHubURL(assetURL) else {
            await MainActor.run { _ = NSWorkspace.shared.open(update.htmlURL) }
            return false
        }

        let appURL = Bundle.main.bundleURL
        let parent = appURL.deletingLastPathComponent()
        guard FileManager.default.isWritableFile(atPath: parent.path),
              !appURL.path.contains("/AppTranslocation/") else {
            await MainActor.run { _ = NSWorkspace.shared.open(update.htmlURL) }
            return false
        }

        var req = URLRequest(url: assetURL, timeoutInterval: 120)
        req.setValue("psycoopdx", forHTTPHeaderField: "User-Agent")
        let (tmpFile, response) = try await URLSession.shared.download(for: req)
        if let http = response as? HTTPURLResponse, http.statusCode != 200 {
            try? FileManager.default.removeItem(at: tmpFile)
            throw NSError(domain: "psycoopdx", code: http.statusCode,
                          userInfo: [NSLocalizedDescriptionKey: "Update download returned HTTP \(http.statusCode)."])
        }
        if let finalURL = response.url, !isTrustedGitHubURL(finalURL) {
            try? FileManager.default.removeItem(at: tmpFile)
            throw NSError(domain: "psycoopdx", code: 5, userInfo: [NSLocalizedDescriptionKey: "Blocked untrusted update redirect."])
        }
        let maxUpdateBytes: Int64 = 256 * 1024 * 1024
        if let attrs = try? FileManager.default.attributesOfItem(atPath: tmpFile.path),
           let sz = (attrs[.size] as? NSNumber)?.int64Value, sz > maxUpdateBytes {
            try? FileManager.default.removeItem(at: tmpFile)
            throw NSError(domain: "psycoopdx", code: 6, userInfo: [NSLocalizedDescriptionKey: "Update download exceeded maximum allowed size."])
        }
        if let expected = update.sha256, !expected.isEmpty {
            let actual = try sha256Hex(ofFileAt: tmpFile)
            if actual != expected.lowercased() {
                try? FileManager.default.removeItem(at: tmpFile)
                throw NSError(domain: "psycoopdx", code: 7, userInfo: [NSLocalizedDescriptionKey: "Downloaded update failed SHA-256 verification."])
            }
        }

        let work = FileManager.default.temporaryDirectory.appendingPathComponent("psycoopdx-upd-\(UUID().uuidString)")
        try FileManager.default.createDirectory(at: work, withIntermediateDirectories: true)
        let dmgName = safeAssetFilename(update.assetName, fallback: "psycoopdx.dmg")
        let dmgURL = work.appendingPathComponent(dmgName)
        try FileManager.default.moveItem(at: tmpFile, to: dmgURL)

        let mountPoint = work.appendingPathComponent("mnt")
        try FileManager.default.createDirectory(at: mountPoint, withIntermediateDirectories: true)

        var mounted = false
        let cleanup: () -> Void = {
            if mounted {
                mounted = false
                let detach = Process()
                detach.executableURL = URL(fileURLWithPath: "/usr/bin/hdiutil")
                detach.arguments = ["detach", mountPoint.path, "-quiet"]
                try? detach.run()
                detach.waitUntilExit()
            }
            try? FileManager.default.removeItem(at: work)
        }
        defer { cleanup() }

        let attach = Process()
        attach.executableURL = URL(fileURLWithPath: "/usr/bin/hdiutil")
        attach.arguments = ["attach", dmgURL.path, "-nobrowse", "-mountpoint", mountPoint.path]
        try attach.run()
        attach.waitUntilExit()
        guard attach.terminationStatus == 0 else {
            throw NSError(domain: "psycoopdx", code: 2, userInfo: [NSLocalizedDescriptionKey: "Failed to mount update DMG."])
        }
        mounted = true

        let newApp = mountPoint.appendingPathComponent("psycoopdx.app")
        guard FileManager.default.fileExists(atPath: newApp.path) else {
            throw NSError(domain: "psycoopdx", code: 3, userInfo: [NSLocalizedDescriptionKey: "psycoopdx.app missing from update DMG."])
        }

        // Stage inside `parent` so rename into `appURL` is atomic on the same volume
        let staged = parent.appendingPathComponent(".psycoopdx-new-\(UUID().uuidString).app")
        let ditto = Process()
        ditto.executableURL = URL(fileURLWithPath: "/usr/bin/ditto")
        ditto.arguments = [newApp.path, staged.path]
        try ditto.run()
        ditto.waitUntilExit()
        guard ditto.terminationStatus == 0 else {
            try? FileManager.default.removeItem(at: staged)
            throw NSError(domain: "psycoopdx", code: 4, userInfo: [NSLocalizedDescriptionKey: "Failed to copy updated app."])
        }

        // Clear any quarantine attributes so macOS never translocates or blocks the self-updated app
        let xattr = Process()
        xattr.executableURL = URL(fileURLWithPath: "/usr/bin/xattr")
        xattr.arguments = ["-cr", staged.path]
        try? xattr.run()
        xattr.waitUntilExit()

        // Swap in-place, detach DMG & clean temp files BEFORE calling NSApplication.terminate(nil)!
        let backup = parent.appendingPathComponent(".psycoopdx-old-\(UUID().uuidString).app")
        try FileManager.default.moveItem(at: appURL, to: backup)
        do {
            try FileManager.default.moveItem(at: staged, to: appURL)
            try? FileManager.default.removeItem(at: backup)
        } catch {
            try? FileManager.default.removeItem(at: staged)
            try? FileManager.default.moveItem(at: backup, to: appURL)
            throw error
        }

        cleanup()

        let relaunch = Process()
        relaunch.executableURL = URL(fileURLWithPath: "/bin/sh")
        relaunch.arguments = ["-c", "sleep 1; /usr/bin/open -- \"$1\"", "relaunch", appURL.path]
        try relaunch.run()
        await MainActor.run { NSApplication.shared.terminate(nil) }
        return true
    }

    public static func sha256Hex(ofFileAt url: URL) throws -> String {
        let handle = try FileHandle(forReadingFrom: url)
        defer { try? handle.close() }
        var hasher = SHA256()
        while autoreleasepool(invoking: {
            let chunk = handle.readData(ofLength: 128 * 1024)
            if chunk.isEmpty { return false }
            hasher.update(data: chunk)
            return true
        }) {}
        return hasher.finalize().map { String(format: "%02x", $0) }.joined()
    }
}
