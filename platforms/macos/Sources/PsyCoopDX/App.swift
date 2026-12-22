import AppKit
import Foundation
import LauncherCore
import UniformTypeIdentifiers

/// PsyCoopDX on macOS has no window of its own. It installs an update if the player wants one, then
/// starts Psychonauts on its multiplayer menu, where hosting, joining and every setting live
/// (docs/in-game-menu.md). docs/launcher-to-game.md lists where the old launcher's options went.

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

        // An update reopens PsyCoopDX without the link, so a start that joins a room (or came from
        // Discord, even if its invite never arrived) or names a game skips it this time. The next plain start
        // installs it.
        let checkUpdates = join == nil && !discordLaunch && chosenGame == nil
        if checkUpdates && Starter.updateIfWanted() { exit(0) }
        guard let appURL = gameApp(chosen: chosenGame) else { exit(1) }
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

    /// The Psychonauts app the old launcher used, or the usual one. Asks for it when it isn't there.
    static func gameApp(chosen: URL? = nil) -> URL? {
        if let chosen, isGame(chosen) { return chosen }
        let saved = UserDefaults.standard.string(forKey: "psycoop.appPath") ?? ""
        let url = saved.isEmpty ? GameLauncher.defaultAppURL() : URL(fileURLWithPath: saved)
        if isGame(url) { return url }
        NSApp.activate(ignoringOtherApps: true)
        let ask = NSAlert()
        ask.messageText = "Where is Psychonauts?"
        ask.informativeText = "PsyCoopDX couldn't find the Psychonauts app. Choose it to play."
        ask.addButton(withTitle: "Choose App")
        ask.addButton(withTitle: "Cancel")
        guard ask.runModal() == .alertFirstButtonReturn else { return nil }
        let panel = NSOpenPanel()
        panel.title = "Choose Psychonauts"
        panel.canChooseFiles = true
        panel.canChooseDirectories = false
        panel.allowedContentTypes = [.application]
        panel.directoryURL = URL(fileURLWithPath: "/Applications")
        guard panel.runModal() == .OK, let picked = panel.url else { return nil }
        guard isGame(picked) else {
            alert("That isn't Psychonauts", "Choose Psychonauts.app from GOG.")
            return nil
        }
        UserDefaults.standard.set(picked.path, forKey: "psycoop.appPath")
        return picked
    }

    static func gameIsRunning() -> Bool {
        NSWorkspace.shared.runningApplications.contains { $0.executableURL?.lastPathComponent == "Psychonauts" }
    }

    static func isGame(_ url: URL) -> Bool {
        FileManager.default.isExecutableFile(atPath: url.appendingPathComponent("Contents/MacOS/Psychonauts").path)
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
