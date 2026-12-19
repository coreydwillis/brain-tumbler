import AppKit
import CoreGraphics
import Foundation
import SwiftUI

enum LauncherTab: String, CaseIterable, Identifiable {
    case display = "Display & Launch"
    case controls = "Camera & Controls"

    var id: String { rawValue }
}

struct DisplaySettingsData: Codable, Equatable {
    var screen_width: Int = 1280
    var screen_height: Int = 800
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
    var disable_smart_camera: Bool = true
    var fix_controller_spin: Bool = true
    var macos_disable_retina_hidpi: Bool = false
    var macos_disable_steam_overlay: Bool = true
}

struct EnhancedGraphicsData: Codable, Equatable {
    var lod_mode: String = "default"
    var draw_distance_scale: Double = 1.0
    var fog_mode: String = "default"
    var anisotropic_filtering: Int = 0
    var texture_lod_bias: Double = 0.0
    var fov_override: Int = 0
    var blur_quality: Int = 1
    var shadow_resolution: Int = 1
    var alpha_to_coverage: Bool = false
    var trilinear_filtering: Bool = false
    var disable_bloom: Bool = false
    var disable_motion_blur: Bool = false
    var disable_screen_distortion: Bool = false

    var isDefault: Bool {
        lod_mode == "default"
            && abs(draw_distance_scale - 1.0) < 0.01
            && fog_mode == "default"
            && anisotropic_filtering == 0
            && abs(texture_lod_bias) < 0.01
            && fov_override == 0
            && blur_quality == 1
            && shadow_resolution == 1
            && !alpha_to_coverage
            && !trilinear_filtering
            && !disable_bloom
            && !disable_motion_blur
            && !disable_screen_distortion
    }

    func envVars() -> [String: String] {
        [
            "PSY_GFX_LOD": lod_mode,
            "PSY_GFX_DRAW_DIST": String(format: "%.2f", draw_distance_scale),
            "PSY_GFX_FOG": fog_mode,
            "PSY_GFX_AF": "\(anisotropic_filtering)",
            "PSY_GFX_MIP_BIAS": String(format: "%.2f", texture_lod_bias),
            "PSY_GFX_FOV": "\(fov_override)",
            "PSY_GFX_BLUR_QUALITY": "\(blur_quality)",
            "PSY_GFX_SHADOW_RES": "\(shadow_resolution)",
            "PSY_GFX_ALPHA_TO_COV": alpha_to_coverage ? "1" : "0",
            "PSY_GFX_TRILINEAR": trilinear_filtering ? "1" : "0",
            "PSY_GFX_NO_BLOOM": disable_bloom ? "1" : "0",
            "PSY_GFX_NO_MOTION_BLUR": disable_motion_blur ? "1" : "0",
            "PSY_GFX_NO_DISTORTION": disable_screen_distortion ? "1" : "0",
        ]
    }
}

struct ControlSettingsData: Codable, Equatable {
    var modern_cam_horiz: Bool = true
    var modern_cam_vert: Bool = true
    var invert_fp_vert: Bool = false
    var auto_center_camera: Bool = false
    var auto_level_camera_pitch: Bool = false
    var enable_rumble: Bool = true
    var mouse_sensitivity: Double = 0.50
    var joystick_deadzone: Double = 0.15
    var keyboard_bindings: [String: String] = ControlPresets.modernKeyboard
    var gamepad_bindings: [String: String] = ControlPresets.modernGamepad
}

struct ActionCatalogItem: Identifiable, Equatable {
    let key: String
    let label: String
    let group: String
    var id: String { key }
}

struct TokenOptionItem: Identifiable, Equatable {
    let token: String
    let label: String
    var id: String { token }
}

enum ControlPresets {
    static let actions: [ActionCatalogItem] = [
        .init(key: "MoveForward", label: "Move Forward", group: "movement"),
        .init(key: "MoveBackward", label: "Move Backward", group: "movement"),
        .init(key: "MoveLeft", label: "Strafe Left", group: "movement"),
        .init(key: "MoveRight", label: "Strafe Right", group: "movement"),
        .init(key: "Jump", label: "Jump / Double Jump / Glide", group: "actions"),
        .init(key: "Attack", label: "Melee Attack / PSI-Punch", group: "actions"),
        .init(key: "Use", label: "Interact / Talk / Pick Up", group: "actions"),
        .init(key: "Cancel", label: "Cancel / Put Away", group: "actions"),
        .init(key: "LockOn/Float", label: "Lock-On / Levitation Ball", group: "actions"),
        .init(key: "FirstPerson", label: "First-Person Look / Aim", group: "actions"),
        .init(key: "PsiPower1", label: "PSI Power Slot 1", group: "psi"),
        .init(key: "PsiPower2", label: "PSI Power Slot 2", group: "psi"),
        .init(key: "PsiPower3", label: "PSI Power Slot 3", group: "psi"),
        .init(key: "InventoryMenu", label: "Inventory Ring", group: "menus"),
        .init(key: "PsiPowersMenu", label: "PSI Powers Ring", group: "menus"),
        .init(key: "Stats", label: "Cadet Stats", group: "menus"),
        .init(key: "Journal", label: "Pause / Journal", group: "menus"),
    ]

    static let keyboardOptions: [TokenOptionItem] = [
        .init(token: "LeftMouse", label: "Left Mouse"),
        .init(token: "RightMouse", label: "Right Mouse"),
        .init(token: "MiddleMouse", label: "Middle Mouse"),
        .init(token: "W", label: "W"), .init(token: "A", label: "A"),
        .init(token: "S", label: "S"), .init(token: "D", label: "D"),
        .init(token: "E", label: "E"), .init(token: "F", label: "F"),
        .init(token: "Q", label: "Q"), .init(token: "R", label: "R"),
        .init(token: "C", label: "C"), .init(token: "V", label: "V"),
        .init(token: "X", label: "X"), .init(token: "Z", label: "Z"),
        .init(token: "G", label: "G"), .init(token: "T", label: "T"),
        .init(token: "B", label: "B"),
        .init(token: "Spacebar", label: "Spacebar"),
        .init(token: "LShift", label: "Left Shift"),
        .init(token: "LCtrl", label: "Left Ctrl"),
        .init(token: "LAlt", label: "Left Alt"),
        .init(token: "Tab", label: "Tab"),
        .init(token: "Escape", label: "Escape"),
        .init(token: "Enter", label: "Enter"),
        .init(token: "Backspace", label: "Backspace"),
        .init(token: "1", label: "1"), .init(token: "2", label: "2"),
        .init(token: "3", label: "3"), .init(token: "4", label: "4"),
        .init(token: "5", label: "5"), .init(token: "6", label: "6"),
        .init(token: "7", label: "7"), .init(token: "8", label: "8"),
        .init(token: "9", label: "9"), .init(token: "0", label: "0"),
        .init(token: "RShift", label: "Right Shift"),
        .init(token: "RCtrl", label: "Right Ctrl"),
        .init(token: "RAlt", label: "Right Alt"),
        .init(token: "Up", label: "Arrow Up"),
        .init(token: "Down", label: "Arrow Down"),
        .init(token: "Left", label: "Arrow Left"),
        .init(token: "Right", label: "Arrow Right"),
        .init(token: "H", label: "H"), .init(token: "I", label: "I"),
        .init(token: "J", label: "J"), .init(token: "K", label: "K"),
        .init(token: "L", label: "L"), .init(token: "M", label: "M"),
        .init(token: "N", label: "N"), .init(token: "O", label: "O"),
        .init(token: "P", label: "P"), .init(token: "U", label: "U"),
        .init(token: "Y", label: "Y"),
        .init(token: "F1", label: "F1"), .init(token: "F2", label: "F2"),
        .init(token: "F3", label: "F3"), .init(token: "F4", label: "F4"),
        .init(token: "F5", label: "F5"), .init(token: "F6", label: "F6"),
        .init(token: "F7", label: "F7"), .init(token: "F8", label: "F8"),
        .init(token: "F9", label: "F9"), .init(token: "F10", label: "F10"),
        .init(token: "Numpad0", label: "Numpad 0"),
        .init(token: "Numpad1", label: "Numpad 1"),
        .init(token: "Numpad2", label: "Numpad 2"),
        .init(token: "Numpad3", label: "Numpad 3"),
        .init(token: "Numpad4", label: "Numpad 4"),
        .init(token: "Numpad5", label: "Numpad 5"),
        .init(token: "Numpad6", label: "Numpad 6"),
        .init(token: "Numpad7", label: "Numpad 7"),
        .init(token: "Numpad8", label: "Numpad 8"),
        .init(token: "Numpad9", label: "Numpad 9"),
    ]

