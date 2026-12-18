import AppKit
import SwiftUI

struct DisplaySettingsData: Codable, Equatable {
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

struct ModernizationFixesData: Codable, Equatable {
    var uninvert_camera: Bool = true
    var disable_smart_camera: Bool = false
    var fix_controller_spin: Bool = true
    var macos_disable_retina_hidpi: Bool = true
    var macos_disable_steam_overlay: Bool = true
}

enum ResolutionPreset: String, CaseIterable, Identifiable {
    case p720 = "1280 × 720 (720p)"
    case p800 = "1280 × 800 (16:10 / Handheld)"
    case p1080 = "1920 × 1080 (1080p)"
    case p1440 = "2560 × 1440 (1440p)"
    case p4k = "3840 × 2160 (4K)"
    case custom = "Custom"

    var id: String { rawValue }

    var dimensions: (Int, Int)? {
        switch self {
        case .p720: return (1280, 720)
        case .p800: return (1280, 800)
        case .p1080: return (1920, 1080)
        case .p1440: return (2560, 1440)
        case .p4k: return (3840, 2160)
        case .custom: return nil
        }
    }

    static func matching(width: Int, height: Int) -> ResolutionPreset {
        for preset in Self.allCases {
            if let dims = preset.dimensions, dims.0 == width, dims.1 == height {
                return preset
            }
        }
        return .custom
    }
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

    private func resolvePython() -> (URL, [String]) {
        let candidates = [
            "/opt/homebrew/bin/python3",
            "/usr/local/bin/python3",
            "/Library/Frameworks/Python.framework/Versions/Current/bin/python3",
            "/usr/bin/python3",
        ]
        for path in candidates {
            if FileManager.default.isExecutableFile(atPath: path) {
                return (URL(fileURLWithPath: path), [])
            }
        }
        return (URL(fileURLWithPath: "/usr/bin/env"), ["python3"])
    }

    func run<T: Decodable>(_ args: [String], as type: T.Type) throws -> T {
        let (execURL, prefixArgs) = resolvePython()
        let proc = Process()
        proc.executableURL = execURL
        proc.arguments = prefixArgs + ["-m", "psychonauts_launcher.core.cli_bridge"] + args
        var env = ProcessInfo.processInfo.environment
        let extraPath = "/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin"
        env["PATH"] = env["PATH"].map { "\($0):\(extraPath)" } ?? extraPath
        env["PYTHONPATH"] = corePath
        env["PYTHONDONTWRITEBYTECODE"] = "1"
        if Bundle.main.bundlePath.hasSuffix(".app") {
            env["PSYCHONAUTS_LAUNCHER_APP_BUNDLE"] = Bundle.main.bundlePath
        }
        proc.environment = env

        let outPipe = Pipe()
        let errPipe = Pipe()
        proc.standardOutput = outPipe
        proc.standardError = errPipe
        try proc.run()
        let outData = outPipe.fileHandleForReading.readDataToEndOfFile()
        let errData = errPipe.fileHandleForReading.readDataToEndOfFile()
        proc.waitUntilExit()

        guard !outData.isEmpty else {
            let errMsg = String(data: errData, encoding: .utf8)?.trimmingCharacters(in: .whitespacesAndNewlines) ?? ""
            throw NSError(
                domain: "PsychonautsBridge",
                code: Int(proc.terminationStatus),
                userInfo: [NSLocalizedDescriptionKey: errMsg.isEmpty ? "Python bridge returned no output." : errMsg]
            )
        }
        let decoded = try JSONDecoder().decode(Envelope<T>.self, from: outData)
        if decoded.ok, let val = decoded.data { return val }
        throw NSError(
            domain: "PsychonautsBridge",
            code: 1,
            userInfo: [NSLocalizedDescriptionKey: decoded.error ?? "Bridge error"]
        )
    }
}

struct ContentView: View {
    @State private var s = DisplaySettingsData()
    @State private var fixes = ModernizationFixesData()
    @State private var resolutionPreset: ResolutionPreset = .p1080
    @State private var customWidthText = "1920"
    @State private var customHeightText = "1080"
    @State private var gameDir = ""
    @State private var extraArgs = ""
    @State private var iniPath = ""
    @State private var profilesFound = 0
    @State private var status = ""
    @State private var availableUpdate: UpdateInfo?
    @State private var isUpdating = false
    @State private var isLoading = true
    @State private var pendingSave: DispatchWorkItem?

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
                Picker("Resolution", selection: $resolutionPreset) {
                    ForEach(ResolutionPreset.allCases) { preset in
                        Text(preset.rawValue).tag(preset)
                    }
                }
                if resolutionPreset == .custom {
                    TextField("Custom Width", text: $customWidthText)
                        .onChange(of: customWidthText) { _, val in
                            if let w = Int(val), w >= 640 {
                                s.screen_width = w
                            }
                        }
                    TextField("Custom Height", text: $customHeightText)
                        .onChange(of: customHeightText) { _, val in
                            if let h = Int(val), h >= 480 {
                                s.screen_height = h
                            }
                        }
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
                Text(
                    profilesFound > 0
                        ? "Synced automatically with \(profilesFound) saved profile(s)."
                        : "Fixes apply automatically to player profiles when you change settings or launch."
                )
                .font(.caption)
                .foregroundStyle(.secondary)
            }

