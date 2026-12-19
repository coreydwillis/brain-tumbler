import AppKit
import ApplicationServices
import CoreGraphics
import SwiftUI

enum LauncherTab: String, CaseIterable, Identifiable {
    case display = "Display & Launch"
    case controls = "Camera & Controls"

    var id: String { rawValue }
}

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
    var macos_disable_retina_hidpi: Bool = false
    var macos_disable_steam_overlay: Bool = true
}

struct ControlSettingsData: Codable, Equatable {
    var modern_cam_horiz: Bool = true
    var modern_cam_vert: Bool = true
    var invert_fp_vert: Bool = false
    var auto_center_camera: Bool = false
    var auto_level_camera_pitch: Bool = true
    var enable_rumble: Bool = true
    var mouse_sensitivity: Double = 0.50
    var joystick_deadzone: Double = 0.15
    var keyboard_bindings: [String: String] = ControlPresets.modernKeyboard
    var gamepad_bindings: [String: String] = ControlPresets.modernGamepad
}

struct ActionCatalogItem: Codable, Identifiable, Equatable {
    let key: String
    let label: String
    let group: String
    var id: String { key }
}

struct TokenOptionItem: Codable, Identifiable, Equatable {
    let token: String
    let label: String
    var id: String { token }
}

struct ControlCatalogData: Codable, Equatable {
    let actions: [ActionCatalogItem]
    let keyboard_options: [TokenOptionItem]
    let gamepad_options: [TokenOptionItem]
}

enum ControlPresets {
    static let modernKeyboard: [String: String] = [
        "MoveForward": "W", "MoveBackward": "S", "MoveLeft": "A", "MoveRight": "D",
        "Jump": "Spacebar", "Attack": "LeftMouse", "Use": "E", "Cancel": "C",
        "LockOn/Float": "LShift", "FirstPerson": "V",
        "PsiPower1": "RightMouse", "PsiPower2": "Q", "PsiPower3": "F",
        "InventoryMenu": "1", "PsiPowersMenu": "2", "Stats": "Tab", "Journal": "Escape",
    ]

    static let classicKeyboard: [String: String] = [
        "MoveForward": "W", "MoveBackward": "S", "MoveLeft": "A", "MoveRight": "D",
        "Jump": "Spacebar", "Attack": "LeftMouse", "Use": "F", "Cancel": "X",
        "LockOn/Float": "LShift", "FirstPerson": "Z",
        "PsiPower1": "RightMouse", "PsiPower2": "Q", "PsiPower3": "E",
        "InventoryMenu": "1", "PsiPowersMenu": "2", "Stats": "Tab", "Journal": "Escape",
    ]

    static let esdfKeyboard: [String: String] = [
        "MoveForward": "E", "MoveBackward": "D", "MoveLeft": "S", "MoveRight": "F",
        "Jump": "Spacebar", "Attack": "LeftMouse", "Use": "R", "Cancel": "C",
        "LockOn/Float": "LShift", "FirstPerson": "V",
        "PsiPower1": "RightMouse", "PsiPower2": "W", "PsiPower3": "G",
        "InventoryMenu": "1", "PsiPowersMenu": "2", "Stats": "Tab", "Journal": "Escape",
    ]

    static let modernGamepad: [String: String] = [
        "MoveForward": "Up", "MoveBackward": "Down", "MoveLeft": "Left", "MoveRight": "Right",
        "Jump": "Joy1", "Attack": "Joy3", "Use": "Joy4", "Cancel": "Joy2",
        "LockOn/Float": "Joy5", "FirstPerson": "Joy10",
        "PsiPower1": "Joy6", "PsiPower2": "DPadUp", "PsiPower3": "DPadDown",
        "InventoryMenu": "DPadLeft", "PsiPowersMenu": "DPadRight",
        "Stats": "Joy7", "Journal": "Joy8",
    ]

    static let classicGamepad: [String: String] = [
        "MoveForward": "Up", "MoveBackward": "Down", "MoveLeft": "Left", "MoveRight": "Right",
        "Jump": "Joy2", "Attack": "Joy1", "Use": "Joy4", "Cancel": "Joy3",
        "LockOn/Float": "Joy5", "FirstPerson": "Joy12",
        "PsiPower1": "Joy6", "PsiPower2": "Joy7", "PsiPower3": "Joy8",
        "InventoryMenu": "DPadLeft", "PsiPowersMenu": "DPadRight",
        "Stats": "Joy11", "Journal": "Joy9",
    ]
}

