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
        var join = Starter.joinArgument(args)
        var discordLaunch = Starter.isDiscordLaunch(args)
        if let link = catcher.link {
            if DiscordJoin.isDiscordLaunchArg(link) { discordLaunch = true } else if join == nil { join = link }
        }
        if Starter.isMenuLink(join) { join = nil }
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
        guard let appURL = gameApp(chosen: chosenGame, ask: optionHeld || args.contains("--choose-game")) else { exit(1) }

        // An update reopens PsyCoopDX without the link, so a start that joins a room (or came from
        // Discord, even if its invite never arrived) or names a game skips it this time. The next plain start
        // installs it.
        let checkUpdates = join == nil && !discordLaunch && chosenGame == nil
        if checkUpdates && Starter.updateIfWanted() { exit(0) }
        switch Starter.startGame(appURL: appURL, join: join, checkedUpdates: checkUpdates) {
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

    /// The Psychonauts app to start. Asks when it isn't known, or when `ask` is set, and remembers the
    /// answer. Nil when the player closed the setup window without choosing.
    static func gameApp(chosen: URL?, ask: Bool) -> URL? {
        let defaults = UserDefaults.standard
        let known = GameFinder.known(given: chosen, saved: defaults.string(forKey: "psycoop.appPath") ?? "")
        if let known, !ask { return known }
        guard let picked = MainActor.assumeIsolated({ GameSetup.choose(current: known) }) else { return nil }
        defaults.set(picked.path, forKey: "psycoop.appPath")
        return picked
    }

    static func gameIsRunning() -> Bool {
        NSWorkspace.shared.runningApplications.contains { $0.executableURL?.lastPathComponent == "Psychonauts" }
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
