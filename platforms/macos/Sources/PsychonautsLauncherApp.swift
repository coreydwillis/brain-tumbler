import SwiftUI

struct DisplaySettingsData: Codable {
    var screen_width: Int = 1920
    var screen_height: Int = 1080
    var fullscreen: Bool = true
    var vsync: Bool = false
    var fsaa: Bool = true
    var fsfx: Bool = true
    var advanced_shading: Bool = true
    var shadows: Bool = true
    var gamma_correction: Double = 1.0
}

struct ModernizationFixesData: Codable {
    var uninvert_camera: Bool = true
    var disable_smart_camera: Bool = false
    var fix_controller_spin: Bool = true
    var macos_disable_retina_hidpi: Bool = true
    var macos_disable_steam_overlay: Bool = true
}

struct LauncherConfigData: Decodable {
    let game_dir: String?
    let extra_args: String?
}

struct LoadPayload: Decodable {
    let settings: DisplaySettingsData
    let fixes: ModernizationFixesData?
    let config: LauncherConfigData
    let ini_path: String
    let valid_game: Bool
    let profiles_found: Int?
}

struct SaveResult: Decodable {
    let ini_path: String
    let valid_game: Bool
    let profiles_patched: Int?
    let profiles_found: Int?
}

struct UpdateInfo: Codable {
    let available: Bool
    let tag: String?
    let title: String?
    let notes: String?
    let html_url: String?
    let asset_name: String?
    let asset_url: String?
    let prerelease: Bool?
    let can_self_install: Bool?
}

struct InstallUpdateResult: Decodable {
    let message: String
    let tag: String
}

private struct Envelope<T: Decodable>: Decodable {
    let ok: Bool
    let data: T?
    let error: String?
}

final class Bridge {
    static let shared = Bridge()

    private var corePath: String {
        if let res = Bundle.main.resourcePath {
            let bundled = (res as NSString).appendingPathComponent("core")
            if FileManager.default.fileExists(atPath: bundled) { return bundled }
        }
        return URL(fileURLWithPath: FileManager.default.currentDirectoryPath)
            .deletingLastPathComponent().deletingLastPathComponent().path
    }

    func run<T: Decodable>(_ args: [String], as type: T.Type) throws -> T {
        let proc = Process()
        proc.executableURL = URL(fileURLWithPath: "/usr/bin/env")
        proc.arguments = ["python3", "-m", "psychonauts_launcher.core.cli_bridge"] + args
        var env = ProcessInfo.processInfo.environment
        env["PYTHONPATH"] = corePath
        env["PYTHONDONTWRITEBYTECODE"] = "1"
        if Bundle.main.bundlePath.hasSuffix(".app") {
            env["PSYCHONAUTS_LAUNCHER_APP_BUNDLE"] = Bundle.main.bundlePath
        }
        proc.environment = env
        let pipe = Pipe()
        proc.standardOutput = pipe
        proc.standardError = pipe
        try proc.run()
        proc.waitUntilExit()
        let data = pipe.fileHandleForReading.readDataToEndOfFile()
        let decoded = try JSONDecoder().decode(Envelope<T>.self, from: data)
        if decoded.ok, let val = decoded.data { return val }
        throw NSError(domain: "PsychonautsBridge", code: 1, userInfo: [NSLocalizedDescriptionKey: decoded.error ?? "Bridge error"])
    }
}

struct ContentView: View {
    @State private var s = DisplaySettingsData()
    @State private var fixes = ModernizationFixesData()
    @State private var gameDir = ""
    @State private var extraArgs = ""
    @State private var iniPath = ""
    @State private var profilesFound = 0
    @State private var status = ""
    @State private var availableUpdate: UpdateInfo?
    @State private var isUpdating = false