struct ResolutionOption: Identifiable, Hashable {
    let id: String
    let label: String
    let width: Int?
    let height: Int?
    let isDisplaySupported: Bool

    static let custom = ResolutionOption(
        id: "custom",
        label: "Custom",
        width: nil,
        height: nil,
        isDisplaySupported: false
    )
}

enum MacDisplayModes {
    static func detect() -> (recommended: (Int, Int)?, supported: [(Int, Int)]) {
        var screenSize: (Int, Int)? = nil
        if let screen = NSScreen.main {
            let w = Int(round(screen.frame.width))
            let h = Int(round(screen.frame.height))
            if w >= 640 && h >= 480 {
                screenSize = (w, h)
            }
        }

        var seen = Set<String>()
        var modes: [(Int, Int)] = []

        let modeOpts: CFDictionary = [kCGDisplayShowDuplicateLowResolutionModes: kCFBooleanTrue] as CFDictionary
        if let rawModes = CGDisplayCopyAllDisplayModes(CGMainDisplayID(), modeOpts) as? [CGDisplayMode] {
            for mode in rawModes {
                let w = mode.width
                let h = mode.height
                guard w >= 800 && h >= 600 else { continue }
                let key = "\(w)x\(h)"
                if seen.insert(key).inserted {
                    modes.append((w, h))
                }
            }
        }

        modes.sort { a, b in
            if a.0 != b.0 { return a.0 > b.0 }
            return a.1 > b.1
        }

        var recommended: (Int, Int)? = nil
        if let s = screenSize, seen.contains("\(s.0)x\(s.1)") {
            recommended = s
        } else if seen.contains("1280x800") {
            recommended = (1280, 800)
        } else {
            recommended = modes.first
        }
        return (recommended, modes)
    }

    static func buildOptions() -> (recommended: (Int, Int)?, supportedSet: Set<String>, options: [ResolutionOption]) {
        let info = detect()
        var supportedSet = Set<String>()
        var options: [ResolutionOption] = []
        var addedKeys = Set<String>()

        for (w, h) in info.supported {
            let key = "\(w)x\(h)"
            supportedSet.insert(key)
            addedKeys.insert(key)
            let isRec = (info.recommended?.0 == w && info.recommended?.1 == h)
            let suffix = isRec ? " (Recommended ★)" : " (Fullscreen ★)"
            options.append(ResolutionOption(
                id: key,
                label: "\(w) × \(h)\(suffix)",
                width: w,
                height: h,
                isDisplaySupported: true
            ))
        }

        let standardPresets: [(Int, Int, String)] = [
            (1280, 720, "1280 × 720 (720p)"),
            (1280, 800, "1280 × 800 (16:10)"),
            (1920, 1080, "1920 × 1080 (1080p)"),
            (2560, 1440, "2560 × 1440 (1440p)"),
            (3840, 2160, "3840 × 2160 (4K)"),
        ]
        for (w, h, label) in standardPresets {
            let key = "\(w)x\(h)"
            if addedKeys.insert(key).inserted {
                options.append(ResolutionOption(
                    id: key,
                    label: label,
                    width: w,
                    height: h,
                    isDisplaySupported: false
                ))
            }
        }

        options.append(.custom)
        return (info.recommended, supportedSet, options)
    }
}

struct LauncherConfigData: Decodable {
    let game_dir: String?
    let extra_args: String?
}

struct LoadPayload: Decodable {
    let settings: DisplaySettingsData
    let fixes: ModernizationFixesData?
    let controls: ControlSettingsData?
    let control_catalog: ControlCatalogData?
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

struct StatusPill: View {
    let text: String
    let tint: Color

    var body: some View {
        Text(text)
            .font(.caption.weight(.semibold))
            .padding(.horizontal, 9)
            .padding(.vertical, 3)
            .background(tint.opacity(0.18), in: Capsule())
            .foregroundStyle(tint)
    }
}

struct ContentView: View {
    private let displayInfo = MacDisplayModes.buildOptions()

