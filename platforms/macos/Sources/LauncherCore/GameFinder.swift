import Foundation

/// A Psychonauts app on this Mac
public struct GameCopy: Equatable, Identifiable {
    public let url: URL
    public let store: String // "Steam", "GOG" or "" when it can't be told
    public var id: String { url.path }
}

/// Finds the copies of Psychonauts on this Mac and decides which one to start
public enum GameFinder {
    /// The copy at exactly this app, or nil when it isn't Psychonauts
    public static func copy(at app: URL) -> GameCopy? {
        let fm = FileManager.default
        guard fm.isExecutableFile(atPath: app.appendingPathComponent("Contents/MacOS/Psychonauts").path) else { return nil }
        let path = app.path.lowercased()
        let resources = (try? fm.contentsOfDirectory(atPath: app.appendingPathComponent("Contents/Resources").path)) ?? []
        let gog = path.contains("gog") || resources.contains { $0.lowercased().hasPrefix("goggame-") }
        let store = path.contains("steamapps") ? "Steam" : gog ? "GOG" : ""
        // The same app always gives an equal URL, whether or not it was written with a slash at the end
        return GameCopy(url: URL(fileURLWithPath: app.standardizedFileURL.path, isDirectory: true), store: store)
    }

    /// The copy a player means when they pick `url`: the app, its folder, or the Steam library
    public static func copy(near url: URL) -> GameCopy? {
        let near = ["", "Psychonauts.app", "Psychonauts/Psychonauts.app", "common/Psychonauts/Psychonauts.app",
                    "steamapps/common/Psychonauts/Psychonauts.app"]
        return near.lazy.compactMap { copy(at: $0.isEmpty ? url : url.appendingPathComponent($0)) }.first
    }

    /// Steam's libraries, from its libraryfolders.vdf
    public static func steamLibraries(_ vdf: URL) -> [URL] {
        guard let text = try? String(contentsOf: vdf, encoding: .utf8),
              let pattern = try? NSRegularExpression(pattern: #""path"\s+"([^"]+)""#) else { return [] }
        return pattern.matches(in: text, range: NSRange(text.startIndex..., in: text)).compactMap { match in
            Range(match.range(at: 1), in: text).map { URL(fileURLWithPath: String(text[$0])) }
        }
    }

    /// Every copy in the usual places, each once
    public static func findAll(home: URL = FileManager.default.homeDirectoryForCurrentUser,
                               applications: URL = URL(fileURLWithPath: "/Applications"),
                               launcherDir: URL? = launcherDir()) -> [GameCopy] {
        let steam = home.appendingPathComponent("Library/Application Support/Steam")
        let libraries = [steam] + steamLibraries(steam.appendingPathComponent("steamapps/libraryfolders.vdf"))
        var places = [
            applications.appendingPathComponent("Psychonauts.app"),
            home.appendingPathComponent("Applications/Psychonauts.app"),
            home.appendingPathComponent("Games/GOG/Psychonauts/Psychonauts.app"),
        ]
        places += libraries.map { $0.appendingPathComponent("steamapps/common/Psychonauts/Psychonauts.app") }
        var found = launcherDir.flatMap { copy(near: $0) }.map { [$0] } ?? []
        for game in places.compactMap({ copy(at: $0) }) {
            let real = game.url.resolvingSymlinksInPath()
            if !found.contains(where: { $0.url.resolvingSymlinksInPath() == real }) { found.append(game) }
        }
        return found
    }

    /// The app to start without asking: the one given, the one chosen before, the one in Psychonauts
    /// Launcher, or the only copy on this Mac. Nil when the player has to choose.
    public static func known(given: URL?, saved: String, launcherDir: URL? = launcherDir(),
                             all: () -> [GameCopy] = { findAll() }) -> URL? {
        let chosen = [given, saved.isEmpty ? nil : URL(fileURLWithPath: saved)].compactMap { $0 }
        if let game = chosen.lazy.compactMap({ copy(at: $0) }).first { return game.url }
        if let game = launcherDir.flatMap({ copy(near: $0) }) { return game.url }
        let copies = all()
        return copies.count == 1 ? copies[0].url : nil
    }

    /// The folder or app chosen in Psychonauts Launcher
    public static func launcherDir() -> URL? {
        let settings = PsychonautsLauncherBridge.load()
        guard settings.found, !settings.gameDir.isEmpty else { return nil }
        return URL(fileURLWithPath: (settings.gameDir as NSString).expandingTildeInPath)
    }
}
