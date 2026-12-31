import AppKit
import SwiftUI
import UniformTypeIdentifiers

struct CutLevel: Identifiable, Equatable {
    let id: String
    let title: String
    let about: String
}

/// Leftover levels from the player's own disc image, through the cut-levels program (native/levels).
/// The Linux launcher's core/cut_content.py does the same.
enum CutContent {
    struct Failure: LocalizedError {
        let errorDescription: String?
    }

    /// The levels that are ready to play
    static func levels(gameDir: String) throws -> [CutLevel] {
        try run(["list", gameDir]).filter { $0[0] == "level" && $0.count > 3 }
            .map { CutLevel(id: $0[1], title: $0[2], about: $0[3]) }
    }

    /// What to start for the museum. Its door to ActionLand is open when that level is ready
    static func museum(_ ready: [CutLevel]) -> String {
        ready.contains { $0.id == "actionland" } ? "museum_doors" : "museum"
    }

    /// Converts every level on the disc image and puts them in the game folder. `progress` gets what's
    /// happening and how much is done, or nil while that isn't known.
    static func add(image: String, gameDir: String, progress: @escaping (String, Double?) -> Void) throws {
        _ = try run(["add", image, gameDir]) { words in
            if words[0] == "step", words.count > 1 {
                progress(words[1] + "…", nil)
            } else if words[0] == "converting", words.count > 3, let at = Double(words[1]), let all = Double(words[2]), all > 0 {
                progress("Converting \(words[1]) of \(words[2]): \(words[3])", min((at - 0.5) / all, 1))
            }
        }
    }

    static func remove(gameDir: String) throws {
        _ = try run(["remove", gameDir])
    }

    static func scanPrototype(folder: String) throws -> [CutLevel] {
        try run(["prototype-scan", folder]).filter { $0[0] == "prototype" && $0.count > 3 }
            .map { CutLevel(id: $0[1], title: $0[2], about: $0[3]) }
    }

    static func addPrototype(folder: String, gameDir: String, level: String) throws {
        _ = try run(["prototype-add", folder, gameDir, level])
    }

    private static func run(_ arguments: [String], onLine: ([String]) -> Void = { _ in }) throws -> [[String]] {
        let tool = Bundle.main.bundleURL.appendingPathComponent("Contents/Helpers/cut-levels")
        guard FileManager.default.isExecutableFile(atPath: tool.path) else {
            throw Failure(errorDescription: "The converter is missing. Install Brain Tumbler again to put it back.")
        }
        let program = Process()
        let output = Pipe()
        program.executableURL = tool
        program.arguments = arguments
        program.standardInput = FileHandle.nullDevice
        program.standardOutput = output
        try program.run()
        var lines: [[String]] = []
        var rest = Data()
        while case let data = output.fileHandleForReading.availableData, !data.isEmpty {
            rest.append(data)
            while let end = rest.firstIndex(of: 10) {
                let words = String(decoding: rest[rest.startIndex..<end], as: UTF8.self).components(separatedBy: "\t")
                rest = Data(rest[rest.index(after: end)...])
                lines.append(words)
                onLine(words)
            }
        }
        program.waitUntilExit()
        if program.terminationStatus != 0 {
            let error = lines.first { $0[0] == "error" && $0.count > 1 }
            throw Failure(errorDescription: error?[1] ?? "The converter stopped early.")
        }
        return lines
    }
}

/// The Cut Content tab: convert leftover levels from the player's own disc image, and play them
struct CutContentSections: View {
    let gameDir: String
    @Binding var changingFiles: Bool
    let gameRunning: () -> Bool
    let play: (String) -> Void
    let notify: (String) -> Void
    @State private var levels: [CutLevel] = []
    @State private var picked = ""
    @State private var status = ""
    @State private var fraction: Double?
    @State private var busy = false
    @State private var prototypes: [CutLevel] = []
    @State private var prototypeFolder = ""
    @State private var prototypePicked = ""