    static let gamepadOptions: [TokenOptionItem] = [
        .init(token: "Joy1", label: "A / Cross (Joy1)"),
        .init(token: "Joy2", label: "B / Circle (Joy2)"),
        .init(token: "Joy3", label: "X / Square (Joy3)"),
        .init(token: "Joy4", label: "Y / Triangle (Joy4)"),
        .init(token: "Joy5", label: "LB / L1 Bumper (Joy5)"),
        .init(token: "Joy6", label: "RB / R1 Bumper (Joy6)"),
        .init(token: "DPadUp", label: "D-Pad Up"),
        .init(token: "DPadDown", label: "D-Pad Down"),
        .init(token: "DPadLeft", label: "D-Pad Left"),
        .init(token: "DPadRight", label: "D-Pad Right"),
        .init(token: "Joy7", label: "View / Select (Joy7)"),
        .init(token: "Joy8", label: "Menu / Start (Joy8)"),
        .init(token: "Joy9", label: "L3 / Guide (Joy9)"),
        .init(token: "Joy10", label: "Stick Click (Joy10)"),
        .init(token: "Joy11", label: "Stick Click (Joy11)"),
        .init(token: "Joy12", label: "Stick Click (Joy12)"),
        .init(token: "Joy13", label: "Joy13"),
        .init(token: "Joy14", label: "Joy14"),
        .init(token: "Joy15", label: "Joy15"),
        .init(token: "Joy16", label: "Joy16"),
        .init(token: "Up", label: "Arrow Up"),
        .init(token: "Down", label: "Arrow Down"),
        .init(token: "Left", label: "Arrow Left"),
        .init(token: "Right", label: "Arrow Right"),
    ]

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

struct ReleaseUpdate: Equatable {
    let tag: String
    let title: String
    let htmlURL: String
    let assetName: String
    let assetURL: String

    var canSelfInstall: Bool {
        !assetURL.isEmpty && assetName.lowercased().hasSuffix(".dmg")
    }
}

/// 100% pure native Swift backend for macOS (zero Python dependency, zero Accessibility prompts).
enum MacLauncherCore {
    static let repo = "coreydwillis/psychonauts-launcher"
    static let allowedHosts: Set<String> = [
        "github.com",
        "api.github.com",
        "objects.githubusercontent.com",
        "release-assets.githubusercontent.com",
        "github-releases.githubusercontent.com",
    ]

    static var currentVersion: String {
        (Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String) ?? "0.9.9"
    }

    static var psychonautsDataDir: URL {
        FileManager.default.homeDirectoryForCurrentUser
            .appendingPathComponent("Library/Application Support/Psychonauts", isDirectory: true)
    }

    static var displaySettingsURL: URL {
        psychonautsDataDir.appendingPathComponent("DisplaySettings.ini")
    }

    static var launcherConfigURL: URL {
        FileManager.default.homeDirectoryForCurrentUser
            .appendingPathComponent("Library/Application Support/Psychonauts Launcher/config.json")
    }

    static func isValidGameDir(_ path: String) -> Bool {
        let trimmed = path.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return false }
        let url = URL(fileURLWithPath: trimmed)
        let fm = FileManager.default
        var isDir: ObjCBool = false
        guard fm.fileExists(atPath: url.path, isDirectory: &isDir), isDir.boolValue else { return false }
        if url.pathExtension.lowercased() == "app" { return true }
        return fm.fileExists(atPath: url.appendingPathComponent("Psychonauts.app").path)
    }

    static func findGameDir() -> String {
        let home = FileManager.default.homeDirectoryForCurrentUser
        let candidates = [
            "/Applications/Psychonauts.app",
            home.appendingPathComponent("Applications/Psychonauts.app").path,
            home.appendingPathComponent("Library/Application Support/Steam/steamapps/common/Psychonauts/Psychonauts.app").path,
            home.appendingPathComponent("Library/Application Support/Steam/steamapps/common/Psychonauts").path,
            home.appendingPathComponent("Games/GOG/Psychonauts").path,
        ]
        for cand in candidates where isValidGameDir(cand) {
            return cand
        }
        return ""
    }

    static func resolveAppBundle(from gameDir: String) -> URL? {
        let url = URL(fileURLWithPath: gameDir)
        let bundle = url.pathExtension.lowercased() == "app"
            ? url
            : url.appendingPathComponent("Psychonauts.app")
        var isDir: ObjCBool = false
        guard FileManager.default.fileExists(atPath: bundle.path, isDirectory: &isDir), isDir.boolValue else {
            return nil
        }
        return bundle
    }

    static func resolveBundleExecutable(in appBundle: URL) -> URL? {
        let macOSDir = appBundle.appendingPathComponent("Contents/MacOS", isDirectory: true)
        let plistURL = appBundle.appendingPathComponent("Contents/Info.plist")
        if let data = try? Data(contentsOf: plistURL),
           let plist = try? PropertyListSerialization.propertyList(from: data, format: nil) as? [String: Any],
           let exeName = plist["CFBundleExecutable"] as? String, !exeName.isEmpty {
            let cand = macOSDir.appendingPathComponent(exeName)
            if FileManager.default.isExecutableFile(atPath: cand.path) { return cand }
        }
        for name in ["Psychonauts", "psychonauts"] {
            let cand = macOSDir.appendingPathComponent(name)
            if FileManager.default.isExecutableFile(atPath: cand.path) { return cand }
        }
        return nil
    }

    private static func parseBool(_ raw: String, fallback: Bool) -> Bool {
        switch raw.trimmingCharacters(in: .whitespacesAndNewlines).lowercased() {
        case "true", "1", "yes": return true
        case "false", "0", "no": return false
        default: return fallback
        }
    }

    static func displaySettingsReadCandidates(gameDir: String) -> [URL] {
        var urls: [URL] = []
        if let appBundle = resolveAppBundle(from: gameDir) {
            urls.append(appBundle.appendingPathComponent("DisplaySettings.ini"))
            urls.append(appBundle.appendingPathComponent("Contents/DisplaySettings.ini"))
            urls.append(appBundle.appendingPathComponent("Contents/Resources/DisplaySettings.ini"))
        }
        urls.append(displaySettingsURL)
        var unique: [URL] = []
        var seen = Set<String>()
        for u in urls {
            let key = u.resolvingSymlinksInPath().path
            if seen.insert(key).inserted { unique.append(u) }
        }
        return unique
    }

    static func loadDisplaySettings(gameDir: String = "") -> DisplaySettingsData {
        var s = DisplaySettingsData()
        let fm = FileManager.default
        let existing = displaySettingsReadCandidates(gameDir: gameDir).filter { fm.fileExists(atPath: $0.path) }
        let targetURL = existing.max(by: {
            let d0 = (try? $0.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate) ?? .distantPast
            let d1 = (try? $1.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate) ?? .distantPast
            return d0 < d1
        }) ?? displaySettingsURL

        guard let raw = try? String(contentsOf: targetURL, encoding: .utf8) else {
            return s
        }
        var kv: [String: String] = [:]
        for line in raw.components(separatedBy: .newlines) {
            let trimmed = line.trimmingCharacters(in: .whitespacesAndNewlines)
            if trimmed.isEmpty || trimmed.hasPrefix("#") || trimmed.hasPrefix(";") || trimmed.hasPrefix("[") { continue }
            guard let eq = trimmed.firstIndex(of: "=") else { continue }
            let k = trimmed[..<eq].trimmingCharacters(in: .whitespaces).lowercased()
            let v = trimmed[trimmed.index(after: eq)...].trimmingCharacters(in: .whitespaces)
            kv[k] = v
        }
        if let v = kv["screenwidth"], let n = Int(v) { s.screen_width = max(640, n) }
        if let v = kv["screenheight"], let n = Int(v) { s.screen_height = max(480, n) }
        if let v = kv["gammacorrection"], let d = Double(v) { s.gamma_correction = max(0.5, min(2.0, d)) }
        if let v = kv["fullscreen"] { s.fullscreen = parseBool(v, fallback: s.fullscreen) }
        if let v = kv["vsync"] { s.vsync = parseBool(v, fallback: s.vsync) }
        if let v = kv["fsaa"] { s.fsaa = parseBool(v, fallback: s.fsaa) }
        if let v = kv["fsfx"] { s.fsfx = parseBool(v, fallback: s.fsfx) }
        if let v = kv["advancedshading"] { s.advanced_shading = parseBool(v, fallback: s.advanced_shading) }
        if let v = kv["shadows"] { s.shadows = parseBool(v, fallback: s.shadows) }
        return s
    }

