import Foundation
import SwiftUI
import AppKit

struct ModPack: Identifiable {
    let id: String
    let name: String
    let version: String
    let author: String
    let enabled: Bool
    let requires: String
    let incompatible: String
    let clientRequired: Bool
}

enum ModPacks {
    private struct Manifest: Decodable {
        let formatVersion: Int
        let id: String
        let name: String
        let version: String
        let author: String?
        let requires: String?
        let incompatible: String?
        let clientRequired: Bool?
    }

    static var folder: URL {
        if let path = ProcessInfo.processInfo.environment["BRAIN_TUMBLER_MODS_DIR"], !path.isEmpty {
            return URL(fileURLWithPath: path, isDirectory: true)
        }
        return FileManager.default.homeDirectoryForCurrentUser
            .appendingPathComponent("Library/Application Support/BrainTumblerMultiplayer/mods", isDirectory: true)
    }

    private static func plain(_ url: URL, directory: Bool = false) -> Bool {
        guard let values = try? url.resourceValues(forKeys: [.isSymbolicLinkKey, .isDirectoryKey, .isRegularFileKey]),
              values.isSymbolicLink != true else { return false }
        return directory ? values.isDirectory == true : values.isRegularFile == true
    }

    static func installed(in root: URL) throws -> [ModPack] {
        guard plain(root, directory: true) else { return [] }
        let folders = try FileManager.default.contentsOfDirectory(at: root, includingPropertiesForKeys: nil)
            .sorted { $0.lastPathComponent < $1.lastPathComponent }
        var result: [ModPack] = []
        for folder in folders {
            let id = folder.lastPathComponent
            guard id.range(of: "^[a-z0-9][a-z0-9_-]{0,63}$", options: .regularExpression) != nil,
                  plain(folder, directory: true) else { continue }
            let file = folder.appendingPathComponent("manifest.json")
            guard plain(file), let handle = try? FileHandle(forReadingFrom: file) else { continue }
            let data = try? handle.read(upToCount: 65537)
            try? handle.close()
            guard let data, data.count <= 65536,
                  let manifest = try? JSONDecoder().decode(Manifest.self, from: data),
                  manifest.formatVersion == 1, manifest.id == id,
                  !manifest.name.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty,
                  !manifest.version.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty,
                  manifest.name.count <= 128, manifest.version.count <= 128,
                  (manifest.author ?? "").count <= 1024,
                  (manifest.requires ?? "").count <= 1024, (manifest.incompatible ?? "").count <= 1024 else { continue }
            let active = plain(folder.appendingPathComponent("main.lua"))
            let disabled = plain(folder.appendingPathComponent("main.lua.disabled"))
            if active != disabled {
                result.append(ModPack(id: id, name: manifest.name, version: manifest.version,
                                      author: manifest.author ?? "", enabled: active, requires: manifest.requires ?? "",
                                      incompatible: manifest.incompatible ?? "", clientRequired: manifest.clientRequired ?? false))
            }
        }
        return result
    }

    static func setEnabled(_ id: String, _ enabled: Bool, in root: URL) throws {
        guard let pack = try installed(in: root).first(where: { $0.id == id }) else {
            throw CocoaError(.fileReadCorruptFile)
        }
        if pack.enabled == enabled { return }
        let folder = root.appendingPathComponent(pack.id, isDirectory: true)
        let source = folder.appendingPathComponent(enabled ? "main.lua.disabled" : "main.lua")
        let target = folder.appendingPathComponent(enabled ? "main.lua" : "main.lua.disabled")
        try FileManager.default.moveItem(at: source, to: target)
    }
}

struct ModPacksSections: View {
    @State private var packs: [ModPack] = []
    @State private var error: String?

    private func refresh() {
        do { packs = try ModPacks.installed(in: ModPacks.folder) }
        catch { self.error = error.localizedDescription }
    }

    var body: some View {
        Section("Mod Packs") {
            Text("Changes apply the next time the game loads mods.")
            Button("Open Mods Folder") {
                do {
                    try FileManager.default.createDirectory(at: ModPacks.folder, withIntermediateDirectories: true)
                    NSWorkspace.shared.open(ModPacks.folder)
                } catch { self.error = error.localizedDescription }
            }
            Button("Refresh") { refresh() }
        }
        Section("Installed Packs") {
            if packs.isEmpty {
                Text("No installed packs. Install a pack in Mod Studio, then refresh.")
            }
            ForEach(packs) { pack in
                Toggle(isOn: Binding(
                    get: { packs.first(where: { $0.id == pack.id })?.enabled ?? false },
                    set: { enabled in
                        do { try ModPacks.setEnabled(pack.id, enabled, in: ModPacks.folder) }
                        catch { self.error = error.localizedDescription }
                        refresh()
                    }
                )) {
                    VStack(alignment: .leading) {
                        Text(pack.name)
                        Text([pack.version, pack.author].filter { !$0.isEmpty }.joined(separator: " · "))
                            .font(.caption).foregroundStyle(.secondary)
                        if !pack.requires.isEmpty { Text("Requires: " + pack.requires).font(.caption) }
                        if !pack.incompatible.isEmpty { Text("Conflicts: " + pack.incompatible).font(.caption) }
                        if pack.clientRequired { Text("Client content required").font(.caption) }
                    }
                }
            }
        }
        .onAppear { refresh() }
        .alert("Could not update mods", isPresented: Binding(
            get: { error != nil }, set: { if !$0 { error = nil } }
        )) { Button("OK") { error = nil } } message: { Text(error ?? "") }
    }
}
