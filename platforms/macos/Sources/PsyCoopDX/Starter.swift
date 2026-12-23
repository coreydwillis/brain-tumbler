import AppKit
import Foundation
import LauncherCore

/// What the app does when it's opened: install a verified update if the player wants it, then start
/// the game on its own multiplayer menu (docs/in-game-menu.md). There is no launcher window;
/// docs/launcher-to-game.md lists where its options went.
enum Starter {
    /// The folder the game keeps in-game-menu.ini in (src/core/menu_settings.h)
    static var settingsDir: URL {
        FileManager.default.homeDirectoryForCurrentUser
            .appendingPathComponent("Library/Application Support/PsyCoopDX", isDirectory: true)
    }

    static var currentTag: String {
        "v" + ((Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String) ?? "0.0.0")
    }

    static let defaultPsyNetDirectory = "2.31.227.157:27779"

    /// True when Discord started the app for a Join
    static func isDiscordLaunch(_ arguments: [String]) -> Bool {
        arguments.dropFirst().contains { DiscordJoin.isDiscordLaunchArg($0) }
    }

    /// `--join X`, `--join=X` or a bare psycoop:// link in the arguments
    static func joinArgument(_ arguments: [String]) -> String? {
        let args = Array(arguments.dropFirst())
        for (i, a) in args.enumerated() {
            if a == "--join", i + 1 < args.count { return args[i + 1] }
            if a.hasPrefix("--join=") { return String(a.dropFirst(7)) }
            if a.lowercased().hasPrefix("psycoop://") { return a }
        }
        return nil
    }

    /// psycoop://menu just opens the multiplayer menu
    static func isMenuLink(_ link: String?) -> Bool {
        var text = (link ?? "").trimmingCharacters(in: .whitespacesAndNewlines).lowercased()
        while text.hasSuffix("/") { text.removeLast() }
        return text == "psycoop://menu"
    }

    /// The Psychonauts app named by `--game-dir X` or `--game-dir=X`: the app itself or its folder.
    /// Psychonauts Launcher passes the one chosen there.
    static func gameArgument(_ arguments: [String]) -> URL? {
        let args = Array(arguments.dropFirst())
        for (i, a) in args.enumerated() {
            var path = ""
            if a == "--game-dir", i + 1 < args.count { path = args[i + 1] }
            if a.hasPrefix("--game-dir=") { path = String(a.dropFirst("--game-dir=".count)) }
            if path.isEmpty { continue }
            let url = URL(fileURLWithPath: path)
            return url.pathExtension.lowercased() == "app" ? url : url.appendingPathComponent("Psychonauts.app")
        }
        return nil
    }

    /// `--host FILE` or `--host=FILE`: host with a setup exported from Brain Tumbler
    static func hostArgument(_ arguments: [String]) -> URL? {
        let args = Array(arguments.dropFirst())
        for (i, a) in args.enumerated() {
            if a.hasPrefix("--host=") { return URL(fileURLWithPath: String(a.dropFirst("--host=".count))) }
            if a == "--host", i + 1 < args.count { return URL(fileURLWithPath: args[i + 1]) }
        }
        return nil
    }

    static var defaultServerFile: URL { settingsDir.appendingPathComponent("server.ini") }

    /// `--server`, `--server FILE` or `--server=FILE`: run a dedicated server (docs/dedicated-server.md)
    static func serverArgument(_ arguments: [String]) -> URL? {
        let args = Array(arguments.dropFirst())
        for (i, a) in args.enumerated() {
            if a.hasPrefix("--server=") { return URL(fileURLWithPath: String(a.dropFirst("--server=".count))) }
            if a == "--server" {
                return i + 1 < args.count && !args[i + 1].hasPrefix("-") ? URL(fileURLWithPath: args[i + 1]) : defaultServerFile
            }
        }
        return nil
    }

    /// The [server] settings the starter itself needs: game_dir and restart. The game reads the rest,
    /// and writes the file if it's missing (apply_server_file in src/core/config.h).
    static func readServerFile(_ url: URL) -> [String: String] {
        guard let text = try? String(contentsOf: url, encoding: .utf8) else { return [:] }
        var out: [String: String] = [:]
        var section = ""
        for raw in text.split(whereSeparator: \.isNewline) {
            let line = raw.trimmingCharacters(in: .whitespaces)
            if line.isEmpty || line.hasPrefix(";") || line.hasPrefix("#") { continue }
            if line.hasPrefix("[") { section = line.lowercased(); continue }
            guard section == "[server]", let eq = line.firstIndex(of: "=") else { continue }
            out[line[..<eq].trimmingCharacters(in: .whitespaces).lowercased()] =
                line[line.index(after: eq)...].trimmingCharacters(in: .whitespaces)
        }
        return out
    }

