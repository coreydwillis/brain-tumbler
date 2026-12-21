import AppKit
import Foundation
import LauncherCore

/// What the app does when it's opened without --launcher: install a verified update if the player
/// wants it, then start the game on its own multiplayer menu (docs/in-game-menu.md). Multiplayer
/// settings live in the game. The launcher window only opens for --launcher, for a join from
/// Discord or an invite, and when the game can't be started.
enum Starter {
    /// The folder the game keeps in-game-menu.ini in (src/core/menu_settings.h)
    static var settingsDir: URL {
        FileManager.default.homeDirectoryForCurrentUser
            .appendingPathComponent("Library/Application Support/PsyCoopDX", isDirectory: true)
    }

    static var currentTag: String {
        "v" + ((Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String) ?? "0.0.0")
    }

    static func wanted(_ arguments: [String]) -> Bool {
        for a in arguments.dropFirst() {
            if a == "--launcher" || a == "--join" || a.lowercased().hasPrefix("psycoop://") || DiscordJoin.isDiscordLaunchArg(a) {
                return false
            }
        }
        return true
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

    /// Installs an update when the player has automatic updates on, or asked for this version in
    /// the game. True when the updated app has been started, so this copy should exit.
    static func updateIfWanted() -> Bool {
        let current = currentTag
        let before = readIni(settingsDir.appendingPathComponent("update-status.ini"))
        let previous = before["current"] ?? ""
        let justUpdated = !previous.isEmpty && Updates.isOutdated(current: previous, latest: current)
        let choices = readIni(settingsDir.appendingPathComponent("in-game-menu.ini"))
        let automatic = choices["auto_update"] != "0"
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
        guard automatic || asked == update.tag else {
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

    /// Starts the game on its menu with the launcher's saved settings. Nil once the game is
    /// starting, otherwise why it couldn't.
    static func startGame() -> String? {
        let model = LauncherModel()
        let box = Box<String>()
        var finished = false
        model.launchFinished = { error in
            box.value = error ?? ""
            finished = true
        }
        model.hostAndLaunch(mode: "menu")
        let deadline = Date().addingTimeInterval(60)
        while !finished && Date() < deadline {
            RunLoop.main.run(until: Date().addingTimeInterval(0.05))
        }
        guard finished else { return "Psychonauts didn't start." }
        let error = box.value ?? ""
        return error.isEmpty ? nil : error
    }
}
