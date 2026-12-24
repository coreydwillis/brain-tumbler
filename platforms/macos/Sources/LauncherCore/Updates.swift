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
    /// SHA256SUMS and SHA256SUMS.sig, which the release workflow signs.
    public let sumsURL: URL?
    public let sigURL: URL?

    public init(tag: String, title: String, htmlURL: URL, assetName: String?, assetURL: URL?, prerelease: Bool, sha256: String? = nil,
                sumsURL: URL? = nil, sigURL: URL? = nil) {
        self.tag = tag
        self.title = title
        self.htmlURL = htmlURL
        self.assetName = assetName
        self.assetURL = assetURL
        self.prerelease = prerelease
        self.sha256 = sha256
        self.sumsURL = sumsURL
        self.sigURL = sigURL
    }
}

public enum Updates {
    public static let repo = "coreydwillis/brain-tumbler"
    public static let releasesURL = URL(string: "https://api.github.com/repos/\(repo)/releases?per_page=10")!

    /// Base64 of the Ed25519 public key that signs each release's SHA256SUMS. Empty until the
    /// signing key is set up; while it's empty, downloads are checked only against the hash
    /// GitHub reports, as before.
    public static let signingPublicKey = ""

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

    public static func parseLatestRelease(from jsonData: Data, currentTag: String, includePrereleases: Bool = false) throws -> ReleaseUpdate? {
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

            // A release with files, but none of this app's, is the other app's.
            let names = ((rel["assets"] as? [[String: Any]]) ?? []).compactMap { ($0["name"] as? String)?.lowercased() }
            if !names.isEmpty && !names.contains(where: { $0.hasPrefix("psycoopdx_") }) { continue }

            var assetName: String?
            var assetURL: URL?
            var assetSha256: String?
            var sumsURL: URL?
            var sigURL: URL?
            if let assets = rel["assets"] as? [[String: Any]] {
                for a in assets {
                    if let rawName = a["name"] as? String,
                       let dl = a["browser_download_url"] as? String,
                       let u = URL(string: dl), isTrustedGitHubURL(u) {
                        if rawName == "SHA256SUMS" { sumsURL = u }
                        if rawName == "SHA256SUMS.sig" { sigURL = u }
                    }
                }
                for a in assets where assetURL == nil {
                    if let rawName = a["name"] as? String,
                       let dl = a["browser_download_url"] as? String,
                       let u = URL(string: dl),
                       isTrustedGitHubURL(u) {
                        let safeName = safeAssetFilename(rawName, fallback: "")
                        // The repository also holds Brain Tumbler's files, which aren't updates for this app.
                        if safeName.lowercased().hasPrefix("psycoopdx_") && safeName.lowercased().hasSuffix(".dmg") {
                            assetName = safeName
                            assetURL = u
                            if let digest = a["digest"] as? String,
                               digest.lowercased().hasPrefix("sha256:") {
                                let hex = String(digest.dropFirst(7)).trimmingCharacters(in: .whitespacesAndNewlines).lowercased()
                                if !hex.isEmpty {
                                    assetSha256 = hex
                                }
                            }
                        }
                    }
                }
            }
            bestVer = ver
            bestRel = ReleaseUpdate(tag: tag, title: title, htmlURL: htmlURL,
                                    assetName: assetName, assetURL: assetURL, prerelease: isPre, sha256: assetSha256,
                                    sumsURL: sumsURL, sigURL: sigURL)
        }
        return bestRel
    }

    public static func check(currentTag: String) async throws -> ReleaseUpdate? {
        var req = URLRequest(url: releasesURL, timeoutInterval: 15)
        req.setValue("BrainTumbler", forHTTPHeaderField: "User-Agent")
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
    /// With `terminateWhenDone` false, the caller exits instead (the updated app is already starting).
    public static func downloadAndInstallDMG(_ update: ReleaseUpdate, terminateWhenDone: Bool = true) async throws -> Bool {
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
        req.setValue("BrainTumbler", forHTTPHeaderField: "User-Agent")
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
        let expectedHash: String
        do {
            expectedHash = try await expectedSHA256(for: update)
        } catch {
            try? FileManager.default.removeItem(at: tmpFile)
            throw error
        }
        if try sha256Hex(ofFileAt: tmpFile) != expectedHash.lowercased() {
            try? FileManager.default.removeItem(at: tmpFile)
            throw NSError(domain: "psycoopdx", code: 7, userInfo: [NSLocalizedDescriptionKey: "Downloaded update failed SHA-256 verification."])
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
        if terminateWhenDone {
            await MainActor.run { NSApplication.shared.terminate(nil) }
        }
        return true
    }

    /// Reads SHA256SUMS ("<hex>  <file name>" lines) into a name -> hash map.
    public static func parseSums(_ text: String) -> [String: String] {
        var sums: [String: String] = [:]
        for raw in text.split(whereSeparator: { $0.isNewline }) {
            let line = raw.trimmingCharacters(in: .whitespaces)
            guard line.count > 66 else { continue }
            let hex = String(line.prefix(64)).lowercased()
            guard hex.allSatisfy({ $0.isHexDigit }) else { continue }
            var name = line.dropFirst(64)
            guard let first = name.first, first == " " || first == "\t" else { continue }
            name = name.drop(while: { $0 == " " || $0 == "\t" })
            if name.first == "*" { name = name.dropFirst() }
            let trimmed = name.trimmingCharacters(in: .whitespaces)
            if !trimmed.isEmpty { sums[trimmed] = hex }
        }
        return sums
    }

    /// What the release workflow signs: the tag on one line, then SHA256SUMS. Signing the tag
    /// ties the list to its release, so an older release can't be passed off as a newer one.
    public static func releaseMessage(tag: String, sums: Data) -> Data {
        var message = Data("PsyCoopDX release \(tag)\n".utf8)
        message.append(sums)
        return message
    }

    /// Returns the asset's hash from a SHA256SUMS that the given key signed for this tag, or throws.
    public static func signedSHA256(sums: Data, signature: String, assetName: String, tag: String, publicKeyBase64: String) throws -> String {
        guard let keyData = Data(base64Encoded: publicKeyBase64.trimmingCharacters(in: .whitespacesAndNewlines)),
              let sigData = Data(base64Encoded: signature.trimmingCharacters(in: .whitespacesAndNewlines)),
              let key = try? Curve25519.Signing.PublicKey(rawRepresentation: keyData) else {
            throw NSError(domain: "psycoopdx", code: 8, userInfo: [NSLocalizedDescriptionKey: "The release signature isn't readable."])
        }
        guard key.isValidSignature(sigData, for: releaseMessage(tag: tag, sums: sums)) else {
            throw NSError(domain: "psycoopdx", code: 9, userInfo: [NSLocalizedDescriptionKey: "The file list isn't signed by PsyCoopDX for \(tag)."])
        }
        guard let hex = parseSums(String(decoding: sums, as: UTF8.self))[assetName] else {
            throw NSError(domain: "psycoopdx", code: 10, userInfo: [NSLocalizedDescriptionKey: "\(assetName) isn't in the release's signed file list."])
        }
        return hex
    }

    /// The hash a download must match. With a signing key, it comes from the release's signed
    /// SHA256SUMS, and an unsigned or wrongly signed release is refused.
    public static func expectedSHA256(for update: ReleaseUpdate, publicKeyBase64: String? = nil) async throws -> String {
        let key = publicKeyBase64 ?? signingPublicKey
        if key.isEmpty {
            guard let sha256 = update.sha256, !sha256.isEmpty else {
                throw NSError(domain: "psycoopdx", code: 12, userInfo: [NSLocalizedDescriptionKey: "\(update.tag) has no checksum to verify the download, so it won't be installed."])
            }
            return sha256
        }
        guard let sumsURL = update.sumsURL, let sigURL = update.sigURL, let assetName = update.assetName else {
            throw NSError(domain: "psycoopdx", code: 11, userInfo: [NSLocalizedDescriptionKey: "\(update.tag) has no signed file list, so it won't be installed."])
        }
        let sums = try await fetchSmall(sumsURL, limit: 64 * 1024)
        let sig = try await fetchSmall(sigURL, limit: 1024)
        return try signedSHA256(sums: sums, signature: String(decoding: sig, as: UTF8.self), assetName: assetName, tag: update.tag, publicKeyBase64: key)
    }

    private static func fetchSmall(_ url: URL, limit: Int) async throws -> Data {
        guard isTrustedGitHubURL(url) else {
            throw NSError(domain: "psycoopdx", code: 5, userInfo: [NSLocalizedDescriptionKey: "Blocked untrusted update URL."])
        }
        var req = URLRequest(url: url, timeoutInterval: 30)
        req.setValue("BrainTumbler", forHTTPHeaderField: "User-Agent")
        let (bytes, response) = try await URLSession.shared.bytes(for: req)
        if let http = response as? HTTPURLResponse, http.statusCode != 200 {
            throw NSError(domain: "psycoopdx", code: http.statusCode,
                          userInfo: [NSLocalizedDescriptionKey: "Release file list returned HTTP \(http.statusCode)."])
        }
        if let finalURL = response.url, !isTrustedGitHubURL(finalURL) {
            throw NSError(domain: "psycoopdx", code: 5, userInfo: [NSLocalizedDescriptionKey: "Blocked untrusted update redirect."])
        }
        // Stop reading as soon as the file passes the limit, so a huge file is never held in memory.
        var data = Data()
        for try await byte in bytes {
            if data.count >= limit {
                throw NSError(domain: "psycoopdx", code: 6, userInfo: [NSLocalizedDescriptionKey: "Release file list is too large."])
            }
            data.append(byte)
        }
        return data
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
