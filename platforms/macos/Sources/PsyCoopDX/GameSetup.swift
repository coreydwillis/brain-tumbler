import AppKit
import LauncherCore
import SwiftUI
import UniformTypeIdentifiers

/// Selection returned by GameSetup: either a native macOS Psychonauts.app or a Windows
/// Steam/GOG folder paired with the locally built Apple Silicon recompilation.
struct GameSelection {
    let engine: GameEngineKind
    let url: URL
}

/// Which copy of Psychonauts should PsyCoopDX use? Opens when the game isn't found, when there are
/// several copies and none was chosen yet, and with --choose-game (or holding Option on launch).
@MainActor
enum GameSetup {
    static func choose(currentEngine: GameEngineKind, currentNative: URL?, currentWindowsDir: URL?) -> GameSelection? {
        let model = GameSetupModel(
            currentEngine: currentEngine,
            currentNative: currentNative,
            currentWindowsDir: currentWindowsDir
        )
        let window = NSWindow(contentRect: .zero, styleMask: [.titled, .closable], backing: .buffered, defer: false)
        window.isReleasedWhenClosed = false
        window.title = "Brain Tumbler / PsyCoopDX"
        let content = NSHostingController(rootView: GameSetupView(model: model))
        content.sizingOptions = .preferredContentSize
        window.contentViewController = content

        // A Dock icon while the window is open, so it can be found again behind other windows
        NSApp.setActivationPolicy(.regular)
        defer { NSApp.setActivationPolicy(.accessory) }
        let center = NotificationCenter.default
        let closed = center.addObserver(forName: NSWindow.willCloseNotification, object: window, queue: nil) { _ in
            NSApp.stopModal(withCode: .cancel)
        }
        // Coming back from Steam, GOG or Finder is when a new install shows up
        let active = center.addObserver(forName: NSApplication.didBecomeActiveNotification, object: nil, queue: nil) { _ in
            MainActor.assumeIsolated {
                model.lookForGame()
                model.refreshRecomp()
            }
        }
        defer {
            center.removeObserver(closed)
            center.removeObserver(active)
        }

        content.view.layoutSubtreeIfNeeded()
        window.setContentSize(content.view.fittingSize)
        window.center()
        NSApp.activate(ignoringOtherApps: true)
        window.makeKeyAndOrderFront(nil)
        let answer = NSApp.runModal(for: window)
        window.orderOut(nil)
        guard answer == .OK else { return nil }
        switch model.engine {
        case .native:
            return model.selected.map { GameSelection(engine: .native, url: $0) }
        case .recomp:
            return model.windowsGameDir.map { GameSelection(engine: .recomp, url: $0) }
        }
    }
}

@MainActor
final class GameSetupModel: ObservableObject {
    enum Status {
        case notFound, ready, several, wrong(String)
    }

    enum RecompStatus {
        case needFolder
        case invalidExe(String)
        case missingTools([String])
        case readyToBuild
        case building
        case buildFailed(String)
        case readyToPlay
    }

    @Published var engine: GameEngineKind
    @Published var copies: [GameCopy] = []
    @Published var selected: URL?
    @Published var status = Status.notFound

    @Published var windowsGameDir: URL?
    @Published var recompStatus = RecompStatus.needFolder
    @Published var buildLog: String = ""
    @Published var isBuilding: Bool = false

    private var picked: GameCopy?

    init(currentEngine: GameEngineKind, currentNative: URL?, currentWindowsDir: URL?) {
        self.engine = currentEngine
        self.picked = currentNative.flatMap { GameFinder.copy(at: $0) }
        self.selected = picked?.url
        self.windowsGameDir = currentWindowsDir
        lookForGame(force: true)
        refreshRecomp()
    }

    var canPlay: Bool {
        switch engine {
        case .native:
            return selected != nil
        case .recomp:
            if case .readyToPlay = recompStatus { return windowsGameDir != nil }
            return false
        }
    }

    /// Keeps the player's choice while that copy is still there
    func lookForGame(force: Bool = false) {
        var found = GameFinder.findAll()
        if let picked, GameFinder.copy(at: picked.url) != nil {
            found.removeAll { $0.url == picked.url }
            found.insert(picked, at: 0)
        }
        if found == copies && !force { return }
        copies = found
        if !copies.contains(where: { $0.url == selected }) { selected = copies.first?.url }
        status = copies.isEmpty ? .notFound : copies.count == 1 ? .ready : .several
    }

