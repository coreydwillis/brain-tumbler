import AppKit
import CoreServices

/// Starts multiplayer. BrainTumblerMultiplayer.app is inside this app, in Contents/Helpers. The launcher saves its
/// settings first and multiplayer reads them from the same config file, so the display, camera and
/// controller settings are the same with multiplayer on or off.
enum Multiplayer {
    /// BrainTumblerMultiplayer.app, or nil when the installation is incomplete
    static func findApp() -> URL? {
        let app = Bundle.main.bundleURL.appendingPathComponent("Contents/Helpers/BrainTumblerMultiplayer.app")
        return Bundle(url: app)?.executableURL == nil ? nil : app
    }

    /// Lets braintumbler:// invite links open the copy inside this app. macOS doesn't look inside apps for them.
    static func registerInviteLinks() {
        guard let app = findApp(), !app.path.hasPrefix("/Volumes/") else { return }
        LSRegisterURL(app as CFURL, false)
    }

    /// Starts Psychonauts on the multiplayer menu, or hosting with a setup when there's a `hostFile`.
    /// It plays in Recomp when there's a `recompDir`, the Windows copy's folder. The password goes in the environment, so it's never in a file or in the list of running programs.
    static func launch(_ app: URL, gameApp: URL?, recompDir: URL? = nil, hostFile: URL? = nil, password: String = "", shared: String? = nil,
                       completion: @escaping (Error?) -> Void) {
        let config = NSWorkspace.OpenConfiguration()
        config.createsNewApplicationInstance = true
        if let recompDir {
            config.arguments = ["--recomp-dir", recompDir.path]
        } else if let gameApp {
            config.arguments = ["--game-dir", gameApp.path]
        }
        var environment: [String: String] = [:]
        if let modsDir = ProcessInfo.processInfo.environment["BRAIN_TUMBLER_MODS_DIR"], !modsDir.isEmpty {
            environment["BRAIN_TUMBLER_MODS_DIR"] = modsDir
        }
        if let shared, hostFile == nil { environment["BT_SHARED_BRAIN"] = shared }
        if let hostFile {
            config.arguments += ["--host", hostFile.path]
            if !password.isEmpty { environment["BRAIN_TUMBLER_HOST_PASSWORD"] = password }
        }
        if !environment.isEmpty { config.environment = environment }
        NSWorkspace.shared.openApplication(at: app, configuration: config) { _, error in
            DispatchQueue.main.async { completion(error) }
        }
    }
}
