import AppKit
import Foundation
import LauncherCore

/// PsyCoopDX on macOS has no window of its own, except to ask where the game is (GameSetup). It
/// installs an update if the player wants one, then starts Psychonauts on its multiplayer menu, where
/// hosting, joining and every setting live (docs/in-game-menu.md). docs/launcher-to-game.md lists where
/// the old launcher's options went.

/// macOS hands a psycoop:// or Discord link that opened the app over as an Apple event
final class LinkCatcher: NSObject {
    var link: String?
    var onLiveLink: ((String) -> Void)?

    @objc func handle(_ event: NSAppleEventDescriptor, withReplyEvent reply: NSAppleEventDescriptor) {
        guard let url = event.paramDescriptor(forKeyword: keyDirectObject)?.stringValue else { return }
        if let onLiveLink {
            onLiveLink(url)
        } else {
            link = url
        }
    }
}

@main
enum PsyCoopDXMain {
    static func main() {
        let app = NSApplication.shared
        app.setActivationPolicy(.accessory)
        let catcher = LinkCatcher()
        NSAppleEventManager.shared().setEventHandler(
            catcher, andSelector: #selector(LinkCatcher.handle(_:withReplyEvent:)),
            forEventClass: AEEventClass(kInternetEventClass), andEventID: AEEventID(kAEGetURL))
        app.finishLaunching()
        // The link event, if any, comes right after launch
        let deadline = Date().addingTimeInterval(0.5)
        while catcher.link == nil && Date() < deadline {
            if let event = app.nextEvent(matching: .any, until: Date().addingTimeInterval(0.05),
                                         inMode: .default, dequeue: true) {
                app.sendEvent(event)
            }
        }

        let args = CommandLine.arguments
        if let file = Starter.serverArgument(args) { runServer(file, chosen: Starter.gameArgument(args)) }
        var join = Starter.joinArgument(args)
        var discordLaunch = Starter.isDiscordLaunch(args)
        if let link = catcher.link {
            if DiscordJoin.isDiscordLaunchArg(link) { discordLaunch = true } else if join == nil { join = link }
        }
        if Starter.isMenuLink(join) { join = nil }
        let host = Starter.hostArgument(args)
        if host != nil {
            join = nil
            if gameIsRunning() {
                alert("Psychonauts is already running", "Close it before you host a new game.")
                exit(1)
            }
        }
        let chosenGame = Starter.gameArgument(args)
        // Discord starts PsyCoopDX through this when a friend presses Join
        _ = DiscordJoin.registerLaunchHandler()
        if discordLaunch && join == nil { join = Starter.waitForDiscordInvite() }

        // No invite came, and a running game hears about the Join from Discord itself
        if discordLaunch && join == nil && gameIsRunning() { exit(0) }
        if let invite = join, gameIsRunning() {
            if JoinRequest.give(invite, folder: Starter.settingsDir) { exit(0) }
            alert("Psychonauts is already running",
                  "It didn't take the invite. Close the game, then open the invite again.")
            exit(1)
        }

        // Holding Option while opening PsyCoopDX asks again, like --choose-game
        let optionHeld = join == nil && !discordLaunch && NSEvent.modifierFlags.contains(.option)
        guard let selection = gameSelection(chosen: chosenGame, ask: optionHeld || args.contains("--choose-game")) else { exit(1) }

        // An update reopens PsyCoopDX without the link, so a start that joins a room (or came from
        // Discord, even if its invite never arrived) or names a game skips it this time. The next plain start
        // installs it.
        // Inside Brain Tumbler, Brain Tumbler's own updates include multiplayer.
        let bundled = Starter.isPartOfBrainTumbler
        if bundled { Starter.forgetUpdateStatus() }
        let checkUpdates = !bundled && join == nil && host == nil && !discordLaunch && chosenGame == nil
        if checkUpdates && Starter.updateIfWanted() { exit(0) }
        let launched: Result<Process, Error> = {
            switch selection.engine {
            case .native:
                return Starter.startGame(appURL: selection.url, join: join, host: host, checkedUpdates: checkUpdates)
            case .recomp where host != nil:
                return .failure(NSError(domain: "PsyCoopDX", code: 1, userInfo: [NSLocalizedDescriptionKey:
                    "Hosting needs the macOS version of the game. Choose it in Brain Tumbler."]))
            case .recomp:
                return Starter.startRecompGame(windowsGameDir: selection.url)
            }
        }()
        switch launched {
        case .failure(let error):
            alert("Couldn't start Psychonauts", error.localizedDescription)
            exit(1)
        case .success(let gameProcess):
            // Keep this accessory starter alive until Psychonauts exits. Under LaunchServices,
            // exiting immediately causes launchd to SIGKILL child processes in this app's job.
            catcher.onLiveLink = { liveLink in
                guard !DiscordJoin.isDiscordLaunchArg(liveLink), !Starter.isMenuLink(liveLink) else { return }
                DispatchQueue.global(qos: .userInitiated).async {
                    if !JoinRequest.give(liveLink, folder: Starter.settingsDir) {
                        DispatchQueue.main.async {
                            alert("Psychonauts is already running",
                                  "It didn't take the invite. Close the game, then open the invite again.")
                        }
                    }
                }
            }
            gameProcess.terminationHandler = { _ in
                DispatchQueue.main.async {
                    NSApplication.shared.terminate(nil)
                }
            }
            if !gameProcess.isRunning {
                exit(0)
            }
            withExtendedLifetime(catcher) {
                app.run()
            }
            exit(0)
        }
    }