    func browseNative() {
        let panel = NSOpenPanel()
        panel.title = "Choose Psychonauts"
        panel.message = "Choose Psychonauts.app or the folder it's in."
        panel.prompt = "Choose"
        panel.canChooseFiles = true
        panel.canChooseDirectories = true
        panel.allowedContentTypes = [.application]
        panel.directoryURL = selected?.deletingLastPathComponent() ?? URL(fileURLWithPath: "/Applications")
        guard panel.runModal() == .OK, let url = panel.url else { return }
        guard let game = GameFinder.copy(near: url) else {
            status = .wrong(url.path)
            return
        }
        picked = game
        selected = game.url
        lookForGame(force: true)
    }

    func refreshRecomp() {
        if isBuilding { return }
        guard let dir = windowsGameDir else {
            recompStatus = .needFolder
            return
        }
        let state = RecompEngine.readiness(windowsGameDir: dir)
        if !state.hasSupportedWindowsExe {
            recompStatus = .invalidExe(dir.path)
            return
        }
        if state.canLaunch {
            recompStatus = .readyToPlay
        } else if !state.missingTools.isEmpty {
            recompStatus = .missingTools(state.missingTools)
        } else {
            recompStatus = .readyToBuild
        }
    }

    func browseWindowsFolder() {
        let panel = NSOpenPanel()
        panel.title = "Choose Windows Psychonauts Folder"
        panel.message = "Choose the Windows Steam or GOG Psychonauts folder containing Psychonauts.exe."
        panel.prompt = "Choose"
        panel.canChooseFiles = true
        panel.canChooseDirectories = true
        panel.directoryURL = windowsGameDir ?? FileManager.default.homeDirectoryForCurrentUser
        guard panel.runModal() == .OK, let url = panel.url else { return }
        var isDir: ObjCBool = false
        if FileManager.default.fileExists(atPath: url.path, isDirectory: &isDir), !isDir.boolValue {
            windowsGameDir = url.deletingLastPathComponent()
        } else {
            windowsGameDir = url
        }
        refreshRecomp()
    }

    func buildAppleSiliconRecomp() {
        guard let gameDir = windowsGameDir, !isBuilding else { return }
        isBuilding = true
        recompStatus = .building
        buildLog = "Preparing Apple Silicon build...\n"

        let appSupport = RecompEngine.defaultAppSupport()
        let decompRepo = appSupport.appendingPathComponent("BrainTumbler/decomp", isDirectory: true)
        let outputBin = RecompEngine.cachedBinaryURL(appSupport: appSupport)

        DispatchQueue.global(qos: .userInitiated).async { [weak self] in
            let script = """
            set -euo pipefail
            export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:$PATH"
            DECOMP_DIR="$1"
            GAME_DIR="$2"
            OUT_BIN="$3"
            DECOMP_COMMIT="$4"
            mkdir -p "$(dirname "$DECOMP_DIR")" "$(dirname "$OUT_BIN")"
            if [ ! -d "$DECOMP_DIR/.git" ]; then
                echo "Initializing psychonauts-decomp..."
                git init "$DECOMP_DIR"
                git -C "$DECOMP_DIR" remote add origin https://github.com/coreydwillis/psychonauts-decomp.git
            fi
            echo "Fetching pinned psychonauts-decomp commit $DECOMP_COMMIT..."
            git -C "$DECOMP_DIR" fetch --depth 1 origin "$DECOMP_COMMIT"
            git -C "$DECOMP_DIR" checkout --force FETCH_HEAD
            if [ "$(sysctl -n hw.optional.arm64 2>/dev/null || echo 0)" = "1" ]; then
                echo "Building native arm64 Apple Silicon binary..."
                /usr/bin/arch -arm64 /bin/bash "$DECOMP_DIR/recomp/build_recomp.sh" "$GAME_DIR" "$OUT_BIN"
                if ! lipo -archs "$OUT_BIN" 2>/dev/null | grep -qw arm64; then
                    echo "Error: expected arm64 binary at $OUT_BIN" >&2
                    exit 1
                fi
            else
                bash "$DECOMP_DIR/recomp/build_recomp.sh" "$GAME_DIR" "$OUT_BIN"
            fi
            """

            let process = Process()
            process.executableURL = URL(fileURLWithPath: "/bin/bash")
            process.arguments = [
                "-c", script, "--",
                decompRepo.path, gameDir.path, outputBin.path, RecompEngine.pinnedDecompCommit
            ]

            let pipe = Pipe()
            process.standardOutput = pipe
            process.standardError = pipe

            pipe.fileHandleForReading.readabilityHandler = { handle in
                let data = handle.availableData
                guard !data.isEmpty, let chunk = String(data: data, encoding: .utf8) else { return }
                DispatchQueue.main.async {
                    guard let self else { return }
                    self.buildLog += chunk
                    if self.buildLog.count > 12000 {
                        self.buildLog = String(self.buildLog.suffix(8000))
                    }
                }
            }

            do {
                try process.run()
                process.waitUntilExit()
                pipe.fileHandleForReading.readabilityHandler = nil
                let exitCode = process.terminationStatus
                DispatchQueue.main.async {
                    guard let self else { return }
                    self.isBuilding = false
                    if exitCode == 0 {
                        self.refreshRecomp()
                    } else {
                        self.recompStatus = .buildFailed("Build exited with status \(exitCode). Check the log below.")
                    }
                }
            } catch {
                pipe.fileHandleForReading.readabilityHandler = nil
                DispatchQueue.main.async {
                    guard let self else { return }
                    self.isBuilding = false
                    self.recompStatus = .buildFailed(error.localizedDescription)
                }
            }
        }
    }
}