    static func saveDisplaySettings(_ s: DisplaySettingsData, gameDir: String = "") throws {
        let fm = FileManager.default
        let b: (Bool) -> String = { $0 ? "true" : "false" }
        let content = [
            "[DisplaySettings]",
            "ScreenWidth=\(s.screen_width)",
            "ScreenHeight=\(s.screen_height)",
            "FullScreen=\(b(s.fullscreen))",
            "VSync=\(b(s.vsync))",
            "FSAA=\(b(s.fsaa))",
            "FSFX=\(b(s.fsfx))",
            "AdvancedShading=\(b(s.advanced_shading))",
            "Shadows=\(b(s.shadows))",
            String(format: "GammaCorrection=%.6f", s.gamma_correction),
            "",
        ].joined(separator: "\n")

        var wroteAny = false
        var lastError: Error? = nil

        // GOG macOS stores DisplaySettings.ini inside Psychonauts.app/DisplaySettings.ini
        if let appBundle = resolveAppBundle(from: gameDir) {
            let bundlePrimary = appBundle.appendingPathComponent("DisplaySettings.ini")
            do {
                try content.write(to: bundlePrimary, atomically: true, encoding: .utf8)
                wroteAny = true
            } catch {
                lastError = error
            }
            for sub in ["Contents/DisplaySettings.ini", "Contents/Resources/DisplaySettings.ini"] {
                let extra = appBundle.appendingPathComponent(sub)
                if fm.fileExists(atPath: extra.path) {
                    try? content.write(to: extra, atomically: true, encoding: .utf8)
                }
            }
        }

        // Steam / standard macOS builds store DisplaySettings.ini under ~/Library/Application Support/Psychonauts/
        let appSupportExists = fm.fileExists(atPath: psychonautsDataDir.path)
        if appSupportExists || !wroteAny {
            do {
                try fm.createDirectory(at: psychonautsDataDir, withIntermediateDirectories: true)
                try content.write(to: displaySettingsURL, atomically: true, encoding: .utf8)
                wroteAny = true
            } catch {
                lastError = error
            }
        }

        if !wroteAny, let err = lastError {
            throw err
        }
    }

    static let ignoredININames: Set<String> = [
        "displaysettings.ini",
        "psycoopdx.ini",
        "savegameprefs.ini",
    ]

    static func formatProfileName(_ iniURL: URL) -> String {
        let stem = iniURL.deletingPathExtension().lastPathComponent.trimmingCharacters(in: .whitespacesAndNewlines)
        if !stem.isEmpty {
            if !stem.contains(" - ") && stem.contains("- ") {
                return stem.replacingOccurrences(of: "- ", with: " - ")
            }
            return stem
        }
        return iniURL.deletingLastPathComponent().lastPathComponent
    }

    static func listProfileNames(gameDir: String) -> [String] {
        var names: [String] = []
        var seen = Set<String>()
        for ini in findProfileINIs(gameDir: gameDir) {
            let label = formatProfileName(ini)
            if seen.insert(label.lowercased()).inserted {
                names.append(label)
            }
        }
        return names
    }

    static func findProfileINIs(gameDir: String) -> [URL] {
        let fm = FileManager.default
        var roots: [URL] = []
        if let appBundle = resolveAppBundle(from: gameDir) {
            roots.append(appBundle.appendingPathComponent("Profiles", isDirectory: true))
            roots.append(appBundle.appendingPathComponent("Contents/Profiles", isDirectory: true))
            roots.append(appBundle.appendingPathComponent("Contents/Resources/Profiles", isDirectory: true))
        }
        roots.append(psychonautsDataDir.appendingPathComponent("Profiles", isDirectory: true))
        if !gameDir.isEmpty {
            let g = URL(fileURLWithPath: gameDir)
            if g.pathExtension.lowercased() != "app" {
                roots.append(g.appendingPathComponent("Profiles", isDirectory: true))
            }
        }
        var found: [URL] = []
        var seen = Set<String>()
        for root in roots {
            guard let enumerator = fm.enumerator(at: root, includingPropertiesForKeys: [.isRegularFileKey]) else { continue }
            for case let fileURL as URL in enumerator {
                guard fileURL.pathExtension.lowercased() == "ini" else { continue }
                if ignoredININames.contains(fileURL.lastPathComponent.lowercased()) { continue }
                let resolved = fileURL.resolvingSymlinksInPath().path
                if seen.insert(resolved).inserted {
                    found.append(fileURL)
                }
            }
        }
        return found.sorted { $0.path < $1.path }
    }

    static func readControlsFromProfile(_ iniURL: URL) -> ControlSettingsData {
        var ctrl = ControlSettingsData(
            keyboard_bindings: ControlPresets.classicKeyboard,
            gamepad_bindings: ControlPresets.classicGamepad
        )
        guard let rawOrig = try? String(contentsOf: iniURL, encoding: .utf8) else { return ctrl }
        let raw = rawOrig.hasPrefix("\u{FEFF}") ? String(rawOrig.dropFirst()) : rawOrig
        let actionByLow = Dictionary(uniqueKeysWithValues: ControlPresets.actions.map { ($0.key.lowercased(), $0.key) })
        let altByLow = Dictionary(uniqueKeysWithValues: ControlPresets.actions.map { ("\($0.key.lowercased())_alt", $0.key) })
        var section = ""
        for line in raw.components(separatedBy: .newlines) {
            let trimmed = line.trimmingCharacters(in: .whitespacesAndNewlines)
            if trimmed.isEmpty || trimmed.hasPrefix("#") || trimmed.hasPrefix(";") { continue }
            if trimmed.hasPrefix("[") && trimmed.hasSuffix("]") {
                section = String(trimmed.dropFirst().dropLast()).trimmingCharacters(in: .whitespaces).lowercased()
                continue
            }
            guard let eq = trimmed.firstIndex(of: "=") else { continue }
            let kLow = trimmed[..<eq].trimmingCharacters(in: .whitespaces).lowercased()
            let val = trimmed[trimmed.index(after: eq)...].trimmingCharacters(in: .whitespaces)
            if section == "global" {
                switch kLow {
                case "invertcamhoriz": ctrl.modern_cam_horiz = parseBool(val, fallback: ctrl.modern_cam_horiz)
                case "invertcamvert": ctrl.modern_cam_vert = parseBool(val, fallback: ctrl.modern_cam_vert)
                case "invertfpcam": ctrl.invert_fp_vert = parseBool(val, fallback: ctrl.invert_fp_vert)
                case "smartcamera": ctrl.auto_center_camera = parseBool(val, fallback: ctrl.auto_center_camera)
                case "cameraaltitudedampening": ctrl.auto_level_camera_pitch = parseBool(val, fallback: ctrl.auto_level_camera_pitch)
                case "enablerumble": ctrl.enable_rumble = parseBool(val, fallback: ctrl.enable_rumble)
                case "mousesensitivity":
                    if let d = Double(val) { ctrl.mouse_sensitivity = max(0.05, min(2.0, (d * 100).rounded() / 100)) }
                case "joystickdeadzone":
                    if let d = Double(val) { ctrl.joystick_deadzone = max(0.0, min(0.5, (d * 100).rounded() / 100)) }
                default: break
                }
            } else if section == "input" {
                if let act = actionByLow[kLow], !val.isEmpty {
                    ctrl.keyboard_bindings[act] = val
                } else if let act = altByLow[kLow], !val.isEmpty {
                    ctrl.gamepad_bindings[act] = val
                }
            }
        }
        return ctrl
    }

