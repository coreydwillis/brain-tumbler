import SwiftUI

struct DisplaySettingsData: Codable {
    var screen_width: Int = 1920
    var screen_height: Int = 1080
    var fullscreen: Bool = true
    var vsync: Bool = true
    var fsaa: Bool = true
    var fsfx: Bool = true
    var advanced_shading: Bool = true
    var shadows: Bool = true
    var gamma_correction: Double = 1.0
}

struct LoadPayload: Decodable {
    let settings: DisplaySettingsData
    let config: [String: String]
    let ini_path: String
    let valid_game: Bool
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
    @State private var gameDir = ""
    @State private var extraArgs = ""
    @State private var iniPath = ""
    @State private var status = ""

    var body: some View {
        Form {
            Section("Display") {
                HStack {
                    Text("Width")
                    TextField("Width", value: $s.screen_width, format: .number).frame(width: 90)
                    Text("Height")
                    TextField("Height", value: $s.screen_height, format: .number).frame(width: 90)
                }
                Toggle("Fullscreen", isOn: $s.fullscreen)
                Toggle("Vertical Sync (VSync)", isOn: $s.vsync)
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
            Button("Save") { save() }
            Button("Play") { save(); play() }.buttonStyle(.borderedProminent)
        }
        .onAppear { load() }
    }

    private func load() {
        if let res = try? Bridge.shared.run(["load"], as: LoadPayload.self) {
            s = res.settings
            gameDir = res.config["game_dir"] ?? ""
            extraArgs = res.config["extra_args"] ?? ""
            iniPath = res.ini_path
        }
    }

    private func save() {
        let dict: [String: Any] = [
            "screen_width": s.screen_width, "screen_height": s.screen_height,
            "fullscreen": s.fullscreen, "vsync": s.vsync, "fsaa": s.fsaa,
            "fsfx": s.fsfx, "advanced_shading": s.advanced_shading,
            "shadows": s.shadows, "gamma_correction": s.gamma_correction,
            "game_dir": gameDir, "extra_args": extraArgs,
        ]
        if let json = try? JSONSerialization.data(withJSONObject: dict),
           let str = String(data: json, encoding: .utf8) {
            _ = try? Bridge.shared.run(["save", str], as: [String: String].self)
            status = "Settings saved."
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
}

@main
struct PsychonautsLauncherApp: App {
    var body: some Scene {
        WindowGroup("Psychonauts Launcher") {
            ContentView().frame(minWidth: 520, minHeight: 540)
        }
    }
}