    @State private var activeTab: LauncherTab = .display
    @State private var s = DisplaySettingsData()
    @State private var fixes = ModernizationFixesData()
    @State private var controls = ControlSettingsData()
    @State private var catalog = ControlCatalogData(actions: [], keyboard_options: [], gamepad_options: [])
    @State private var selectedResID: String = "custom"
    @State private var customWidthText = "1920"
    @State private var customHeightText = "1080"
    @State private var gameDir = ""
    @State private var validGame = false
    @State private var extraArgs = ""
    @State private var iniPath = ""
    @State private var profilesFound = 0
    @State private var toastMessage: String? = nil
    @State private var toastWorkItem: DispatchWorkItem?
    @State private var availableUpdate: UpdateInfo?
    @State private var isUpdating = false
    @State private var isLoading = true
    @State private var pendingSave: DispatchWorkItem?

    private var isSelectedResFullscreenSupported: Bool {
        displayInfo.supportedSet.contains("\(s.screen_width)x\(s.screen_height)")
    }

    var body: some View {
        ZStack(alignment: .bottom) {
            Form {
                if let upd = availableUpdate, upd.available, let tag = upd.tag {
                    Section {
                        HStack(spacing: 12) {
                            Image(systemName: "arrow.down.circle.fill")
                                .font(.title3)
                                .foregroundStyle(Color.accentColor)
                            Text("Psychonauts Launcher \(tag) is available.")
                                .font(.subheadline.weight(.medium))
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
                        .padding(.vertical, 2)
                    }
                }

                // Hero Header Card (PsyCoopDX / Nebula-aligned)
                Section {
                    VStack(alignment: .leading, spacing: 12) {
                        HStack(spacing: 16) {
                            if let appIcon = NSApp.applicationIconImage {
                                Image(nsImage: appIcon)
                                    .resizable()
                                    .aspectRatio(contentMode: .fit)
                                    .frame(width: 56, height: 56)
                                    .clipShape(RoundedRectangle(cornerRadius: 12, style: .continuous))
                            }
                            VStack(alignment: .leading, spacing: 5) {
                                Text("Psychonauts Launcher")
                                    .font(.title2.weight(.bold))
                                Text("Pre-launch display, graphics, camera, and control configurator for Psychonauts (2005).")
                                    .font(.subheadline)
                                    .foregroundStyle(.secondary)
                                HStack(spacing: 6) {
                                    StatusPill(
                                        text: validGame ? "Game Ready" : "Select Game Folder",
                                        tint: validGame ? .green : .orange
                                    )
                                    StatusPill(
                                        text: profilesFound > 0
                                            ? "\(profilesFound) Profile\(profilesFound == 1 ? "" : "s") Synced"
                                            : "Auto-Sync Ready",
                                        tint: .accentColor
                                    )
                                    if let rec = displayInfo.recommended {
                                        StatusPill(
                                            text: "Display \(rec.0)×\(rec.1)",
                                            tint: .secondary
                                        )
                                    }
                                }
                                .padding(.top, 2)
                            }
                        }

                        Picker("Section", selection: $activeTab) {
                            ForEach(LauncherTab.allCases) { tab in
                                Text(tab.rawValue).tag(tab)
                            }
                        }
                        .pickerStyle(.segmented)
                        .labelsHidden()
                    }
                    .padding(.vertical, 6)
                }

                if activeTab == .display {
                    displayTabSections
                } else {
                    controlsTabSections
                }
            }
            .formStyle(.grouped)

            if let msg = toastMessage {
                Text(msg)
                    .font(.subheadline.weight(.medium))
                    .padding(.horizontal, 14)
                    .padding(.vertical, 8)
                    .background(.regularMaterial, in: Capsule())
                    .overlay(Capsule().stroke(Color.primary.opacity(0.12), lineWidth: 1))
                    .shadow(color: .black.opacity(0.18), radius: 8, y: 3)
                    .padding(.bottom, 14)
                    .transition(.move(edge: .bottom).combined(with: .opacity))
            }
        }
        .toolbar {
            Button("Defaults") { restoreDefaults() }
            Button("Check Updates") { checkUpdates(manual: true) }
            Button("Play") { saveImmediate(); play() }
                .buttonStyle(.borderedProminent)
                .disabled(!validGame)
        }
        .onAppear {
            load()
            checkUpdates(manual: false)
        }
        .onChange(of: selectedResID) { _, newID in
            guard !isLoading else { return }
            if let opt = displayInfo.options.first(where: { $0.id == newID }),
               let w = opt.width, let h = opt.height {
                s.screen_width = w
                s.screen_height = h
                customWidthText = "\(w)"
                customHeightText = "\(h)"
            }
        }
        .onChange(of: s.fullscreen) { _, isFS in
            guard !isLoading else { return }
            if isFS && !isSelectedResFullscreenSupported, let rec = displayInfo.recommended {
                applyNativeDisplayResolution(rec)
                showToast("Adjusted resolution to \(rec.0)×\(rec.1) for macOS fullscreen.")
            }
        }
        .onChange(of: s) { _, _ in scheduleAutoSave() }
        .onChange(of: fixes) { _, _ in scheduleAutoSave() }
        .onChange(of: controls) { _, _ in scheduleAutoSave() }
        .onChange(of: gameDir) { _, _ in scheduleAutoSave() }
        .onChange(of: extraArgs) { _, _ in scheduleAutoSave() }
    }

    @ViewBuilder
    private var displayTabSections: some View {
        Section("Display") {
            Picker("Resolution", selection: $selectedResID) {
                ForEach(displayInfo.options) { opt in
                    Text(opt.label).tag(opt.id)
                }
            }
            if selectedResID == ResolutionOption.custom.id {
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
            if s.fullscreen && !isSelectedResFullscreenSupported && !displayInfo.supportedSet.isEmpty {
                HStack(spacing: 8) {
                    Text("macOS fullscreen requires a display-supported mode (marked ★) or Psychonauts falls back to 800×600 windowed.")
                        .font(.caption)
                        .foregroundStyle(.orange)
                    if let rec = displayInfo.recommended {
                        Button("Use \(rec.0)×\(rec.1)") {
                            applyNativeDisplayResolution(rec)
                        }
                        .controlSize(.small)
                    }
                }
            }
            Toggle("Vertical Sync (VSync, disable to fix mouse lag)", isOn: $s.vsync)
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

        Section("macOS Compatibility") {
            Toggle("Disable Retina HiDPI Scaling (Optional, enable if cursor is offset)", isOn: $fixes.macos_disable_retina_hidpi)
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
    }

    @ViewBuilder
    private var controlsTabSections: some View {
        Section("Camera Behavior & Feel") {
            Picker("Horizontal Camera Look (X)", selection: $controls.modern_cam_horiz) {
                Text("Modern (Push Right to Look Right)").tag(true)
                Text("Classic 2005 Orbital (Inverted X)").tag(false)
            }
            Picker("Vertical Camera Look (Y)", selection: $controls.modern_cam_vert) {
                Text("Modern (Push Up to Look Up)").tag(true)
                Text("Inverted Vertical (Flight Style)").tag(false)
            }
            Picker("First-Person Vertical Aim", selection: $controls.invert_fp_vert) {
                Text("Standard (Push Up to Aim Up)").tag(false)
                Text("Inverted Vertical (Flight Style)").tag(true)
            }
            Toggle("Auto-Center Camera Behind Raz While Moving", isOn: $controls.auto_center_camera)
            Toggle("Auto-Level Vertical Camera Pitch While Running", isOn: $controls.auto_level_camera_pitch)
            Slider(value: $controls.mouse_sensitivity, in: 0.10...2.00, step: 0.05) {
                Text(String(format: "Mouse Sensitivity (%.2f)", controls.mouse_sensitivity))
            }
            Slider(value: $controls.joystick_deadzone, in: 0.05...0.40, step: 0.01) {
                Text(String(format: "Controller Deadzone (%.2f)", controls.joystick_deadzone))
            }
            Toggle("Controller Vibration (Rumble)", isOn: $controls.enable_rumble)
            Toggle("Fix Modern Controller Camera Spin (Remap Right Stick)", isOn: $fixes.fix_controller_spin)
            Text(
                profilesFound > 0
                    ? "Synced automatically with \(profilesFound) saved profile(s)."
                    : "Synced automatically to player profiles as soon as one is created."
            )
            .font(.caption)
            .foregroundStyle(.secondary)
        }

        Section("Keyboard & Mouse Bindings") {
            HStack {
                Text("Layout Preset")
                Spacer()
                Button("Modern PC (E Interact)") {
                    controls.keyboard_bindings = ControlPresets.modernKeyboard
                    showToast("Applied Modern PC keyboard & mouse preset.")
                }
                .controlSize(.small)
                Button("Classic PC (F Interact)") {
                    controls.keyboard_bindings = ControlPresets.classicKeyboard
                    showToast("Applied Classic Psychonauts keyboard preset.")
                }
                .controlSize(.small)
                Button("ESDF") {
                    controls.keyboard_bindings = ControlPresets.esdfKeyboard
                    showToast("Applied ESDF keyboard preset.")
                }
                .controlSize(.small)
            }

            ForEach(catalog.actions) { act in
                Picker(act.label, selection: bindingForAction(act.key, isGamepad: false)) {
                    ForEach(catalog.keyboard_options) { opt in
                        Text(opt.label).tag(opt.token)
                    }
                }
            }
        }

        Section("Controller / Gamepad Bindings") {
            HStack {
                Text("Controller Preset")
                Spacer()
                Button("Modern Controller (Xbox / PS / Deck)") {
                    controls.gamepad_bindings = ControlPresets.modernGamepad
                    showToast("Applied Modern Controller layout.")
                }
                .controlSize(.small)
                Button("Classic Gamepad") {
                    controls.gamepad_bindings = ControlPresets.classicGamepad
                    showToast("Applied Classic Psychonauts gamepad layout.")
                }
                .controlSize(.small)
            }

            ForEach(catalog.actions) { act in
                Picker(act.label, selection: bindingForAction(act.key, isGamepad: true)) {
                    ForEach(catalog.gamepad_options) { opt in
                        Text(opt.label).tag(opt.token)
                    }
                }
            }
        }
    }

    private func bindingForAction(_ actionKey: String, isGamepad: Bool) -> Binding<String> {
        Binding(
            get: {
                let map = isGamepad ? controls.gamepad_bindings : controls.keyboard_bindings
                let fallbackOpts = isGamepad ? catalog.gamepad_options : catalog.keyboard_options
                let current = map[actionKey] ?? fallbackOpts.first?.token ?? ""
                if let match = fallbackOpts.first(where: { $0.token.caseInsensitiveCompare(current) == .orderedSame }) {
                    return match.token
                }
                return fallbackOpts.first?.token ?? current
            },
            set: { newToken in
                setBindingWithSwap(action: actionKey, newToken: newToken, isGamepad: isGamepad)
            }
        )
    }

    private func setBindingWithSwap(action: String, newToken: String, isGamepad: Bool) {
        var map = isGamepad ? controls.gamepad_bindings : controls.keyboard_bindings
        let oldToken = map[action] ?? ""
        if oldToken.caseInsensitiveCompare(newToken) == .orderedSame {
            return
        }
        var swappedAction: String? = nil
        for (otherKey, otherVal) in map where otherKey != action {
            if otherVal.caseInsensitiveCompare(newToken) == .orderedSame {
                map[otherKey] = oldToken
                swappedAction = otherKey
                break
            }
        }
        map[action] = newToken
        if isGamepad {
            controls.gamepad_bindings = map
        } else {
            controls.keyboard_bindings = map
        }
        if let swapped = swappedAction {
            let label = catalog.actions.first(where: { $0.key == swapped })?.label ?? swapped
            showToast("Swapped binding with \(label).")
        }
    }

    private func showToast(_ message: String) {
        toastWorkItem?.cancel()
        withAnimation(.easeInOut(duration: 0.2)) {
            toastMessage = message
        }
        let item = DispatchWorkItem {
            withAnimation(.easeInOut(duration: 0.25)) {
                toastMessage = nil
            }
        }
        toastWorkItem = item
        DispatchQueue.main.asyncAfter(deadline: .now() + 3.2, execute: item)
    }

    private func applyNativeDisplayResolution(_ native: (Int, Int)) {
        s.screen_width = native.0
        s.screen_height = native.1
        customWidthText = "\(native.0)"
        customHeightText = "\(native.1)"
        let key = "\(native.0)x\(native.1)"
        selectedResID = displayInfo.options.contains(where: { $0.id == key }) ? key : ResolutionOption.custom.id
    }

    private func syncResolutionSelection() {
        let key = "\(s.screen_width)x\(s.screen_height)"
        selectedResID = displayInfo.options.contains(where: { $0.id == key }) ? key : ResolutionOption.custom.id
        customWidthText = "\(s.screen_width)"
        customHeightText = "\(s.screen_height)"
    }

    private func load() {
        isLoading = true
        do {
            let res = try Bridge.shared.run(["load"], as: LoadPayload.self)
            s = res.settings
            if let loadedFixes = res.fixes {
                fixes = loadedFixes
            }
            if let loadedControls = res.controls {
                controls = loadedControls
            }
            if let loadedCatalog = res.control_catalog {
                catalog = loadedCatalog
            }
            gameDir = res.config.game_dir ?? ""
            validGame = res.valid_game
            extraArgs = res.config.extra_args ?? ""
            iniPath = res.ini_path
            profilesFound = res.profiles_found ?? 0
            syncResolutionSelection()
        } catch {
            showToast("Could not load settings: \(error.localizedDescription)")
        }
        DispatchQueue.main.async { isLoading = false }
    }

    private func restoreDefaults() {
        isLoading = true
        s = DisplaySettingsData()
        if let rec = displayInfo.recommended {
            s.screen_width = rec.0
            s.screen_height = rec.1
        }
        fixes = ModernizationFixesData()
        controls = ControlSettingsData()
        syncResolutionSelection()
        DispatchQueue.main.async {
            isLoading = false
            saveImmediate()
            showToast("Restored recommended display, camera, and control defaults.")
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
        let uninvert = controls.modern_cam_horiz && controls.modern_cam_vert && !controls.invert_fp_vert
        let disableSmart = !controls.auto_center_camera
        let dict: [String: Any] = [
            "screen_width": s.screen_width, "screen_height": s.screen_height,
            "fullscreen": s.fullscreen, "vsync": s.vsync, "fsaa": s.fsaa,
            "fsfx": s.fsfx, "advanced_shading": s.advanced_shading,
            "shadows": s.shadows, "gamma_correction": s.gamma_correction,
            "game_dir": gameDir, "extra_args": extraArgs,
            "fixes": [
                "uninvert_camera": uninvert,
                "disable_smart_camera": disableSmart,
                "fix_controller_spin": fixes.fix_controller_spin,
                "macos_disable_retina_hidpi": fixes.macos_disable_retina_hidpi,
                "macos_disable_steam_overlay": fixes.macos_disable_steam_overlay,
            ],
            "controls": [
                "modern_cam_horiz": controls.modern_cam_horiz,
                "modern_cam_vert": controls.modern_cam_vert,
                "invert_fp_vert": controls.invert_fp_vert,
                "auto_center_camera": controls.auto_center_camera,
                "auto_level_camera_pitch": controls.auto_level_camera_pitch,
                "enable_rumble": controls.enable_rumble,
                "mouse_sensitivity": controls.mouse_sensitivity,
                "joystick_deadzone": controls.joystick_deadzone,
                "keyboard_bindings": controls.keyboard_bindings,
                "gamepad_bindings": controls.gamepad_bindings,
            ],
        ]
        do {
            let json = try JSONSerialization.data(withJSONObject: dict)
            let str = String(data: json, encoding: .utf8) ?? "{}"
            let res = try Bridge.shared.run(["save", str], as: SaveResult.self)
            iniPath = res.ini_path
            validGame = res.valid_game
            profilesFound = res.profiles_found ?? profilesFound
        } catch {
            showToast("Could not apply settings: \(error.localizedDescription)")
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
            let res = try Bridge.shared.run(["play"], as: [String: Int].self)
            showToast("Launching Psychonauts…")
            if let pid = res["pid"] {
                let targetPid = pid_t(pid)
                let wantFullscreen = s.fullscreen
                let activateGame = {
                    if let running = NSRunningApplication(processIdentifier: targetPid) {
                        running.activate(options: [.activateIgnoringOtherApps])
                    }
                }
                activateGame()
                DispatchQueue.main.asyncAfter(deadline: .now() + 0.5, execute: activateGame)
                DispatchQueue.main.asyncAfter(deadline: .now() + 1.5, execute: activateGame)
                if wantFullscreen {
                    requestMacFullscreen(for: targetPid)
                }
            }
        } catch {
            showToast(error.localizedDescription)
        }
    }

    private func requestMacFullscreen(for pid: pid_t) {
        let promptKey = kAXTrustedCheckOptionPrompt.takeUnretainedValue() as String
        if !AXIsProcessTrusted() {
            let opts = [promptKey: true] as CFDictionary
            _ = AXIsProcessTrustedWithOptions(opts)
            showToast("Grant Accessibility permission in System Settings to auto-fullscreen on macOS.")
            return
        }

        let appEl = AXUIElementCreateApplication(pid)
        let attempts = 24
        func tryFullscreen(_ remaining: Int) {
            guard remaining > 0 else { return }
            guard NSRunningApplication(processIdentifier: pid) != nil else { return }

            var windowsObj: CFTypeRef?
            let err = AXUIElementCopyAttributeValue(appEl, "AXWindows" as CFString, &windowsObj)
            if err == .success, let windows = windowsObj as? [AXUIElement], let win = windows.first {
                var fsObj: CFTypeRef?
                if AXUIElementCopyAttributeValue(win, "AXFullScreen" as CFString, &fsObj) == .success,
                   let isFS = fsObj as? Bool, isFS {
                    return
                }
                if AXUIElementSetAttributeValue(win, "AXFullScreen" as CFString, kCFBooleanTrue) == .success {
                    return
                }
                var btnObj: CFTypeRef?
                if AXUIElementCopyAttributeValue(win, "AXFullScreenButton" as CFString, &btnObj) == .success,
                   let btn = btnObj {
                    let btnEl = btn as! AXUIElement
                    if AXUIElementPerformAction(btnEl, "AXPress" as CFString) == .success {
                        return
                    }
                }
            }

            DispatchQueue.main.asyncAfter(deadline: .now() + 0.35) {
                tryFullscreen(remaining - 1)
            }
        }

        DispatchQueue.main.asyncAfter(deadline: .now() + 0.8) {
            tryFullscreen(attempts)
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
                        if manual { showToast("Psychonauts Launcher is up to date.") }
                    }
                }
            } catch {
                if manual {
                    await MainActor.run { showToast("Update check failed: \(error.localizedDescription)") }
                }
            }
        }
    }

    private func installUpdate(_ upd: UpdateInfo) {
        guard !isUpdating else { return }
        isUpdating = true
        showToast("Downloading & installing \(upd.tag ?? "update")…")
        Task.detached {
            do {
                let encoded = try JSONEncoder().encode(upd)
                let str = String(data: encoded, encoding: .utf8) ?? "{}"
                let res = try Bridge.shared.run(["install-update", str], as: InstallUpdateResult.self)
                await MainActor.run {
                    isUpdating = false
                    availableUpdate = nil
                    showToast(res.message)
                    let targetApp = Bundle.main.bundlePath.hasSuffix(".app")
                        ? Bundle.main.bundlePath
                        : "/Applications/Psychonauts Launcher.app"
                    let relaunch = Process()
                    relaunch.executableURL = URL(fileURLWithPath: "/bin/sh")
                    relaunch.arguments = ["-c", "sleep 1 && open -n \"$1\"", "--", targetApp]
                    try? relaunch.run()
                    DispatchQueue.main.asyncAfter(deadline: .now() + 0.3) {
                        NSApp.terminate(nil)
                    }
                }
            } catch {
                await MainActor.run {
                    isUpdating = false
                    showToast("Update failed: \(error.localizedDescription)")
                }
            }
        }
    }
}

@main
struct PsychonautsLauncherApp: App {
    var body: some Scene {
        WindowGroup("Psychonauts Launcher") {
            ContentView().frame(minWidth: 620, minHeight: 720)
        }
    }
}