    static func startServer(appURL: URL, file: URL) -> Result<Process, Error> {
        var cfg = CoopLaunchConfig(mode: "host", playerName: "Server", dedicatedServer: true)
        cfg.serverFile = file.standardizedFileURL.path
        do {
            return .success(try GameLauncher.launch(appURL: appURL, config: cfg))
        } catch {
            return .failure(error)
        }
    }

    /// The invite Discord hands over when a friend pressed Join. Nil if none arrives in time.
    static func waitForDiscordInvite(_ seconds: Double = 15) -> String? {
        guard DiscordJoin.isValidAppId(DiscordJoin.appId) else { return nil }
        let box = Box<String>()
        let listener = DiscordJoin.Listener { invite in DispatchQueue.main.async { box.value = invite } }
        listener.start()
        let deadline = Date().addingTimeInterval(seconds)
        while box.value == nil && Date() < deadline {
            RunLoop.main.run(until: Date().addingTimeInterval(0.05))
        }
        listener.stop()
        return box.value
    }

    static func readIni(_ url: URL) -> [String: String] {
        guard let text = try? String(contentsOf: url, encoding: .utf8) else { return [:] }
        var out: [String: String] = [:]
        for raw in text.split(whereSeparator: \.isNewline) {
            let line = raw.trimmingCharacters(in: .whitespaces)
            guard !line.isEmpty, !line.hasPrefix("#"), let eq = line.firstIndex(of: "=") else { continue }
            out[line[..<eq].trimmingCharacters(in: .whitespaces)] = line[line.index(after: eq)...].trimmingCharacters(in: .whitespaces)
        }
        return out
    }

    static func clean(_ text: String) -> String {
        String(text.unicodeScalars.filter { $0.value >= 32 && $0 != "=" && $0 != "#" }.prefix(120).map(Character.init))
            .trimmingCharacters(in: .whitespaces)
    }

    /// The game shows what happened with updates from this file
    static func writeStatus(current: String, latest: String, state: String, message: String = "") {
        let text = "# Written by PsyCoopDX when it starts the game\n" +
            "current = \(clean(current))\nlatest = \(clean(latest))\nstate = \(clean(state))\nmessage = \(clean(message))\n"
        try? FileManager.default.createDirectory(at: settingsDir, withIntermediateDirectories: true)
        try? text.write(to: settingsDir.appendingPathComponent("update-status.ini"), atomically: true, encoding: .utf8)
    }

    final class Box<T>: @unchecked Sendable {
        var value: T?
    }

    /// Runs an async job and waits for it, turning the main run loop, since no app is running yet.
    /// Nil when it took longer than `seconds`.
    static func wait<T>(_ seconds: Double, _ job: @escaping @Sendable () async throws -> T) -> Result<T, Error>? {
        let box = Box<Result<T, Error>>()
        Task.detached {
            let result: Result<T, Error>
            do { result = .success(try await job()) } catch { result = .failure(error) }
            await MainActor.run { box.value = result }
        }
        let deadline = Date().addingTimeInterval(seconds)
        while box.value == nil && Date() < deadline {
            RunLoop.main.run(until: Date().addingTimeInterval(0.05))
        }
        return box.value
    }

    /// Whether this copy is the one inside Brain Tumbler.app
    static var isPartOfBrainTumbler: Bool {
        Bundle.main.bundleURL.deletingLastPathComponent().path.hasSuffix(".app/Contents/Helpers")
    }

    /// The in-game menu would otherwise offer an update that an older, separate PsyCoopDX found
    static func forgetUpdateStatus() {
        try? FileManager.default.removeItem(at: settingsDir.appendingPathComponent("update-status.ini"))
    }

