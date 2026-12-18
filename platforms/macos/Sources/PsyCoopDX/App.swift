import AppKit
import Combine
import LauncherCore
import SwiftUI
import UniformTypeIdentifiers

final class LauncherModel: ObservableObject {
    @Published var lanIP: String = NetworkUtils.detectLanIP()
    @Published var appPath: String = GameLauncher.defaultAppURL().path

    // Host tab
    @Published var hostName: String = "Raz"
    @Published var hostPort: String = "27777"
    @Published var hostCharacter: String = "raz"
    @Published var hostGamemode: String = "coop"
    @Published var skipIntro: Bool = true
    @Published var keepCutscenes: Bool = false
    @Published var startLevel: String = "CAMA"

    // Join tab
    @Published var joinCode: String = ""
    @Published var joinName: String = "Lili"
    @Published var joinCharacter: String = "lili"
    @Published var lanLobbies: [LanLobby] = []

    @Published var statusMessage: String = ""
    @Published var availableUpdate: ReleaseUpdate?
    @Published var isUpdating: Bool = false

    let currentTag: String = {
        let ver = (Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String) ?? "0.8.20"
        return "v\(ver)"
    }()

    private let scanner = LanLobbyScanner()
    private var timer: Timer?

    init() {
        scanner.start()
        timer = Timer.scheduledTimer(withTimeInterval: 1.0, repeats: true) { [weak self] _ in
            guard let self else { return }
            self.lanLobbies = self.scanner.poll()
        }
        checkForUpdates(silent: true)
    }

    deinit {
        timer?.invalidate()
        scanner.stop()
    }

    var currentInviteCode: String {
        let port = UInt16(hostPort.trimmingCharacters(in: .whitespaces)) ?? 27777
        return RoomCode.encode(ip: lanIP, port: port) ?? "\(lanIP):\(port)"
    }

    var isGameInstalled: Bool {
        let bin = URL(fileURLWithPath: appPath).appendingPathComponent("Contents/MacOS/Psychonauts").path
        return FileManager.default.isExecutableFile(atPath: bin)
    }

    func choosePsychonautsApp() {
        let panel = NSOpenPanel()
        panel.title = "Choose Psychonauts.app"
        panel.allowedContentTypes = [.applicationBundle]
        panel.allowsMultipleSelection = false
        panel.directoryURL = URL(fileURLWithPath: "/Applications")
        if panel.runModal() == .OK, let url = panel.url {
            appPath = url.path
            statusMessage = isGameInstalled
                ? "Selected \(url.lastPathComponent)"
                : "Selected app does not contain Contents/MacOS/Psychonauts."
        }
    }

    func installFromGogPkg() {
        let panel = NSOpenPanel()
        panel.title = "Choose GOG Psychonauts macOS Installer (.pkg)"
        panel.allowedContentTypes = [UTType(filenameExtension: "pkg") ?? .data]
        panel.allowsMultipleSelection = false
        panel.directoryURL = FileManager.default.urls(for: .downloadsDirectory, in: .userDomainMask).first
        if panel.runModal() == .OK, let url = panel.url {
            NSWorkspace.shared.open(url)
            statusMessage = "Opened \(url.lastPathComponent) in macOS Installer."
        }
    }

    func copyInviteCode() {
        NSPasteboard.general.clearContents()
        NSPasteboard.general.setString(currentInviteCode, forType: .string)
        statusMessage = "Copied invite code \(currentInviteCode) to clipboard!"
    }

    func checkForUpdates(silent: Bool = false) {
        if !silent { statusMessage = "Checking GitHub Releases for updates…" }
        Task {
            do {
                let upd = try await Updates.check(currentTag: currentTag)
                await MainActor.run {
                    self.availableUpdate = upd
                    if let upd {
                        self.statusMessage = "Update available: \(upd.tag)"
                    } else if !silent {
                        self.statusMessage = "psycoopdx is up to date (\(currentTag))."
                    }
                }
            } catch {
                if !silent {
                    await MainActor.run { self.statusMessage = "Update check failed: \(error.localizedDescription)" }
                }
            }
        }
    }

    func installAvailableUpdate() {
        guard let upd = availableUpdate, !isUpdating else { return }
        isUpdating = true
        statusMessage = "Downloading & installing \(upd.tag)…"
        Task {
            do {
                try await Updates.downloadAndInstallDMG(upd)
            } catch {
                await MainActor.run {
                    self.isUpdating = false
                    self.statusMessage = "Update failed: \(error.localizedDescription)"
                }
            }
        }
    }

    func openLogsFolder() {
        let logsDir = FileManager.default.homeDirectoryForCurrentUser
            .appendingPathComponent("Library/Logs", isDirectory: true)
        try? FileManager.default.createDirectory(at: logsDir, withIntermediateDirectories: true)
        NSWorkspace.shared.open(logsDir)
    }

