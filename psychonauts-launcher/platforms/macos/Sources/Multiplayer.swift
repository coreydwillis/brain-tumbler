import AppKit
import Foundation

/// Finds, installs, updates and starts PsyCoopDX, the multiplayer mod. The launcher saves its settings
/// first and PsyCoopDX reads them from the same config file, so the display, camera and controller
/// settings are the same with multiplayer on or off.
enum Multiplayer {
    static let modName = "PsyCoopDX"
    static let repo = "coreydwillis/brain-tumbler"
    static let bundleID = "io.github.coreydwillis.PsyCoopDX"

    struct Failure: LocalizedError {
        let errorDescription: String?
        init(_ text: String) { errorDescription = text }
    }

    /// The installed PsyCoopDX.app, or nil. A copy run from a disk image doesn't count.
    static func findApp() -> URL? {
        var candidates = [
            URL(fileURLWithPath: "/Applications/PsyCoopDX.app"),
            FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent("Applications/PsyCoopDX.app"),
        ]
        if let found = NSWorkspace.shared.urlForApplication(withBundleIdentifier: bundleID) { candidates.append(found) }
        return candidates.first { url in
            !url.path.hasPrefix("/Volumes/") && Bundle(url: url)?.executableURL != nil
        }
    }

    /// The version of an installed copy, such as 1.8.0. Read from disk, because Bundle keeps the old one after an update.
    static func installedVersion(_ app: URL?) -> String {
        guard let app,
              let data = try? Data(contentsOf: app.appendingPathComponent("Contents/Info.plist")),
              let plist = try? PropertyListSerialization.propertyList(from: data, format: nil) as? [String: Any]
        else { return "" }
        return (plist["CFBundleShortVersionString"] as? String) ?? ""
    }

    static func isNewer(_ tag: String, than installed: String) -> Bool {
        !tag.isEmpty && !installed.isEmpty && MacLauncherCore.parseSemver(tag) > MacLauncherCore.parseSemver(installed)
    }

    static func latestRelease() async throws -> ReleaseUpdate? {
        try await MacLauncherCore.findRelease(repo: repo, name: modName, newerThan: "", prereleases: false, assetPrefix: "PsyCoopDX_")
    }

    /// Downloads the disk image, checks it against the SHA-256 GitHub published for it and installs the app.
    static func install(_ release: ReleaseUpdate) async throws {
        guard release.hasInstaller, MacLauncherCore.isTrustedGitHubURL(release.assetURL) else {
            throw Failure("No \(modName) download was found for macOS.")
        }
        guard !release.sha256.isEmpty else {
            throw Failure("GitHub didn't list a checksum for the \(modName) download, so it wasn't downloaded.")
        }
        guard NSRunningApplication.runningApplications(withBundleIdentifier: bundleID).isEmpty else {
            throw Failure("Close \(modName) first, then try again.")
        }
        try await MacLauncherCore.installDMG(release, appName: "\(modName).app", target: installTarget())
    }

    /// Where the app goes: over the installed copy, or in Applications (the user's own without admin rights)
    static func installTarget() -> URL {
        if let app = findApp() { return app }
        if FileManager.default.isWritableFile(atPath: "/Applications") {
            return URL(fileURLWithPath: "/Applications/PsyCoopDX.app")
        }
        return FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent("Applications/PsyCoopDX.app")
    }

    /// Starts Psychonauts on PsyCoopDX's multiplayer menu. Older versions use their own saved game instead of this one.
    static func launch(_ app: URL, gameApp: URL?, completion: @escaping (Error?) -> Void) {
        let config = NSWorkspace.OpenConfiguration()
        config.createsNewApplicationInstance = true
        if let gameApp { config.arguments = ["--game-dir", gameApp.path] }
        NSWorkspace.shared.openApplication(at: app, configuration: config) { _, error in
            DispatchQueue.main.async { completion(error) }
        }
    }
}