    @discardableResult
    static func patchProfileINI(_ iniURL: URL, controls: ControlSettingsData, fixControllerSpin: Bool) -> Bool {
        guard let rawData = try? Data(contentsOf: iniURL),
              let rawOrig = String(data: rawData, encoding: .utf8) ?? String(data: rawData, encoding: .isoLatin1) else {
            return false
        }
        let raw = rawOrig.hasPrefix("\u{FEFF}") ? String(rawOrig.dropFirst()) : rawOrig
        let b: (Bool) -> String = { $0 ? "true" : "false" }
        let globalUpdates: [(String, String)] = [
            ("InvertCamVert", b(controls.modern_cam_vert)),
            ("InvertCamHoriz", b(controls.modern_cam_horiz)),
            ("InvertFPCam", b(controls.invert_fp_vert)),
            ("SmartCamera", b(controls.auto_center_camera)),
            ("CameraAltitudeDampening", b(controls.auto_level_camera_pitch)),
            ("EnableRumble", b(controls.enable_rumble)),
            ("MouseSensitivity", String(format: "%.6f", controls.mouse_sensitivity)),
            ("JoystickDeadzone", String(format: "%.6f", controls.joystick_deadzone)),
        ]
        var inputUpdates: [(String, String)] = []
        for act in ControlPresets.actions {
            if let kb = controls.keyboard_bindings[act.key], !kb.isEmpty {
                inputUpdates.append((act.key, kb))
            }
        }
        for act in ControlPresets.actions {
            if let gp = controls.gamepad_bindings[act.key], !gp.isEmpty {
                inputUpdates.append(("\(act.key)_Alt", gp))
            }
        }
        if fixControllerSpin {
            inputUpdates.append(("LookUp_Alt", "JoyRotY"))
            inputUpdates.append(("LookDown_Alt", "JoyRotY"))
            inputUpdates.append(("LookLeft_Alt", "JoyRotX"))
            inputUpdates.append(("LookRight_Alt", "JoyRotX"))
        }

        let newline = raw.contains("\r\n") ? "\r\n" : "\n"
        let trailingNL = raw.hasSuffix("\n") || raw.hasSuffix("\r")
        let normalized = raw.replacingOccurrences(of: "\r\n", with: "\n").replacingOccurrences(of: "\r", with: "\n")
        var lines = normalized.split(separator: "\n", omittingEmptySubsequences: false).map(String.init)
        if trailingNL && lines.last == "" { lines.removeLast() }

        let targets: [String: [(String, String)]] = ["global": globalUpdates, "input": inputUpdates]
        var lowerMaps: [String: [String: (String, String)]] = [:]
        for (sec, pairs) in targets {
            var m: [String: (String, String)] = [:]
            for (k, v) in pairs { m[k.lowercased()] = (k, v) }
            lowerMaps[sec] = m
        }
        var applied: [String: Set<String>] = ["global": [], "input": []]
        var outLines: [String] = []
        var curSec = ""

        func flushMissing(_ sec: String) {
            guard let pairs = targets[sec] else { return }
            let missing = pairs.filter { !(applied[sec]?.contains($0.0.lowercased()) ?? false) }
                .map { "\($0.0)=\($0.1)" }
            guard !missing.isEmpty else { return }
            var insertAt = outLines.count
            while insertAt > 0 && outLines[insertAt - 1].trimmingCharacters(in: .whitespaces).isEmpty {
                insertAt -= 1
            }
            for (idx, entry) in missing.enumerated() {
                outLines.insert(entry, at: insertAt + idx)
            }
            for (k, _) in pairs { applied[sec, default: []].insert(k.lowercased()) }
        }

        for line in lines {
            let trimmed = line.trimmingCharacters(in: .whitespaces)
            if trimmed.hasPrefix("[") && trimmed.hasSuffix("]") {
                flushMissing(curSec)
                curSec = String(trimmed.dropFirst().dropLast()).trimmingCharacters(in: .whitespaces).lowercased()
                outLines.append(line)
                continue
            }
            if let lmap = lowerMaps[curSec], !trimmed.hasPrefix("#"), !trimmed.hasPrefix(";"),
               let eq = line.firstIndex(of: "=") {
                let kLow = line[..<eq].trimmingCharacters(in: .whitespaces).lowercased()
                if let (canonKey, newVal) = lmap[kLow] {
                    if applied[curSec]?.contains(kLow) == true {
                        // Drop duplicate managed key so the game never reads a stale value
                        continue
                    }
                    outLines.append("\(canonKey)=\(newVal)")
                    applied[curSec, default: []].insert(kLow)
                    continue
                }
            }
            outLines.append(line)
        }
        flushMissing(curSec)

        for (sec, header) in [("global", "[Global]"), ("input", "[Input]")] {
            let pairs = targets[sec] ?? []
            let remaining = pairs.filter { !(applied[sec]?.contains($0.0.lowercased()) ?? false) }
                .map { "\($0.0)=\($0.1)" }
            if !remaining.isEmpty {
                if let last = outLines.last, !last.trimmingCharacters(in: .whitespaces).isEmpty {
                    outLines.append("")
                }
                outLines.append(header)
                outLines.append(contentsOf: remaining)
            }
        }

        var updated = outLines.joined(separator: newline)
        if trailingNL || raw.isEmpty { updated += newline }
        if updated == raw { return false }
        try? updated.data(using: .utf8)?.write(to: iniURL, options: .atomic)
        return true
    }

    static func applyProfileFixes(controls: ControlSettingsData, fixControllerSpin: Bool, gameDir: String) -> (Int, Int) {
        let inis = findProfileINIs(gameDir: gameDir)
        var modified = 0
        for ini in inis {
            if patchProfileINI(ini, controls: controls, fixControllerSpin: fixControllerSpin) {
                modified += 1
            }
        }
        return (modified, inis.count)
    }

    static func loadAll() -> (
        settings: DisplaySettingsData,
        fixes: ModernizationFixesData,
        controls: ControlSettingsData,
        enhancedGraphics: EnhancedGraphicsData,
        gameDir: String,
        extraArgs: String,
        profilesFound: Int,
        profileNames: [String]
    ) {
        var gameDir = ""
        var extraArgs = ""
        var fixes = ModernizationFixesData()
        var loadedControls: ControlSettingsData? = nil
        var enhancedGraphics = EnhancedGraphicsData()

        if let data = try? Data(contentsOf: launcherConfigURL),
           let json = try? JSONSerialization.jsonObject(with: data) as? [String: Any] {
            gameDir = (json["game_dir"] as? String) ?? ""
            extraArgs = (json["extra_args"] as? String) ?? ""
            if let f = json["fixes"] as? [String: Any] {
                if let v = f["uninvert_camera"] as? Bool { fixes.uninvert_camera = v }
                if let v = f["disable_smart_camera"] as? Bool { fixes.disable_smart_camera = v }
                if let v = f["fix_controller_spin"] as? Bool { fixes.fix_controller_spin = v }
                if let v = f["macos_disable_retina_hidpi"] as? Bool { fixes.macos_disable_retina_hidpi = v }
                if let v = f["macos_disable_steam_overlay"] as? Bool { fixes.macos_disable_steam_overlay = v }
            }
            if let cDict = json["controls"] as? [String: Any],
               let cData = try? JSONSerialization.data(withJSONObject: cDict),
               let decoded = try? JSONDecoder().decode(ControlSettingsData.self, from: cData) {
                loadedControls = decoded
            }
            if let eg = json["enhanced_graphics"] as? [String: Any] {
                if let v = eg["lod_mode"] as? String, ["default", "extended", "ultra", "max"].contains(v) {
                    enhancedGraphics.lod_mode = v
                }
                if let v = eg["draw_distance_scale"] as? Double { enhancedGraphics.draw_distance_scale = max(1.0, min(4.0, v)) }
                if let v = eg["fog_mode"] as? String { enhancedGraphics.fog_mode = v }
                if let v = eg["anisotropic_filtering"] as? Int { enhancedGraphics.anisotropic_filtering = v }
                if let v = eg["texture_lod_bias"] as? Double { enhancedGraphics.texture_lod_bias = v }
                if let v = eg["fov_override"] as? Int { enhancedGraphics.fov_override = v }
                if let v = eg["blur_quality"] as? Int { enhancedGraphics.blur_quality = v }
                if let v = eg["shadow_resolution"] as? Int { enhancedGraphics.shadow_resolution = v }
                if let v = eg["alpha_to_coverage"] as? Bool { enhancedGraphics.alpha_to_coverage = v }
                if let v = eg["trilinear_filtering"] as? Bool { enhancedGraphics.trilinear_filtering = v }
                if let v = eg["disable_bloom"] as? Bool { enhancedGraphics.disable_bloom = v }
                if let v = eg["disable_motion_blur"] as? Bool { enhancedGraphics.disable_motion_blur = v }
                if let v = eg["disable_screen_distortion"] as? Bool { enhancedGraphics.disable_screen_distortion = v }
            }
        }

        if !isValidGameDir(gameDir) {
            let detected = findGameDir()
            if !detected.isEmpty { gameDir = detected }
        }

        let settings = loadDisplaySettings(gameDir: gameDir)
        let inis = findProfileINIs(gameDir: gameDir)
        let controls: ControlSettingsData
        if let existing = loadedControls {
            controls = existing
            // Auto-sync any newly created or out-of-sync profiles on startup
            _ = applyProfileFixes(controls: controls, fixControllerSpin: fixes.fix_controller_spin, gameDir: gameDir)
        } else if let newest = inis.max(by: {
            let d0 = (try? $0.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate) ?? .distantPast
            let d1 = (try? $1.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate) ?? .distantPast
            return d0 < d1
        }) {
            controls = readControlsFromProfile(newest)
        } else {
            controls = ControlSettingsData()
        }

        let names = listProfileNames(gameDir: gameDir)
        return (settings, fixes, controls, enhancedGraphics, gameDir, extraArgs, inis.count, names)
    }