    var body: some View {
        Section {
            row("Visit the Museum", "Starts single player in the museum.") {
                Button("Visit") { play(CutContent.museum(levels)) }
                    .accessibilityIdentifier("Visit")
            }
        } header: {
            Text("Museum")
        } footer: {
            Text("Walk around the Main Lodge and read how Psychonauts changed between versions. Nothing is saved there. "
                + "With the PS2 levels below, its door to ActionLand is open.")
        }
        .disabled(busy || changingFiles)
        Section {
            row("PS2 Disc Image", status.isEmpty ? "An .iso file of your own US copy. It's only read, never changed." : status) {
                HStack(spacing: 12) {
                    if !status.isEmpty {
                        ProgressView(value: fraction)
                            .progressViewStyle(.linear)
                            .frame(width: 120)
                            .accessibilityLabel("Converting the levels")
                    }
                    Button("Choose…", action: chooseDisc)
                }
            }
            if !levels.isEmpty {
                Picker(selection: $picked) {
                    ForEach(levels) { Text($0.title).tag($0.id) }
                } label: {
                    Text("Installed Level")
                    Text(levels.first { $0.id == picked }?.about ?? "")
                }
                row("Play Level", "Starts single player in this level, with your gameplay options.") {
                    Button("Play Level") { play(picked) }
                        .buttonStyle(.borderedProminent)
                        .accessibilityIdentifier("Play Level")
                }
                row("Remove Levels", "Removes owned PS2 and Xbox levels from the game.") {
                    Button("Remove") {
                        work(done: "The levels are out of the game.") { try CutContent.remove(gameDir: $0) }
                    }
                }
            }
        } header: {
            Text("Levels From the PS2 Disc")
        } footer: {
            Text("The PS2 disc still has 11 test levels and early maps that the PC game doesn't. They're unfinished. "
                + "Nothing is saved while you play one, so your story stays as it is.")
        }
        .disabled(busy || changingFiles)
        Section {
            row("Prototype Folder", "Pick a folder with one Xbox prototype image (.iso or .bin). Any folder name works; pick one prototype at a time.") {
                Button("Choose…", action: choosePrototype)
            }
            if !prototypes.isEmpty {
                Picker(selection: $prototypePicked) {
                    ForEach(prototypes) { Text($0.title).tag($0.id) }
                } label: {
                    Text("Prototype Level")
                    Text("Choose a level to add to the game.")
                }
                row("Add Level", "Prepares the selected level automatically.") {
                    Button("Add Level") { preparePrototype() }
                }
            }
        } header: {
            Text("Xbox Prototypes")
        } footer: {
            Text("Explore prototype levels without saving or story progression.")
        }
        .disabled(busy || changingFiles)
        .onAppear { work { _ in } }
        .onChange(of: changingFiles) { _, active in if !active && !busy { work { _ in } } }
    }

    private func row<Buttons: View>(_ title: String, _ detail: String, @ViewBuilder button: () -> Buttons) -> some View {
        LabeledContent {
            button()
        } label: {
            Text(title)
            Text(detail)
        }
    }

    private func chooseDisc() {
        let panel = NSOpenPanel()
        panel.title = "Choose Your PS2 Disc Image"
        panel.allowedContentTypes = [UTType(filenameExtension: "iso") ?? .diskImage]
        guard panel.runModal() == .OK, let image = panel.url else { return }
        status = "Reading the disc image…"
        fraction = nil
        work(done: "The levels are ready to play.") { game in
            try CutContent.add(image: image.path, gameDir: game) { text, done in
                DispatchQueue.main.async {
                    status = text
                    fraction = done
                }
            }
        }
    }

    private func choosePrototype() {
        let panel = NSOpenPanel()
        panel.title = "Choose a Folder With One Xbox Prototype Image (.iso or .bin)"
        panel.canChooseDirectories = true
        panel.canChooseFiles = false
        guard panel.runModal() == .OK, let folder = panel.url?.path else { return }
        prototypeFolder = ""
        prototypes = []
        prototypePicked = ""
        work(reportErrors: true) { _ in
            let found = try CutContent.scanPrototype(folder: folder)
            DispatchQueue.main.async {
                prototypeFolder = folder
                prototypes = found.filter { $0.about != "Scene conversion required" }
                prototypePicked = prototypes.first?.id ?? ""
                if prototypes.isEmpty {
                    notify("No levels from this prototype can be added yet. Try the February 2005 prototype.")
                } else if prototypes.count < found.count {
                    notify("Some levels from this prototype are not available yet.")
                }
            }
        }
    }

    private func preparePrototype() {
        guard let level = prototypes.first(where: { $0.id == prototypePicked }) else { return }
        let folder = prototypeFolder
        work(done: "The level was added to the level list.") { game in
            try CutContent.addPrototype(folder: folder, gameDir: game, level: level.id)
        }
    }

    /// Runs a task beside the window, then shows the levels that are there. Without a `done` text it's silent.
    private func work(done: String? = nil, reportErrors: Bool = false, _ task: @escaping (String) throws -> Void) {
        guard !busy, !changingFiles else { return }
        if done != nil && gameRunning() {
            status = ""
            notify("Close Psychonauts first.")
            return
        }
        changingFiles = done != nil
        let game = gameDir
        busy = true
        DispatchQueue.global(qos: .userInitiated).async {
            var failure: Error?
            var found: [CutLevel] = []
            do { try task(game) } catch { failure = error }
            do { found = try CutContent.levels(gameDir: game) } catch { failure = failure ?? error }
            let ready = found
            let problem = failure?.localizedDescription
            DispatchQueue.main.async {
                if done != nil { changingFiles = false }
                busy = false
                status = ""
                levels = ready
                if !ready.contains(where: { $0.id == picked }) { picked = ready.first?.id ?? "" }
                if let problem {
                    guard done != nil || reportErrors else { return }
                    let alert = NSAlert()
                    alert.messageText = "Cut Content"
                    alert.informativeText = problem
                    alert.runModal()
                } else if let done, !done.isEmpty {
                    notify(done)
                }
            }
        }
    }
}