    var body: some View {
        Form {
            if let upd = availableUpdate, upd.available, let tag = upd.tag {
                Section("Update Available") {
                    HStack {
                        Text("Psychonauts Launcher \(tag) is available.")
                        Spacer()
                        if upd.can_self_install == true {
                            Button(isUpdating ? "Updating…" : "Install Update") {
                                installUpdate(upd)
                            }
                            .disabled(isUpdating)
                            .buttonStyle(.borderedProminent)
                        } else if let urlStr = upd.html_url, let url = URL(string: urlStr) {
                            Link("View Release", destination: url)
                        }
                    }
                }
            }
            Section("Display") {
                HStack {
                    Text("Width")
                    TextField("Width", value: $s.screen_width, format: .number).frame(width: 90)
                    Text("Height")
                    TextField("Height", value: $s.screen_height, format: .number).frame(width: 90)
                }
                Toggle("Fullscreen", isOn: $s.fullscreen)
                Toggle("Vertical Sync (VSync — disable to fix mouse lag)", isOn: $s.vsync)
                Slider(value: $s.gamma_correction, in: 0.5...2.0, step: 0.05) {
                    Text(String(format: "Gamma (%.2f)", s.gamma_correction))
                }
            }
            Section("Graphics Quality") {
                Toggle("Shadows", isOn: $s.shadows)
                Toggle("Anti-Aliasing (FSAA)", isOn: $s.fsaa)
                Toggle("Full-Screen Effects (FSFX)", isOn: $s.fsfx)
                Toggle("Advanced Shading", isOn: $s.advanced_shading)
            }
            Section("Modernization Fixes") {
                Toggle("Modern Camera Controls (Disable Inverted Camera)", isOn: $fixes.uninvert_camera)
                Toggle("Fix Modern Controller Camera Spin", isOn: $fixes.fix_controller_spin)
                Toggle("Disable Auto-Centering Smart Camera", isOn: $fixes.disable_smart_camera)
                if profilesFound > 0 {
                    Text("Detected \(profilesFound) saved profile(s) — fixes apply on Save & Play.")
                        .font(.caption).foregroundStyle(.secondary)
                }
            }
            Section("macOS Compatibility") {
                Toggle("Disable Retina HiDPI Scaling (Fixes Fullscreen & Mouse Offset)", isOn: $fixes.macos_disable_retina_hidpi)
                Toggle("Disable Steam Overlay Injection (Prevents Startup Crashes)", isOn: $fixes.macos_disable_steam_overlay)
            }
            Section("Game") {
                TextField("Psychonauts Folder or .app", text: $gameDir)
                TextField("Extra Launch Arguments", text: $extraArgs)
                if !iniPath.isEmpty {
                    Text("Settings: \(iniPath)").font(.caption).foregroundStyle(.secondary)
                }
            }
            if !status.isEmpty {
                Text(status).foregroundStyle(.secondary)
            }
        }
        .formStyle(.grouped)
        .toolbar {
            Button("Check Updates") { checkUpdates(manual: true) }
            Button("Save") { save() }
            Button("Play") { save(); play() }.buttonStyle(.borderedProminent)
        }
        .onAppear {
            load()
            checkUpdates(manual: false)
        }
    }

    private func load() {
        if let res = try? Bridge.shared.run(["load"], as: LoadPayload.self) {
            s = res.settings
            if let loadedFixes = res.fixes {
                fixes = loadedFixes
            }
            gameDir = res.config.game_dir ?? ""
            extraArgs = res.config.extra_args ?? ""
            iniPath = res.ini_path
            profilesFound = res.profiles_found ?? 0
        }
    }

    private func save() {
        let dict: [String: Any] = [
            "screen_width": s.screen_width, "screen_height": s.screen_height,
            "fullscreen": s.fullscreen, "vsync": s.vsync, "fsaa": s.fsaa,
            "fsfx": s.fsfx, "advanced_shading": s.advanced_shading,
            "shadows": s.shadows, "gamma_correction": s.gamma_correction,
            "game_dir": gameDir, "extra_args": extraArgs,
            "fixes": [
                "uninvert_camera": fixes.uninvert_camera,
                "disable_smart_camera": fixes.disable_smart_camera,
                "fix_controller_spin": fixes.fix_controller_spin,
                "macos_disable_retina_hidpi": fixes.macos_disable_retina_hidpi,
                "macos_disable_steam_overlay": fixes.macos_disable_steam_overlay,
            ],
        ]
        if let json = try? JSONSerialization.data(withJSONObject: dict),
           let str = String(data: json, encoding: .utf8) {
            if let res = try? Bridge.shared.run(["save", str], as: SaveResult.self) {
                profilesFound = res.profiles_found ?? profilesFound
                if let patched = res.profiles_patched, patched > 0 {
                    status = "Settings saved & patched \(patched) profile(s)."
                } else {
                    status = "Settings saved."
                }
            }
        }
    }

    private func play() {
        do {
            _ = try Bridge.shared.run(["play"], as: [String: Int].self)
            status = "Launching Psychonauts…"
        } catch {
            status = error.localizedDescription
        }
    }

    private func checkUpdates(manual: Bool) {
        Task.detached {
            do {
                let info = try Bridge.shared.run(["check-update"], as: UpdateInfo.self)
                await MainActor.run {
                    if info.available {
                        availableUpdate = info
                    } else {
                        availableUpdate = nil
                        if manual { status = "Psychonauts Launcher is up to date." }
                    }
                }
            } catch {
                if manual {
                    await MainActor.run { status = "Update check failed: \(error.localizedDescription)" }
                }
            }
        }
    }

    private func installUpdate(_ upd: UpdateInfo) {
        guard !isUpdating else { return }
        isUpdating = true
        status = "Downloading & installing \(upd.tag ?? "update")…"
        Task.detached {
            do {
                let encoded = try JSONEncoder().encode(upd)
                let str = String(data: encoded, encoding: .utf8) ?? "{}"
                let res = try Bridge.shared.run(["install-update", str], as: InstallUpdateResult.self)
                await MainActor.run {
                    isUpdating = false
                    availableUpdate = nil
                    status = res.message
                }
            } catch {
                await MainActor.run {
                    isUpdating = false
                    status = "Update failed: \(error.localizedDescription)"
                }
            }
        }
    }
}

@main
struct PsychonautsLauncherApp: App {
    var body: some Scene {
        WindowGroup("Psychonauts Launcher") {
            ContentView().frame(minWidth: 540, minHeight: 620)
        }
    }
}
