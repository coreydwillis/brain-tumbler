import AppKit
import LauncherCore
import SwiftUI
import UniformTypeIdentifiers

/// Which copy of Psychonauts should PsyCoopDX use? Opens when the game isn't found, when there are
/// several copies and none was chosen yet, and with --choose-game. The Windows and Linux windows
/// (GameSetupForm.cs and setup_window.py) have the same layout and words.
@MainActor
enum GameSetup {
    /// The app to play from, or nil when the player closed the window
    static func choose(current: URL?) -> URL? {
        let model = GameSetupModel(current: current)
        let window = NSWindow(contentRect: .zero, styleMask: [.titled, .closable], backing: .buffered, defer: false)
        window.isReleasedWhenClosed = false
        window.title = "PsyCoopDX"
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
            MainActor.assumeIsolated { model.lookForGame() }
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
        return answer == .OK ? model.selected : nil
    }
}

@MainActor
final class GameSetupModel: ObservableObject {
    enum Status {
        case notFound, ready, several, wrong(String)
    }

    @Published var copies: [GameCopy] = []
    @Published var selected: URL?
    @Published var status = Status.notFound
    private var picked: GameCopy?

    init(current: URL?) {
        picked = current.flatMap { GameFinder.copy(at: $0) }
        selected = picked?.url
        lookForGame(force: true)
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

    func browse() {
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
}

struct GameSetupView: View {
    @ObservedObject var model: GameSetupModel

    private static let steamStore = URL(string: "https://store.steampowered.com/app/3830/Psychonauts/")!
    private static let gogStore = URL(string: "https://www.gog.com/en/game/psychonauts")!

    var body: some View {
        VStack(alignment: .leading, spacing: 16) {
            banner
            statusBar
            VStack(spacing: 8) {
                if !model.copies.isEmpty { copyList }
                row(title: model.copies.isEmpty ? "Already installed?" : "Somewhere else",
                    detail: "Choose Psychonauts.app or the folder it's in") {
                    Button("Choose App…") { model.browse() }
                }
                if model.copies.isEmpty {
                    row(title: "Don't have it yet?", detail: "This window finds it once it's installed") {
                        Button("Steam") { NSWorkspace.shared.open(Self.steamStore) }
                        Button("GOG") { NSWorkspace.shared.open(Self.gogStore) }
                    }
                }
            }
            HStack {
                Spacer()
                Button("Quit") { NSApp.stopModal(withCode: .cancel) }
                    .keyboardShortcut(.cancelAction)
                Button("Play") { NSApp.stopModal(withCode: .OK) }
                    .keyboardShortcut(.defaultAction)
                    .disabled(model.selected == nil)
            }
            .controlSize(.large)
        }
        .padding(20)
        .frame(width: 580)
        .fixedSize(horizontal: false, vertical: true)
    }

    private var banner: some View {
        let accent = NSColor.controlAccentColor.usingColorSpace(.sRGB)?.blended(withFraction: 0.55, of: .black) ?? .black
        return VStack(alignment: .leading, spacing: 2) {
            Text("PSYCHONAUTS MULTIPLAYER").font(.caption)
            Text("Choose Your Game").font(.title.bold())
            Text("PsyCoopDX plays from your own copy of Psychonauts.")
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
        return HStack(spacing: 12) {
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
            }
            Spacer()
            buttons()
        }
        .padding(12)
        .background(card)
    }
}