    func openNetworkLog() {
        let logURL = FileManager.default.homeDirectoryForCurrentUser
            .appendingPathComponent("Library/Logs/psycoopdx.log")
        if !FileManager.default.fileExists(atPath: logURL.path) {
            try? "[psycoopdx] Log initialized. Launch Psychonauts to see live network events.\n"
                .write(to: logURL, atomically: true, encoding: .utf8)
        }
        NSWorkspace.shared.open(logURL)
    }

    func hostAndLaunch() {
        let port = UInt16(hostPort.trimmingCharacters(in: .whitespaces)) ?? 27777
        let cfg = CoopLaunchConfig(
            mode: "host",
            hostIP: "127.0.0.1",
            port: port,
            playerName: hostName.isEmpty ? "Raz" : hostName,
            character: hostCharacter,
            gamemode: hostGamemode,
            skipIntro: skipIntro,
            keepCutscenes: keepCutscenes,
            startLevel: startLevel
        )
        launch(cfg)
    }

    func joinByCode() {
        guard let decoded = RoomCode.decode(joinCode) else {
            statusMessage = "Enter a valid Invite Code (PSY-...) or IP:Port."
            return
        }
        join(ip: decoded.ip, port: decoded.port)
    }

    func join(ip: String, port: UInt16, level: String? = nil) {
        let targetLevel: String
        if let lvl = level, !lvl.isEmpty, lvl.uppercased() != "MENU", !lvl.uppercased().hasPrefix("ST") {
            targetLevel = lvl
        } else {
            targetLevel = startLevel
        }
        let cfg = CoopLaunchConfig(
            mode: "client",
            hostIP: ip,
            port: port,
            playerName: joinName.isEmpty ? "Lili" : joinName,
            character: joinCharacter,
            gamemode: "coop",
            skipIntro: skipIntro,
            keepCutscenes: keepCutscenes,
            startLevel: targetLevel
        )
        launch(cfg)
    }

    private func launch(_ cfg: CoopLaunchConfig) {
        do {
            try GameLauncher.launch(appURL: URL(fileURLWithPath: appPath), config: cfg)
            statusMessage = cfg.mode == "host"
                ? "Hosting on UDP \(cfg.port)! Psychonauts launched."
                : "Joining \(cfg.hostIP):\(cfg.port)! Psychonauts launched."
        } catch {
            statusMessage = error.localizedDescription
        }
    }
}

struct ContentView: View {
    @StateObject private var model = LauncherModel()

    var body: some View {
        VStack(spacing: 0) {
            if let upd = model.availableUpdate {
                HStack {
                    Image(systemName: "arrow.down.circle.fill").foregroundColor(.accentColor)
                    Text("Update available: \(upd.tag)")
                        .font(.callout.bold())
                    Spacer()
                    Button(model.isUpdating ? "Updating…" : "Install Update") {
                        model.installAvailableUpdate()
                    }
                    .buttonStyle(.borderedProminent)
                    .disabled(model.isUpdating)
                }
                .padding(.horizontal)
                .padding(.vertical, 8)
                .background(Color.accentColor.opacity(0.12))
                Divider()
            }

            TabView {
                hostTab
                    .tabItem { Label("Host Game", systemImage: "server.rack") }
                joinTab
                    .tabItem { Label("Join Game", systemImage: "network") }
                helpTab
                    .tabItem { Label("How to Play", systemImage: "questionmark.circle") }
            }
            .padding()

            Divider()
            HStack(spacing: 12) {
                Text(model.statusMessage.isEmpty ? "psycoopdx \(model.currentTag)" : model.statusMessage)
                    .font(.footnote)
                    .foregroundColor(.secondary)
                    .lineLimit(1)
                Spacer()
                Button("Open Logs") { model.openLogsFolder() }
                    .buttonStyle(.link)
                    .font(.footnote)
                Button("Check for Updates") { model.checkForUpdates(silent: false) }
                    .buttonStyle(.link)
                    .font(.footnote)
            }
            .padding(.vertical, 8)
            .padding(.horizontal)
        }
        .frame(minWidth: 520, minHeight: 540)
    }