    /// Runs the game as a dedicated server until it's closed, and starts it again after a crash
    static func runServer(_ file: URL, chosen: URL?) -> Never {
        if gameIsRunning() {
            alert("Psychonauts is already running", "Close it before you start a dedicated server.")
            exit(1)
        }
        let settings = Starter.readServerFile(file)
        let folder = ((settings["game_dir"] ?? "") as NSString).expandingTildeInPath
        let named = folder.isEmpty ? nil : Starter.gameArgument(["", "--game-dir", folder])
        let saved = UserDefaults.standard.string(forKey: "psycoop.appPath") ?? ""
        guard let game = GameFinder.known(given: chosen ?? named, saved: saved) else {
            alert("Psychonauts wasn't found", "Open Brain Tumbler once and choose the macOS version of the game, or add --game-dir.")
            exit(1)
        }
        let restarts = !["no", "false", "off", "0"].contains((settings["restart"] ?? "").lowercased())
        var wait = 5.0
        while true {
            let started = Date()
            switch Starter.startServer(appURL: game, file: file) {
            case .failure(let error):
                alert("Couldn't run the dedicated server", error.localizedDescription)
                exit(1)
            case .success(let process):
                process.waitUntilExit()
                if process.terminationStatus == 0 || !restarts { exit(0) }
            }
            if Date().timeIntervalSince(started) > 600 { wait = 5 }
            RunLoop.main.run(until: Date().addingTimeInterval(wait))
            wait = min(wait * 2, 120)
        }
    }

    /// The Psychonauts copy and engine (native macOS app or Apple Silicon recomp) to start.
    /// Asks when it isn't known, or when `ask` is set, and remembers the answer.
    static func gameSelection(chosen: URL?, ask: Bool) -> GameSelection? {
        let defaults = UserDefaults.standard
        let savedEngine = GameEngineKind(rawValue: defaults.string(forKey: "psycoop.engineKind") ?? "") ?? .native
        let knownNative = GameFinder.known(given: chosen, saved: defaults.string(forKey: "psycoop.appPath") ?? "")
        let savedWinPath = defaults.string(forKey: "psycoop.windowsGameDir") ?? ""
        let knownWin = savedWinPath.isEmpty ? nil : URL(fileURLWithPath: savedWinPath)

        if !ask {
            if let explicitNative = chosen.flatMap({ GameFinder.copy(at: $0)?.url }) {
                return GameSelection(engine: .native, url: explicitNative)
            }
            if savedEngine == .recomp, let win = knownWin,
               RecompEngine.readiness(windowsGameDir: win).canLaunch {
                return GameSelection(engine: .recomp, url: win)
            }
            if savedEngine == .native, let native = knownNative {
                return GameSelection(engine: .native, url: native)
            }
        }
        guard let picked = MainActor.assumeIsolated({
            GameSetup.choose(currentEngine: savedEngine, currentNative: knownNative, currentWindowsDir: knownWin)
        }) else { return nil }
        defaults.set(picked.engine.rawValue, forKey: "psycoop.engineKind")
        switch picked.engine {
        case .native:
            defaults.set(picked.url.path, forKey: "psycoop.appPath")
        case .recomp:
            defaults.set(picked.url.path, forKey: "psycoop.windowsGameDir")
        }
        return picked
    }

    static func gameIsRunning() -> Bool {
        NSWorkspace.shared.runningApplications.contains {
            $0.executableURL?.lastPathComponent.lowercased() == "psychonauts"
        }
    }

    static func alert(_ title: String, _ text: String) {
        NSApp.activate(ignoringOtherApps: true)
        let a = NSAlert()
        a.alertStyle = .warning
        a.messageText = title
        a.informativeText = text
        a.addButton(withTitle: "OK")
        a.runModal()
    }
}