    static func saveAll(
        settings: DisplaySettingsData,
        fixes: ModernizationFixesData,
        controls: ControlSettingsData,
        enhancedGraphics: EnhancedGraphicsData,
        gameDir: String,
        extraArgs: String
    ) throws -> (modified: Int, total: Int) {
        let fm = FileManager.default
        try fm.createDirectory(at: launcherConfigURL.deletingLastPathComponent(), withIntermediateDirectories: true)

        var syncedFixes = fixes
        syncedFixes.uninvert_camera = controls.modern_cam_horiz && controls.modern_cam_vert && !controls.invert_fp_vert
        syncedFixes.disable_smart_camera = !controls.auto_center_camera

        let configDict: [String: Any] = [
            "game_dir": gameDir,
            "extra_args": extraArgs,
            "fixes": [
                "uninvert_camera": syncedFixes.uninvert_camera,
                "disable_smart_camera": syncedFixes.disable_smart_camera,
                "fix_controller_spin": syncedFixes.fix_controller_spin,
                "macos_disable_retina_hidpi": syncedFixes.macos_disable_retina_hidpi,
                "macos_disable_steam_overlay": syncedFixes.macos_disable_steam_overlay,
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
            "enhanced_graphics": [
                "lod_mode": enhancedGraphics.lod_mode,
                "draw_distance_scale": enhancedGraphics.draw_distance_scale,
                "fog_mode": enhancedGraphics.fog_mode,
                "anisotropic_filtering": enhancedGraphics.anisotropic_filtering,
                "texture_lod_bias": enhancedGraphics.texture_lod_bias,
                "fov_override": enhancedGraphics.fov_override,
                "blur_quality": enhancedGraphics.blur_quality,
                "shadow_resolution": enhancedGraphics.shadow_resolution,
                "alpha_to_coverage": enhancedGraphics.alpha_to_coverage,
                "trilinear_filtering": enhancedGraphics.trilinear_filtering,
                "disable_bloom": enhancedGraphics.disable_bloom,
                "disable_motion_blur": enhancedGraphics.disable_motion_blur,
                "disable_screen_distortion": enhancedGraphics.disable_screen_distortion,
            ],
        ]
        let jsonData = try JSONSerialization.data(withJSONObject: configDict, options: [.prettyPrinted, .sortedKeys])
        try jsonData.write(to: launcherConfigURL, options: .atomic)

        try saveDisplaySettings(settings, gameDir: gameDir)
        return applyProfileFixes(controls: controls, fixControllerSpin: syncedFixes.fix_controller_spin, gameDir: gameDir)
    }

    private static func splitShellArgs(_ raw: String) -> [String] {
        let trimmed = raw.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return [] }
        var args: [String] = []
        var cur = ""
        var quote: Character? = nil
        var escaped = false
        for ch in trimmed {
            if escaped { cur.append(ch); escaped = false; continue }
            if ch == "\\" && quote != "'" { escaped = true; continue }
            if let q = quote {
                if ch == q { quote = nil } else { cur.append(ch) }
            } else if ch == "\"" || ch == "'" {
                quote = ch
            } else if ch.isWhitespace {
                if !cur.isEmpty { args.append(cur); cur = "" }
            } else {
                cur.append(ch)
            }
        }
        if !cur.isEmpty { args.append(cur) }
        return args
    }

    static func launchGame(
        gameDir: String,
        settings: DisplaySettingsData,
        fixes: ModernizationFixesData,
        controls: ControlSettingsData,
        enhancedGraphics: EnhancedGraphicsData,
        extraArgs: String
    ) throws -> pid_t {
        _ = try saveAll(
            settings: settings,
            fixes: fixes,
            controls: controls,
            enhancedGraphics: enhancedGraphics,
            gameDir: gameDir,
            extraArgs: extraArgs
        )
        guard let appBundle = resolveAppBundle(from: gameDir) else {
            throw NSError(
                domain: "PsychonautsLauncher",
                code: 1,
                userInfo: [NSLocalizedDescriptionKey: "Choose your Psychonauts.app or install folder first."]
            )
        }

        var env = ProcessInfo.processInfo.environment
        if fixes.macos_disable_retina_hidpi {
            env["SDL_VIDEO_HIGHDPI_DISABLED"] = "1"
        } else {
            env.removeValue(forKey: "SDL_VIDEO_HIGHDPI_DISABLED")
        }
        if fixes.macos_disable_steam_overlay {
            env["SteamNoOverlayUIDrawing"] = "1"
            env.removeValue(forKey: "DYLD_INSERT_LIBRARIES")
        }
        let needsNativeHook = !enhancedGraphics.isDefault || !controls.auto_level_camera_pitch
        if needsNativeHook,
           let dylibURL = Bundle.main.resourceURL?.appendingPathComponent("libpsygraphics.dylib"),
           FileManager.default.fileExists(atPath: dylibURL.path) {
            for (k, v) in enhancedGraphics.envVars() {
                env[k] = v
            }
            if !controls.auto_level_camera_pitch {
                env["PSY_CAM_NO_AUTO_LEVEL"] = "1"
            }
            if let existing = env["DYLD_INSERT_LIBRARIES"], !existing.isEmpty {
                env["DYLD_INSERT_LIBRARIES"] = "\(dylibURL.path):\(existing)"
            } else {
                env["DYLD_INSERT_LIBRARIES"] = dylibURL.path
            }
        }

        var gameArgs = ["-width", "\(settings.screen_width)", "-height", "\(settings.screen_height)"]
        if settings.fullscreen {
            gameArgs.append("-fullscreen")
        }
        gameArgs.append(contentsOf: splitShellArgs(extraArgs))

        let proc = Process()
        if let exeURL = resolveBundleExecutable(in: appBundle) {
            proc.executableURL = exeURL
            proc.currentDirectoryURL = exeURL.deletingLastPathComponent()
            proc.arguments = gameArgs
        } else {
            proc.executableURL = URL(fileURLWithPath: "/usr/bin/open")
            proc.arguments = ["-a", appBundle.path, "--args"] + gameArgs
        }
        proc.environment = env
        proc.standardInput = FileHandle.nullDevice
        proc.standardOutput = FileHandle.nullDevice
        proc.standardError = FileHandle.nullDevice
        try proc.run()
        return proc.processIdentifier
    }

    static func isTrustedGitHubURL(_ urlString: String) -> Bool {
        guard let url = URL(string: urlString),
              url.scheme?.lowercased() == "https",
              let host = url.host?.lowercased() else { return false }
        return allowedHosts.contains(host)
    }

    static func parseSemver(_ tag: String) -> (Int, Int, Int, Int, Int) {
        let clean = tag.trimmingCharacters(in: .whitespacesAndNewlines)
            .replacingOccurrences(of: "^[vV]", with: "", options: .regularExpression)
        let parts = clean.split(separator: "-", maxSplits: 1)
        let nums = parts.first?.split(separator: ".").compactMap { Int($0) } ?? []
        let major = nums.count > 0 ? nums[0] : 0
        let minor = nums.count > 1 ? nums[1] : 0
        let patch = nums.count > 2 ? nums[2] : 0
        if parts.count < 2 { return (major, minor, patch, 3, 0) }
        let pre = String(parts[1]).lowercased()
        let rank = pre.hasPrefix("rc") ? 2 : (pre.hasPrefix("beta") ? 1 : 0)
        let digits = pre.filter { $0.isNumber }
        return (major, minor, patch, rank, Int(digits) ?? 0)
    }