    /// Checks for an update, and installs it only when the player asked for that version in the
    /// game. True when the updated app has been started, so this copy should exit.
    static func updateIfWanted() -> Bool {
        let current = currentTag
        let before = readIni(settingsDir.appendingPathComponent("update-status.ini"))
        let previous = before["current"] ?? ""
        let justUpdated = !previous.isEmpty && Updates.isOutdated(current: previous, latest: current)
        let choices = readIni(settingsDir.appendingPathComponent("in-game-menu.ini"))
        let asked = choices["install_update"] ?? ""

        guard let checked = wait(10, { try await Updates.check(currentTag: current) }) else {
            writeStatus(current: current, latest: "", state: "failed", message: "Couldn't reach GitHub to check for updates.")
            return false
        }
        guard case .success(let found) = checked else {
            writeStatus(current: current, latest: "", state: justUpdated ? "installed" : "failed",
                        message: justUpdated ? "" : "Couldn't check for updates.")
            return false
        }
        guard let update = found else {
            writeStatus(current: current, latest: "", state: justUpdated ? "installed" : "up_to_date")
            return false
        }
        guard asked == update.tag else {
            writeStatus(current: current, latest: update.tag, state: "available")
            return false
        }
        writeStatus(current: current, latest: update.tag, state: "installing")
        switch wait(600, { try await Updates.downloadAndInstallDMG(update, terminateWhenDone: false) }) {
        case .success(true)?:
            return true
        case .success(false)?:
            writeStatus(current: current, latest: update.tag, state: "available",
                        message: "Move PsyCoopDX to Applications to update it automatically.")
        case .failure(let error)?:
            writeStatus(current: current, latest: update.tag, state: "failed",
                        message: "Couldn't install \(update.tag): \(error.localizedDescription)")
        case nil:
            writeStatus(current: current, latest: update.tag, state: "failed", message: "The update took too long.")
        }
        return false
    }

    /// Starts the game on its menu with the settings the old launcher saved, so its players keep
    /// their name, character and server. `join` is an invite or psycoop:// link the game joins once
    /// the menu loads. Returns the running game process, or why it couldn't start.
    static func startGame(appURL: URL, join: String?, host: URL?, checkedUpdates: Bool) -> Result<Process, Error> {
        let d = UserDefaults.standard
        let name = (d.string(forKey: "psycoop.hostName") ?? "").trimmingCharacters(in: .whitespacesAndNewlines)
        let port = UInt16(d.string(forKey: "psycoop.hostPort") ?? "") ?? 27777
        var server = (d.string(forKey: "psycoop.relayServer") ?? "").trimmingCharacters(in: .whitespacesAndNewlines)
        if server.isEmpty {
            if case .success(let found)? = wait(6, { try await discoverDirectory() }) { server = found }
        }
        // Names other players see go through the same checks as the old launcher's: they must fit, show,
        // and not hold blocked words. A saved one that fails is left out (Raz, or no room name).
        let filter = CommunityWordFilter()
        func publicText(_ raw: String, limit: Int) -> String? {
            guard CommunityWordFilter.validPublicName(raw, limit: limit) else { return nil }
            return raw.isEmpty || !filter.containsBlocked(raw) ? raw : nil
        }
        let shownName = publicText(name, limit: 32) ?? ""
        let roomName = publicText(d.string(forKey: "psycoop.serverName") ?? "", limit: 48) ?? ""
        let relay = NetworkUtils.parseHostPort(server, defaultPort: 27779)
            ?? NetworkUtils.parseHostPort(defaultPsyNetDirectory, defaultPort: 27779)
        var cfg = CoopLaunchConfig(
            mode: "menu",
            port: port > 0 ? port : 27777,
            playerName: shownName.isEmpty ? "Raz" : shownName,
            character: d.string(forKey: "psycoop.hostChar") ?? "raz",
            gamemode: d.string(forKey: "psycoop.gamemode") ?? "freeroam",
            relayHost: relay?.host ?? "",
            relayPort: relay?.port ?? 27779,
            serverName: roomName,
            showRadar: (d.object(forKey: "psycoop.showRadar") as? Bool) ?? true,
            compactHud: d.bool(forKey: "psycoop.compactHud")
        )
        cfg.checkedUpdates = checkedUpdates
        cfg.relayOnly = (d.object(forKey: "psycoop.relayOnly") as? Bool) ?? true
        cfg.publicListing = (d.object(forKey: "psycoop.publicListing") as? Bool) ?? true
        cfg.playOnline = d.string(forKey: "psycoop.hostConnMode") != "lan" // the old Host page's Online or LAN
        // Everything else the old launcher saved, so its settings carry over until the menu saves its own.
        // A setting it never saved keeps the game's default.
        func flag(_ key: String, _ apply: (Bool) -> Void) {
            if let v = d.object(forKey: "psycoop." + key) as? Bool { apply(v) }
        }
        func number(_ key: String, _ apply: (Int) -> Void) {
            if d.object(forKey: "psycoop." + key) != nil, d.integer(forKey: "psycoop." + key) > 0 {
                apply(d.integer(forKey: "psycoop." + key))
            }
        }
        func text(_ key: String, _ apply: (String) -> Void) {
            if let v = d.string(forKey: "psycoop." + key), !v.isEmpty { apply(v) }
        }
        flag("keepCutscenes") { cfg.keepCutscenes = $0 }
        flag("unlockAllPowers") { cfg.unlockAllPowers = $0 }
        flag("unlockAllItems") { cfg.unlockAllItems = $0 }
        flag("showStoryIntro") { cfg.showStoryIntro = $0 }
        flag("freeRoamOverride") { cfg.freeRoamOverride = $0 }
        flag("caughtJoinSeekers") { cfg.caughtJoinSeekers = $0 }
        flag("playerCollision") { cfg.playerCollision = $0 }
        flag("friendlyFire") { cfg.friendlyFire = $0 }
        flag("oneHitKo") { cfg.oneHitKo = $0 }
        flag("enemiesAttack") { cfg.enemiesAttack = $0 }
        flag("attackPassiveAnimals") { cfg.attackPassiveAnimals = $0 }
        flag("peacefulAggressiveAnimals") { cfg.peacefulAggressiveAnimals = $0 }
        flag("coopRevive") { cfg.coopRevive = $0 }
        flag("sharedHealing") { cfg.sharedHealing = $0 }
        number("hideTimeSec") { cfg.hideTimeSec = $0 }
        number("roundTimeSec") { cfg.roundTimeSec = $0 }
        number("initialSeekers") { cfg.initialSeekers = $0 }
        number("tagShieldSec") { cfg.tagShieldSec = $0 }
        number("scoreGoal") { cfg.scoreGoal = $0 }
        number("enemyDamagePct") { cfg.enemyDamagePct = $0 }
        number("enemyHealthPct") { cfg.enemyHealthPct = $0 }
        number("enemySpeedPct") { cfg.enemySpeedPct = $0 }
        number("gravityPct") { cfg.gravityPct = $0 }
        number("playerSpeedPct") { cfg.playerSpeedPct = $0 }
        number("playerScalePct") { cfg.playerScalePct = $0 }
        text("startLevel") { cfg.startLevel = $0 }
        text("seekerStartMap") { cfg.seekerStartMap = $0 }
        text("coopSaveSlot") { cfg.coopSaveSlot = $0 }
        cfg.joinInvite = join ?? ""
        cfg.hostFile = host?.standardizedFileURL.path ?? ""
        do {
            return .success(try GameLauncher.launch(appURL: appURL, config: cfg))
        } catch {
            return .failure(error)
        }
    }