struct GameSetupView: View {
    @ObservedObject var model: GameSetupModel

    private static let steamStore = URL(string: "https://store.steampowered.com/app/3830/Psychonauts/")!
    private static let gogStore = URL(string: "https://www.gog.com/en/game/psychonauts")!

    var body: some View {
        VStack(alignment: .leading, spacing: 16) {
            banner
            Picker("Engine", selection: $model.engine) {
                Text("Native macOS App").tag(GameEngineKind.native)
                Text("Apple Silicon Recomp").tag(GameEngineKind.recomp)
            }
            .pickerStyle(.segmented)
            .disabled(model.isBuilding)

            if model.engine == .native {
                nativeSection
            } else {
                recompSection
            }

            HStack {
                Spacer()
                Button("Quit") { NSApp.stopModal(withCode: .cancel) }
                    .keyboardShortcut(.cancelAction)
                    .disabled(model.isBuilding)
                Button("Play") { NSApp.stopModal(withCode: .OK) }
                    .keyboardShortcut(.defaultAction)
                    .disabled(!model.canPlay || model.isBuilding)
            }
            .controlSize(.large)
        }
        .padding(20)
        .frame(width: 600)
        .fixedSize(horizontal: false, vertical: true)
    }

    private var nativeSection: some View {
        VStack(alignment: .leading, spacing: 12) {
            statusBar
            VStack(spacing: 8) {
                if !model.copies.isEmpty { copyList }
                row(title: model.copies.isEmpty ? "Already installed?" : "Somewhere else",
                    detail: "Choose Psychonauts.app or the folder it's in") {
                    Button("Choose App…") { model.browseNative() }
                }
                if model.copies.isEmpty {
                    row(title: "Don't have it yet?", detail: "This window finds it once it's installed") {
                        Button("Steam") { NSWorkspace.shared.open(Self.steamStore) }
                        Button("GOG") { NSWorkspace.shared.open(Self.gogStore) }
                    }
                }
            }
        }
    }

    private var recompSection: some View {
        VStack(alignment: .leading, spacing: 12) {
            recompStatusBar
            VStack(spacing: 8) {
                row(title: "Windows Psychonauts Folder",
                    detail: model.windowsGameDir.map { ($0.path as NSString).abbreviatingWithTildeInPath }
                        ?? "Select your Windows Steam or GOG Psychonauts folder (with Psychonauts.exe)") {
                    Button("Choose Folder…") { model.browseWindowsFolder() }
                        .disabled(model.isBuilding)
                }
                row(title: "Native Apple Silicon Build (Metal)",
                    detail: (RecompEngine.cachedBinaryURL().path as NSString).abbreviatingWithTildeInPath) {
                    Button(model.isBuilding ? "Building…" : "Build Apple Silicon Version") {
                        model.buildAppleSiliconRecomp()
                    }
                    .disabled(model.isBuilding || model.windowsGameDir == nil || {
                        if case .invalidExe = model.recompStatus { return true }
                        if case .missingTools = model.recompStatus { return true }
                        return false
                    }())
                }
            }
            if !model.buildLog.isEmpty {
                ScrollView {
                    Text(verbatim: model.buildLog)
                        .font(.system(size: 11, design: .monospaced))
                        .frame(maxWidth: .infinity, alignment: .leading)
                        .textSelection(.enabled)
                }
                .frame(height: 120)
                .padding(8)
                .background(Color.black.opacity(0.08))
                .clipShape(RoundedRectangle(cornerRadius: 6))
            }
        }
    }