    static func checkForUpdate() async throws -> ReleaseUpdate? {
        guard let url = URL(string: "https://api.github.com/repos/\(repo)/releases?per_page=10") else { return nil }
        var req = URLRequest(url: url)
        req.timeoutInterval = 15
        req.setValue("PsychonautsLauncher/\(currentVersion)", forHTTPHeaderField: "User-Agent")
        req.setValue("application/vnd.github+json", forHTTPHeaderField: "Accept")
        let (data, _) = try await URLSession.shared.data(for: req)
        guard let releases = try JSONSerialization.jsonObject(with: data) as? [[String: Any]] else { return nil }

        let currentTuple = parseSemver("v\(currentVersion)")
        for rel in releases {
            if (rel["draft"] as? Bool) == true { continue }
            guard let tag = (rel["tag_name"] as? String)?.trimmingCharacters(in: .whitespacesAndNewlines), !tag.isEmpty else { continue }
            if !(parseSemver(tag) > currentTuple) { return nil }

            let rawHTML = (rel["html_url"] as? String) ?? ""
            let htmlURL = isTrustedGitHubURL(rawHTML) ? rawHTML : "https://github.com/\(repo)/releases"
            var assetName = ""
            var assetURL = ""
            if let assets = rel["assets"] as? [[String: Any]] {
                for asset in assets {
                    let name = (asset["name"] as? String) ?? ""
                    let dl = (asset["browser_download_url"] as? String) ?? ""
                    if name.lowercased().hasSuffix(".dmg"), isTrustedGitHubURL(dl) {
                        assetName = name
                        assetURL = dl
                        break
                    }
                }
            }
            return ReleaseUpdate(
                tag: tag,
                title: (rel["name"] as? String) ?? "Psychonauts Launcher \(tag)",
                htmlURL: htmlURL,
                assetName: assetName,
                assetURL: assetURL
            )
        }
        return nil
    }

    static func installDMGUpdate(_ upd: ReleaseUpdate) async throws -> String {
        guard isTrustedGitHubURL(upd.assetURL), let url = URL(string: upd.assetURL) else {
            throw NSError(domain: "PsychonautsLauncher", code: 2, userInfo: [NSLocalizedDescriptionKey: "No trusted DMG asset found."])
        }
        let fm = FileManager.default
        let tmpDir = fm.temporaryDirectory.appendingPathComponent("psychonauts-launcher-update-\(UUID().uuidString)", isDirectory: true)
        try fm.createDirectory(at: tmpDir, withIntermediateDirectories: true)
        defer { try? fm.removeItem(at: tmpDir) }

        var req = URLRequest(url: url)
        req.timeoutInterval = 60
        req.setValue("PsychonautsLauncher/\(currentVersion)", forHTTPHeaderField: "User-Agent")
        let (data, _) = try await URLSession.shared.data(for: req)
        let dmgURL = tmpDir.appendingPathComponent("update.dmg")
        try data.write(to: dmgURL)

        let mntURL = tmpDir.appendingPathComponent("mnt", isDirectory: true)
        try fm.createDirectory(at: mntURL, withIntermediateDirectories: true)

        func runTool(_ path: String, _ args: [String]) throws {
            let p = Process()
            p.executableURL = URL(fileURLWithPath: path)
            p.arguments = args
            let errPipe = Pipe()
            p.standardOutput = FileHandle.nullDevice
            p.standardError = errPipe
            try p.run()
            let errData = errPipe.fileHandleForReading.readDataToEndOfFile()
            p.waitUntilExit()
            if p.terminationStatus != 0 {
                let msg = String(data: errData, encoding: .utf8)?.trimmingCharacters(in: .whitespacesAndNewlines) ?? "Command failed"
                throw NSError(domain: "PsychonautsLauncher", code: Int(p.terminationStatus), userInfo: [NSLocalizedDescriptionKey: msg])
            }
        }

        try runTool("/usr/bin/hdiutil", ["attach", "-nobrowse", "-quiet", "-mountpoint", mntURL.path, dmgURL.path])
        defer { try? runTool("/usr/bin/hdiutil", ["detach", "-quiet", mntURL.path]) }

        var srcApp = mntURL.appendingPathComponent("Psychonauts Launcher.app")
        if !fm.fileExists(atPath: srcApp.path),
           let firstApp = (try? fm.contentsOfDirectory(at: mntURL, includingPropertiesForKeys: nil))?.first(where: { $0.pathExtension.lowercased() == "app" }) {
            srcApp = firstApp
        }
        guard fm.fileExists(atPath: srcApp.path) else {
            throw NSError(domain: "PsychonautsLauncher", code: 3, userInfo: [NSLocalizedDescriptionKey: "Update DMG did not contain Psychonauts Launcher.app."])
        }

        let targetApp = Bundle.main.bundlePath.hasSuffix(".app")
            ? URL(fileURLWithPath: Bundle.main.bundlePath)
            : URL(fileURLWithPath: "/Applications/Psychonauts Launcher.app")
        let stagedApp = targetApp.deletingLastPathComponent().appendingPathComponent(".\(targetApp.lastPathComponent).new")
        let backupApp = targetApp.deletingLastPathComponent().appendingPathComponent(".\(targetApp.lastPathComponent).old")

        try? fm.removeItem(at: stagedApp)
        try runTool("/usr/bin/ditto", [srcApp.path, stagedApp.path])
        try? fm.removeItem(at: backupApp)
        if fm.fileExists(atPath: targetApp.path) {
            try fm.moveItem(at: targetApp, to: backupApp)
        }
        try fm.moveItem(at: stagedApp, to: targetApp)
        try? fm.removeItem(at: backupApp)
        return "Updated to Psychonauts Launcher \(upd.tag). Restarting…"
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

struct PlayButtonPressStyle: ButtonStyle {
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .scaleEffect(configuration.isPressed ? 0.97 : 1.0)
            .brightness(configuration.isPressed ? -0.06 : 0.0)
            .animation(.easeOut(duration: 0.1), value: configuration.isPressed)
    }
}

struct ProminentPlayButton: View {
    let isEnabled: Bool
    let action: () -> Void
    @State private var isHovered = false

    var body: some View {
        Button(action: action) {
            HStack(spacing: 9) {
                Image(systemName: "play.fill")
                    .font(.system(size: 14, weight: .bold))
                Text("Play Psychonauts")
                    .font(.system(size: 15, weight: .semibold))
            }
            .foregroundStyle(isEnabled ? Color.white : Color.secondary)
            .padding(.horizontal, 28)
            .padding(.vertical, 11)
            .background {
                RoundedRectangle(cornerRadius: 10, style: .continuous)
                    .fill(
                        isEnabled
                            ? AnyShapeStyle(
                                LinearGradient(
                                    colors: [
                                        Color.accentColor.opacity(isHovered ? 1.0 : 0.96),
                                        Color.accentColor.opacity(isHovered ? 0.88 : 0.78)
                                    ],
                                    startPoint: .top,
                                    endPoint: .bottom
                                )
                            )
                            : AnyShapeStyle(Color.secondary.opacity(0.18))
                    )
            }
            .overlay {
                RoundedRectangle(cornerRadius: 10, style: .continuous)
                    .stroke(
                        isEnabled
                            ? Color.white.opacity(isHovered ? 0.35 : 0.22)
                            : Color.secondary.opacity(0.25),
                        lineWidth: 1
                    )
            }
            .shadow(
                color: isEnabled ? Color.accentColor.opacity(isHovered ? 0.42 : 0.28) : .clear,
                radius: isHovered ? 10 : 6,
                y: 3
            )
            .contentShape(RoundedRectangle(cornerRadius: 10, style: .continuous))
        }
        .buttonStyle(PlayButtonPressStyle())
        .disabled(!isEnabled)
        .onHover { hovering in
            withAnimation(.easeOut(duration: 0.14)) {
                isHovered = hovering
            }
        }
        .keyboardShortcut(.return, modifiers: .command)
        .help(isEnabled ? "Launch Psychonauts (⌘Return)" : "Select a valid Psychonauts folder to launch")
    }
}

struct ContentView: View {
    private let displayInfo = MacDisplayModes.buildOptions()

    @State private var activeTab: LauncherTab = .display
    @State private var s = DisplaySettingsData()
    @State private var fixes = ModernizationFixesData()
    @State private var controls = ControlSettingsData()
    @State private var enhancedGraphics = EnhancedGraphicsData()
    @State private var selectedResID: String = "custom"
    @State private var customWidthText = "1280"
    @State private var customHeightText = "800"
    @State private var gameDir = ""
    @State private var validGame = false
    @State private var extraArgs = ""
    @State private var profilesFound = 0
    @State private var profileNames: [String] = []
    @State private var toastMessage: String? = nil
    @State private var toastWorkItem: DispatchWorkItem?
    @State private var availableUpdate: ReleaseUpdate?
    @State private var isUpdating = false
    @State private var isLoading = true
    @State private var pendingSave: DispatchWorkItem?
    @State private var profileWatchTimer: Timer? = nil

    private var isSelectedResFullscreenSupported: Bool {
        displayInfo.supportedSet.contains("\(s.screen_width)x\(s.screen_height)")
    }