            Section("macOS Compatibility") {
                Toggle("Disable Retina HiDPI Scaling (Fixes Fullscreen & Mouse Offset)", isOn: $fixes.macos_disable_retina_hidpi)
                Toggle("Disable Steam Overlay Injection (Prevents Startup Crashes)", isOn: $fixes.macos_disable_steam_overlay)
            }

            Section("Game") {
                HStack {
                    TextField("Psychonauts Folder or .app", text: $gameDir)
                    Button("Choose…") { chooseGameDir() }
                }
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
            Button("Defaults") { restoreDefaults() }
            Button("Check Updates") { checkUpdates(manual: true) }
            Button("Play") { saveImmediate(); play() }.buttonStyle(.borderedProminent)
        }
        .onAppear {
            load()
            checkUpdates(manual: false)
        }
        .onChange(of: resolutionPreset) { _, preset in
            guard !isLoading else { return }
            if let dims = preset.dimensions {
                s.screen_width = dims.0
                s.screen_height = dims.1
                customWidthText = "\(dims.0)"
                customHeightText = "\(dims.1)"
            }
        }
        .onChange(of: s) { _, _ in scheduleAutoSave() }
        .onChange(of: fixes) { _, _ in scheduleAutoSave() }
        .onChange(of: gameDir) { _, _ in scheduleAutoSave() }
        .onChange(of: extraArgs) { _, _ in scheduleAutoSave() }
    }

    private func load() {
        isLoading = true
        do {
            let res = try Bridge.shared.run(["load"], as: LoadPayload.self)
            s = res.settings
            resolutionPreset = ResolutionPreset.matching(width: s.screen_width, height: s.screen_height)
            customWidthText = "\(s.screen_width)"
            customHeightText = "\(s.screen_height)"
            if let loadedFixes = res.fixes {
                fixes = loadedFixes
            }
            gameDir = res.config.game_dir ?? ""
            extraArgs = res.config.extra_args ?? ""
            iniPath = res.ini_path
            profilesFound = res.profiles_found ?? 0
            status = ""
        } catch {
            status = "Could not load settings: \(error.localizedDescription)"
        }
        DispatchQueue.main.async { isLoading = false }
    }

    private func restoreDefaults() {
        isLoading = true
        s = DisplaySettingsData()
        fixes = ModernizationFixesData()
        resolutionPreset = .p1080
        customWidthText = "1920"
        customHeightText = "1080"
        DispatchQueue.main.async {
            isLoading = false
            saveImmediate()
            status = "Restored recommended defaults."
        }
    }

    private func scheduleAutoSave() {
        guard !isLoading else { return }
        pendingSave?.cancel()
        let work = DispatchWorkItem { saveImmediate() }
        pendingSave = work
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.15, execute: work)
    }

    private func saveImmediate() {
        pendingSave?.cancel()
        pendingSave = nil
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
        do {
            let json = try JSONSerialization.data(withJSONObject: dict)
            let str = String(data: json, encoding: .utf8) ?? "{}"
            let res = try Bridge.shared.run(["save", str], as: SaveResult.self)
            iniPath = res.ini_path
            profilesFound = res.profiles_found ?? profilesFound
            status = ""
        } catch {
            status = "Could not apply settings: \(error.localizedDescription)"
        }
    }

    private func chooseGameDir() {
        let panel = NSOpenPanel()
        panel.title = "Choose Psychonauts Folder or .app"
        panel.canChooseDirectories = true
        panel.canChooseFiles = true
        panel.allowsMultipleSelection = false
        if panel.runModal() == .OK, let url = panel.url {
            gameDir = url.path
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