    /// Starts the locally built Apple Silicon static recompilation using the user's read-only
    /// Windows game folder and a dedicated macOS save folder.
    static func startRecompGame(windowsGameDir: URL) -> Result<Process, Error> {
        let bin = RecompEngine.cachedBinaryURL()
        let saves = RecompEngine.saveDirURL()
        do {
            try FileManager.default.createDirectory(at: saves, withIntermediateDirectories: true)
            let proc = Process()
            proc.executableURL = bin
            proc.arguments = RecompEngine.launchArguments(gameDir: windowsGameDir, saveDir: saves)
            try proc.run()
            return .success(proc)
        } catch {
            return .failure(error)
        }
    }

    /// The community's PsyNet directory, as the old launcher found it
    static func discoverDirectory() async throws -> String {
        let env = (ProcessInfo.processInfo.environment["PSYCOOP_DIRECTORY"] ?? "").trimmingCharacters(in: .whitespacesAndNewlines)
        if !env.isEmpty { return env }
        var request = URLRequest(url: URL(string: "https://raw.githubusercontent.com/coreydwillis/brain-tumbler/main/deploy/psynet.txt")!)
        request.timeoutInterval = 5
        let (data, response) = try await URLSession.shared.data(for: request)
        guard (response as? HTTPURLResponse)?.statusCode == 200, data.count <= 264,
              let text = String(data: data, encoding: .ascii) else { return "" }
        let spec = text.trimmingCharacters(in: .whitespacesAndNewlines)
        return NetworkUtils.parseHostPort(spec, defaultPort: 27779) == nil ? "" : spec
    }
}