    private var launchBarSubtitle: String {
        guard validGame else {
            return "Choose your Psychonauts folder or .app under Game Location."
        }
        let mode = s.fullscreen ? "Fullscreen" : "Windowed"
        let profileNote = profilesFound > 0
            ? "\(profilesFound) profile\(profilesFound == 1 ? "" : "s") synced"
            : "Auto-sync ready"
        return "\(s.screen_width)×\(s.screen_height) · \(mode) · \(profileNote)"
    }

    private var sectionMenu: some View {
        Menu("Go to Section") {
            Button("Display & Launch") { activeTab = .display }
                .keyboardShortcut("1", modifiers: .command)
            Button("Camera & Controls") { activeTab = .controls }
                .keyboardShortcut("2", modifiers: .command)
        }
    }

    var body: some View {
        ZStack(alignment: .bottom) {
            Form {
                if let upd = availableUpdate {
                    Section {
                        HStack(spacing: 12) {
                            Image(systemName: "arrow.down.circle.fill")
                                .font(.title3)
                                .foregroundStyle(Color.accentColor)
                            Text("Psychonauts Launcher \(upd.tag) is available.")
                                .font(.subheadline.weight(.medium))
                            Spacer()
                            if upd.canSelfInstall {
                                Button(isUpdating ? "Updating…" : "Install Update") {
                                    installUpdate(upd)
                                }
                                .disabled(isUpdating)
                                .buttonStyle(.borderedProminent)
                            } else if let url = URL(string: upd.htmlURL) {
                                Link("View Release", destination: url)
                            }
                        }
                        .padding(.vertical, 2)
                    }
                }

                // Hero Header Card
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
                                HStack(spacing: 8) {
                                    Text("Psychonauts Launcher")
                                        .font(.title2.weight(.bold))
                                    StatusPill(text: "Experimental", tint: .orange)
                                }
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
                                    if !enhancedGraphics.isDefault {
                                        StatusPill(
                                            text: "Enhanced Graphics",
                                            tint: .purple
                                        )
                                    }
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

                // Experimental macOS notice
                Section {
                    HStack(alignment: .top, spacing: 10) {
                        Image(systemName: "exclamationmark.triangle.fill")
                            .font(.title3)
                            .foregroundStyle(.orange)
                            .padding(.top, 1)
                        VStack(alignment: .leading, spacing: 3) {
                            Text("Experimental macOS Build")
                                .font(.subheadline.weight(.semibold))
                            Text("The macOS version of Psychonauts Launcher is experimental and most settings are not applying right now.")
                                .font(.caption)
                                .foregroundStyle(.secondary)
                        }
                    }
                    .padding(.vertical, 3)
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
        .safeAreaInset(edge: .bottom, spacing: 0) {
            VStack(spacing: 0) {
                Divider()
                HStack(spacing: 14) {
                    VStack(alignment: .leading, spacing: 2) {
                        HStack(spacing: 6) {
                            Circle()
                                .fill(validGame ? Color.green : Color.orange)
                                .frame(width: 8, height: 8)
                            Text(validGame ? "Ready to Play" : "Game Folder Required")
                                .font(.subheadline.weight(.semibold))
                        }
                        Text(launchBarSubtitle)
                            .font(.caption)
                            .foregroundStyle(.secondary)
                            .lineLimit(1)
                    }

                    Spacer(minLength: 12)

                    ProminentPlayButton(isEnabled: validGame) {
                        saveImmediate()
                        play()
                    }
                }
                .padding(.horizontal, 20)
                .padding(.vertical, 12)
                .background(.bar)
            }
        }
        .toolbar {
            sectionMenu
            Menu("Reset") {
                Button("Restore Recommended Defaults") { restoreDefaults() }
                Button("Reset to Original Game Defaults") { restoreGameDefaults() }
                Divider()
                Button("Reset Enhanced Graphics Only") { resetEnhancedGraphics() }
            }
            Button("Check Updates") { checkUpdates(manual: true) }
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
        .onChange(of: enhancedGraphics) { _, _ in scheduleAutoSave() }
        .onChange(of: gameDir) { _, _ in scheduleAutoSave() }
        .onChange(of: extraArgs) { _, _ in scheduleAutoSave() }
        .onReceive(NotificationCenter.default.publisher(for: NSApplication.didBecomeActiveNotification)) { _ in
            guard !isLoading else { return }
            syncProfilesNow(showFeedback: false)
        }
        .onDisappear {
            profileWatchTimer?.invalidate()
            profileWatchTimer = nil
        }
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
            if s.fullscreen {
                Text("Note: The 64-bit macOS port ignores FullScreen=true on startup on Apple Silicon. Press Control + Command + F once the window opens, or toggle Fullscreen in-game.")
                    .font(.caption)
                    .foregroundStyle(.secondary)
            }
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

        Section {
            Picker("Object Detail Distance (LOD)", selection: $enhancedGraphics.lod_mode) {
                Text("Default").tag("default")
                Text("Extended (2x)").tag("extended")
                Text("Ultra (3x)").tag("ultra")
                Text("Maximum (No Fade / Full Detail)").tag("max")
            }
            HStack {
                Text("Draw Distance")
                Slider(value: $enhancedGraphics.draw_distance_scale, in: 1.0...4.0, step: 0.5)
                Text(String(format: "%.1fx", enhancedGraphics.draw_distance_scale))
                    .monospacedDigit()
                    .frame(width: 44, alignment: .trailing)
            }
            Picker("Distance Fog", selection: $enhancedGraphics.fog_mode) {
                Text("Default").tag("default")
                Text("2x Farther").tag("far")
                Text("4x Farther").tag("minimal")
                Text("Disabled").tag("off")
            }
            Picker("Anisotropic Filtering", selection: $enhancedGraphics.anisotropic_filtering) {
                Text("Default").tag(0)
                Text("2x").tag(2)
                Text("4x").tag(4)
                Text("8x").tag(8)
                Text("16x (Best)").tag(16)
            }
            Picker("Texture Sharpness (Mipmap Bias)", selection: $enhancedGraphics.texture_lod_bias) {
                Text("Default (0.0)").tag(0.0)
                Text("Sharp (-0.5)").tag(-0.5)
                Text("Extra Sharp (-1.0)").tag(-1.0)
            }
            HStack {
                Text("Camera FOV")
                Slider(
                    value: Binding(
                        get: { Double(enhancedGraphics.fov_override == 0 ? 74 : enhancedGraphics.fov_override) },
                        set: { let v = Int($0.rounded()); enhancedGraphics.fov_override = v <= 74 ? 0 : v }
                    ),
                    in: 74...120,
                    step: 1
                )
                Text(enhancedGraphics.fov_override == 0 ? "Default" : "\(enhancedGraphics.fov_override)°")
                    .monospacedDigit()
                    .frame(width: 52, alignment: .trailing)
            }
            Picker("Menu Blur / Effects Quality", selection: $enhancedGraphics.blur_quality) {
                Text("Default (1x)").tag(1)
                Text("2x").tag(2)
                Text("4x").tag(4)
                Text("8x").tag(8)
            }
            Picker("Character Shadow Resolution", selection: $enhancedGraphics.shadow_resolution) {
                Text("Default (1x)").tag(1)
                Text("2x (256 / 128)").tag(2)
                Text("4x (512 / 256)").tag(4)
                Text("8x (1024 / 512)").tag(8)
            }
            Toggle("Alpha-to-Coverage (Foliage Anti-Aliasing)", isOn: $enhancedGraphics.alpha_to_coverage)
            Toggle("Force Trilinear Texture Filtering", isOn: $enhancedGraphics.trilinear_filtering)
            Toggle("Disable Bloom / Glare", isOn: $enhancedGraphics.disable_bloom)
            Toggle("Disable Motion Blur", isOn: $enhancedGraphics.disable_motion_blur)
            Toggle("Disable Screen Distortion / Psychedelic Warp", isOn: $enhancedGraphics.disable_screen_distortion)
            Text("Applied at launch via libpsygraphics.dylib. When all options are Default, Psychonauts launches untouched.")
                .font(.caption)
                .foregroundStyle(.secondary)
        } header: {
            HStack {
                Text("Enhanced Graphics")
                Spacer()
                if !enhancedGraphics.isDefault {
                    Button("Reset to Default") {
                        resetEnhancedGraphics()
                    }
                    .controlSize(.small)
                }
            }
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
            Text("Settings: \(MacLauncherCore.displaySettingsURL.path)")
                .font(.caption)
                .foregroundStyle(.secondary)
        }
    }

    @ViewBuilder
    private var controlsTabSections: some View {
        Section("Save Profiles") {
            HStack(spacing: 10) {
                VStack(alignment: .leading, spacing: 2) {
                    if profileNames.isEmpty {
                        Text("No save profiles found yet")
                            .font(.subheadline.weight(.medium))
                        Text("Create a profile in-game and the launcher will auto-sync your camera and controls to it.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                    } else {
                        Text("Auto-synced to \(profileNames.count) profile\(profileNames.count == 1 ? "" : "s")")
                            .font(.subheadline.weight(.medium))
                        Text(profileNames.joined(separator: ", "))
                            .font(.caption)
                            .foregroundStyle(.secondary)
                    }
                }
                Spacer()
                Button("Sync Profiles") {
                    syncProfilesNow(showFeedback: true)
                }
                .controlSize(.small)
            }
        }

        Section("Camera Behavior & Feel") {
            Picker("Horizontal Camera (X)", selection: $controls.modern_cam_horiz) {
                Text("Modern (Right = Look Right)").tag(true)
                Text("Classic 2005 (Inverted X)").tag(false)
            }
            Picker("Vertical Camera (Y)", selection: $controls.modern_cam_vert) {
                Text("Modern (Up = Look Up)").tag(true)
                Text("Inverted (Flight Style)").tag(false)
            }
            Picker("First-Person Vertical Aim", selection: $controls.invert_fp_vert) {
                Text("Standard (Up = Aim Up)").tag(false)
                Text("Inverted (Flight Style)").tag(true)
            }
            Toggle("Auto-Center Camera Behind Raz While Moving", isOn: $controls.auto_center_camera)
            Toggle("Auto-Level Camera Pitch While Moving (Off = Keep Camera Pitch)", isOn: $controls.auto_level_camera_pitch)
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

            ForEach(ControlPresets.actions) { act in
                Picker(act.label, selection: bindingForAction(act.key, isGamepad: false)) {
                    ForEach(ControlPresets.keyboardOptions) { opt in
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

            ForEach(ControlPresets.actions) { act in
                Picker(act.label, selection: bindingForAction(act.key, isGamepad: true)) {
                    ForEach(ControlPresets.gamepadOptions) { opt in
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
                let fallbackOpts = isGamepad ? ControlPresets.gamepadOptions : ControlPresets.keyboardOptions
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
            let label = ControlPresets.actions.first(where: { $0.key == swapped })?.label ?? swapped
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
        let loaded = MacLauncherCore.loadAll()
        s = loaded.settings
        fixes = loaded.fixes
        controls = loaded.controls
        enhancedGraphics = loaded.enhancedGraphics
        gameDir = loaded.gameDir
        validGame = MacLauncherCore.isValidGameDir(gameDir)
        extraArgs = loaded.extraArgs
        profilesFound = loaded.profilesFound
        profileNames = loaded.profileNames
        syncResolutionSelection()
        DispatchQueue.main.async { isLoading = false }
    }

    private func syncProfilesNow(showFeedback: Bool) {
        let (modified, total) = MacLauncherCore.applyProfileFixes(
            controls: controls,
            fixControllerSpin: fixes.fix_controller_spin,
            gameDir: gameDir
        )
        profilesFound = total
        profileNames = MacLauncherCore.listProfileNames(gameDir: gameDir)
        if showFeedback {
            if total == 0 {
                showToast("No save profiles found yet. Launch Psychonauts and create a profile first.")
            } else if modified > 0 {
                showToast("Synced controls to \(modified) of \(total) profile\(total == 1 ? "" : "s").")
            } else {
                showToast("All \(total) profile\(total == 1 ? "" : "s") are already up to date.")
            }
        }
    }

    private func startProfileWatcher(pid: pid_t) {
        profileWatchTimer?.invalidate()
        profileWatchTimer = Timer.scheduledTimer(withTimeInterval: 2.5, repeats: true) { timer in
            let alive = (kill(pid, 0) == 0)
            let (modified, total) = MacLauncherCore.applyProfileFixes(
                controls: controls,
                fixControllerSpin: fixes.fix_controller_spin,
                gameDir: gameDir
            )
            profilesFound = total
            profileNames = MacLauncherCore.listProfileNames(gameDir: gameDir)
            if modified > 0 {
                showToast("Auto-synced new profile controls (\(total) total).")
            }
            if !alive {
                timer.invalidate()
                profileWatchTimer = nil
            }
        }
    }

    private func restoreDefaults() {
        isLoading = true
        s = DisplaySettingsData()
        if let rec = displayInfo.recommended {
            s.screen_width = rec.0
            s.screen_height = rec.1
        }
        fixes = ModernizationFixesData()
        enhancedGraphics = EnhancedGraphicsData()
        controls = ControlSettingsData(
            keyboard_bindings: ControlPresets.modernKeyboard,
            gamepad_bindings: ControlPresets.modernGamepad
        )
        syncResolutionSelection()
        DispatchQueue.main.async {
            isLoading = false
            saveImmediate()
            showToast("Restored recommended display, camera, and control defaults.")
        }
    }

    private func restoreGameDefaults() {
        isLoading = true
        s = DisplaySettingsData()
        if let rec = displayInfo.recommended {
            s.screen_width = rec.0
            s.screen_height = rec.1
        }
        fixes = ModernizationFixesData(
            uninvert_camera: false,
            disable_smart_camera: false,
            fix_controller_spin: false,
            macos_disable_retina_hidpi: false,
            macos_disable_steam_overlay: false
        )
        enhancedGraphics = EnhancedGraphicsData()
        controls = ControlSettingsData(
            modern_cam_horiz: false,
            modern_cam_vert: false,
            invert_fp_vert: false,
            auto_center_camera: true,
            auto_level_camera_pitch: true,
            enable_rumble: true,
            mouse_sensitivity: 0.50,
            joystick_deadzone: 0.15,
            keyboard_bindings: ControlPresets.classicKeyboard,
            gamepad_bindings: ControlPresets.classicGamepad
        )
        extraArgs = ""
        syncResolutionSelection()
        DispatchQueue.main.async {
            isLoading = false
            saveImmediate()
            showToast("Reset all settings to original Psychonauts (2005) defaults.")
        }
    }

    private func resetEnhancedGraphics() {
        enhancedGraphics = EnhancedGraphicsData()
        saveImmediate()
        showToast("Reset Enhanced Graphics to original game defaults.")
    }

    private func scheduleAutoSave() {
        guard !isLoading else { return }
        pendingSave?.cancel()
        let work = DispatchWorkItem { saveImmediate() }
        pendingSave = work
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.12, execute: work)
    }

    private func saveImmediate() {
        pendingSave?.cancel()
        pendingSave = nil
        do {
            let (_, total) = try MacLauncherCore.saveAll(
                settings: s,
                fixes: fixes,
                controls: controls,
                enhancedGraphics: enhancedGraphics,
                gameDir: gameDir,
                extraArgs: extraArgs
            )
            validGame = MacLauncherCore.isValidGameDir(gameDir)
            profilesFound = total
            profileNames = MacLauncherCore.listProfileNames(gameDir: gameDir)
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
            let pid = try MacLauncherCore.launchGame(
                gameDir: gameDir,
                settings: s,
                fixes: fixes,
                controls: controls,
                enhancedGraphics: enhancedGraphics,
                extraArgs: extraArgs
            )
            showToast("Launching Psychonauts…")
            startProfileWatcher(pid: pid)
            let activateGame = {
                if let running = NSRunningApplication(processIdentifier: pid) {
                    running.activate(options: [.activateIgnoringOtherApps])
                }
            }
            activateGame()
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.5, execute: activateGame)
            DispatchQueue.main.asyncAfter(deadline: .now() + 1.5, execute: activateGame)
        } catch {
            showToast(error.localizedDescription)
        }
    }

    private func checkUpdates(manual: Bool) {
        Task.detached {
            do {
                let info = try await MacLauncherCore.checkForUpdate()
                await MainActor.run {
                    availableUpdate = info
                    if info == nil && manual {
                        showToast("Psychonauts Launcher is up to date.")
                    }
                }
            } catch {
                if manual {
                    await MainActor.run { showToast("Update check failed: \(error.localizedDescription)") }
                }
            }
        }
    }

    private func installUpdate(_ upd: ReleaseUpdate) {
        guard !isUpdating else { return }
        isUpdating = true
        showToast("Downloading & installing \(upd.tag)…")
        Task.detached {
            do {
                let msg = try await MacLauncherCore.installDMGUpdate(upd)
                await MainActor.run {
                    isUpdating = false
                    availableUpdate = nil
                    showToast(msg)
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
            ContentView().frame(minWidth: 680, minHeight: 740)
        }
    }
}