    private var banner: some View {
        let accent = NSColor.controlAccentColor.usingColorSpace(.sRGB)?.blended(withFraction: 0.55, of: .black) ?? .black
        return VStack(alignment: .leading, spacing: 2) {
            Text("BRAIN TUMBLER / PSYCOOPDX").font(.caption)
            Text("Choose Your Game").font(.title.bold())
            Text("Play from your native macOS copy or build the native Apple Silicon recomp from your Windows copy.")
        }
        .foregroundColor(.white)
        .padding(.horizontal, 24)
        .padding(.vertical, 18)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(LinearGradient(colors: [Color(nsColor: accent), Color(white: 0.06)],
                                   startPoint: .leading, endPoint: .trailing))
        .clipShape(RoundedRectangle(cornerRadius: 10))
    }

    private var statusBar: some View {
        let (icon, color, text): (String, Color, String) = {
            switch model.status {
            case .notFound:
                return ("exclamationmark.triangle.fill", .orange,
                        "Psychonauts wasn't found. If it's installed, choose it. If not, install it and come back here.")
            case .ready:
                return ("checkmark.circle.fill", .green, "Psychonauts is ready to play.")
            case .several:
                return ("info.circle.fill", .accentColor, "Choose the copy to use for multiplayer. You're only asked once.")
            case .wrong(let path):
                return ("xmark.octagon.fill", .red,
                        "Psychonauts isn't in \(path). Choose Psychonauts.app or the folder it's in.")
            }
        }()
        return statusCard(icon: icon, color: color, text: text)
    }

    private var recompStatusBar: some View {
        let (icon, color, text): (String, Color, String) = {
            switch model.recompStatus {
            case .needFolder:
                return ("info.circle.fill", .accentColor,
                        "Pick your Windows Steam or GOG Psychonauts folder to build and run natively on Apple Silicon.")
            case .invalidExe(let path):
                return ("xmark.octagon.fill", .red,
                        "No supported Steam/GOG Psychonauts.exe found in \(path).")
            case .missingTools(let tools):
                return ("exclamationmark.triangle.fill", .orange,
                        "Missing build tools: \(tools.joined(separator: ", ")). Install Xcode Command Line Tools and CMake (brew install cmake).")
            case .readyToBuild:
                return ("hammer.fill", .accentColor,
                        "Windows Psychonauts.exe verified. Click Build Apple Silicon Version to compile it locally (takes 1 to 2 minutes once).")
            case .building:
                return ("gearshape.2.fill", .accentColor,
                        "Translating and building native Apple Silicon executable...")
            case .buildFailed(let err):
                return ("xmark.octagon.fill", .red, err)
            case .readyToPlay:
                return ("checkmark.circle.fill", .green,
                        "Apple Silicon build is ready to play (standalone native engine; multiplayer hooks in progress).")
            }
        }()
        return statusCard(icon: icon, color: color, text: text)
    }

    private func statusCard(icon: String, color: Color, text: String) -> some View {
        HStack(spacing: 12) {
            Image(systemName: icon).foregroundColor(color)
            Text(verbatim: text).fixedSize(horizontal: false, vertical: true)
            Spacer(minLength: 0)
        }
        .padding(12)
        .background(color.opacity(0.12))
        .clipShape(RoundedRectangle(cornerRadius: 8))
        .accessibilityElement(children: .combine)
    }

    private var copyList: some View {
        Picker("Copy of Psychonauts", selection: $model.selected) {
            ForEach(model.copies) { copy in
                VStack(alignment: .leading, spacing: 2) {
                    Text(copy.store.isEmpty ? "Psychonauts" : "Psychonauts on \(copy.store)")
                    Text(verbatim: (copy.url.path as NSString).abbreviatingWithTildeInPath)
                        .font(.caption).foregroundColor(.secondary)
                        .lineLimit(1).truncationMode(.middle)
                }
                .padding(.vertical, 4)
                .tag(Optional(copy.url))
            }
        }
        .pickerStyle(.radioGroup)
        .labelsHidden()
        .frame(maxWidth: .infinity, alignment: .leading)
        .padding(12)
        .background(card)
    }

    private var card: some View {
        RoundedRectangle(cornerRadius: 8).fill(Color.primary.opacity(0.05))
    }

    private func row<Buttons: View>(title: String, detail: String, @ViewBuilder buttons: () -> Buttons) -> some View {
        HStack {
            VStack(alignment: .leading, spacing: 2) {
                Text(title)
                Text(detail).font(.caption).foregroundColor(.secondary)
                    .lineLimit(1).truncationMode(.middle)
            }
            Spacer()
            buttons()
        }
        .padding(12)
        .background(card)
    }
}