    private var hostTab: some View {
        Form {
            Section("Shareable Invite Code") {
                HStack {
                    VStack(alignment: .leading, spacing: 2) {
                        Text(model.currentInviteCode)
                            .font(.system(.title3, design: .monospaced).bold())
                        Text("LAN Address: \(model.lanIP):\(model.hostPort)")
                            .font(.caption)
                            .foregroundColor(.secondary)
                    }
                    Spacer()
                    Button("Copy Code") { model.copyInviteCode() }
                }
            }

            Section("Host Settings") {
                TextField("Your Player Name", text: $model.hostName)
                TextField("UDP Port", text: $model.hostPort)
                Picker("Playable Character", selection: $model.hostCharacter) {
                    ForEach(PsyCoopCatalog.characters) { c in
                        Text(c.displayName).tag(c.id)
                    }
                }
                Picker("Gamemode", selection: $model.hostGamemode) {
                    ForEach(PsyCoopCatalog.gamemodes) { m in
                        Text(m.displayName).tag(m.id)
                    }
                }
                Toggle("Start Directly in World (Skip Opening Menus)", isOn: $model.skipIntro)
                Toggle("Story Co-op (Keep All Cutscenes)", isOn: $model.keepCutscenes)
                if model.skipIntro {
                    Picker("Starting World", selection: $model.startLevel) {
                        ForEach(PsyCoopCatalog.startLevels) { lvl in
                            Text(lvl.displayName).tag(lvl.id)
                        }
                    }
                }
            }

            Section("Psychonauts Installation") {
                HStack {
                    Image(systemName: model.isGameInstalled ? "checkmark.circle.fill" : "exclamationmark.triangle.fill")
                        .foregroundColor(model.isGameInstalled ? .green : .orange)
                    VStack(alignment: .leading, spacing: 2) {
                        Text(model.isGameInstalled ? "Psychonauts.app Ready" : "Psychonauts.app Not Found")
                            .font(.headline)
                        Text(model.appPath)
                            .font(.caption)
                            .foregroundColor(.secondary)
                    }
                    Spacer()
                    Button("Choose…") { model.choosePsychonautsApp() }
                    if !model.isGameInstalled {
                        Button("Install .pkg…") { model.installFromGogPkg() }
                    }
                }
            }

            Section {
                HStack {
                    Button("Host & Launch Psychonauts") { model.hostAndLaunch() }
                        .buttonStyle(.borderedProminent)
                        .controlSize(.large)
                    Spacer()
                    Button("Open Network Log") { model.openNetworkLog() }
                }
            }
        }
        .formStyle(.grouped)
    }

    private var joinTab: some View {
        Form {
            Section("Live LAN Lobbies") {
                if model.lanLobbies.isEmpty {
                    Text("Scanning for LAN lobbies on UDP 27778…")
                        .foregroundColor(.secondary)
                } else {
                    ForEach(model.lanLobbies) { lobby in
                        HStack {
                            VStack(alignment: .leading, spacing: 2) {
                                Text("\(lobby.hostName)'s Lobby (\(lobby.gamemode))")
                                    .font(.headline)
                                Text("\(lobby.hostIP):\(lobby.gamePort) • \(lobby.playerCount)/\(lobby.maxPlayers) players • Level: \(lobby.hostLevel)")
                                    .font(.caption)
                                    .foregroundColor(.secondary)
                            }
                            Spacer()
                            Button("Join") { model.join(ip: lobby.hostIP, port: lobby.gamePort, level: lobby.hostLevel) }
                                .buttonStyle(.borderedProminent)
                        }
                    }
                }
            }

            Section("Join by Invite Code or IP") {
                TextField("Invite Code (PSY-...) or IP:Port", text: $model.joinCode)
                TextField("Your Player Name", text: $model.joinName)
                Picker("Playable Character", selection: $model.joinCharacter) {
                    ForEach(PsyCoopCatalog.characters) { c in
                        Text(c.displayName).tag(c.id)
                    }
                }
                Button("Join & Launch Psychonauts") { model.joinByCode() }
                    .buttonStyle(.borderedProminent)
                    .controlSize(.large)
            }
        }
        .formStyle(.grouped)
    }

    private var helpTab: some View {
        Form {
            Section("Quick Start") {
                LabeledContent("1. Same Wi-Fi / LAN") {
                    Text("Host clicks Host & Launch. Friends open Join Game and click the lobby that appears.")
                }
                LabeledContent("2. Online With Friends") {
                    Text("Use Tailscale on both Macs/PCs, copy the Invite Code, and paste it in Join Game.")
                }
                LabeledContent("3. Crossplay") {
                    Text("Native macOS plays directly with Native Linux (Flatpak / Nebula GOG) and Windows.")
                }
                LabeledContent("4. Chat Commands") {
                    Text("/char <name> • /hidestart [CASA|MMI1] • /mode <coop|hide_and_seek|tag> • /warp <LEVEL>")
                        .font(.caption.monospaced())
                }
            }
        }
        .formStyle(.grouped)
    }
}

@main
struct PsyCoopDXApp: App {
    var body: some Scene {
        WindowGroup {
            ContentView()
        }
        .windowResizability(.contentSize)
    }
}
