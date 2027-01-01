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
        let description: String?
        let requires: String?
        let incompatible: String?
        let clientRequired: Bool?

        private enum CodingKeys: String, CodingKey {
            case formatVersion, id, name, version, author, description, requires, incompatible, clientRequired
        }

        init(from decoder: Decoder) throws {
            let fields = try decoder.container(keyedBy: CodingKeys.self)
            func optional<T: Decodable>(_ type: T.Type, _ key: CodingKeys) throws -> T? {
                guard fields.contains(key) else { return nil }
                return try fields.decode(type, forKey: key)
            }
            formatVersion = try fields.decode(Int.self, forKey: .formatVersion)
            id = try fields.decode(String.self, forKey: .id)
            name = try fields.decode(String.self, forKey: .name)
            version = try fields.decode(String.self, forKey: .version)
            author = try optional(String.self, .author)
            description = try optional(String.self, .description)
            requires = try optional(String.self, .requires)
            incompatible = try optional(String.self, .incompatible)
            clientRequired = try optional(Bool.self, .clientRequired)
        }
    }

    // JSONDecoder accepts integral decimal numbers for Int. Check the original
    // top-level token as well, matching the pack validator.
    private static func integerVersion(_ data: Data) -> Bool {
        let bytes = Array(data)
        var i = 0, depth = 0, versions = 0
        var keys = Set<String>()
        let allowed: Set<String> = ["formatVersion", "id", "name", "version", "author", "description",
                                    "requires", "incompatible", "clientRequired"]
        func whitespace(_ b: UInt8) -> Bool { b == 32 || b == 9 || b == 10 || b == 13 }
        while i < bytes.count {
            let b = bytes[i]
            if b == 123 || b == 91 { depth += 1; i += 1; continue }
            if b == 125 || b == 93 { depth -= 1; i += 1; continue }
            guard b == 34 else { i += 1; continue }
            let start = i
            i += 1
            while i < bytes.count && bytes[i] != 34 {
                if bytes[i] == 92 { i += 1 }
                i += 1
            }
            guard i < bytes.count else { return false }
            i += 1
            var next = i
            while next < bytes.count && whitespace(bytes[next]) { next += 1 }
            guard depth == 1, next < bytes.count, bytes[next] == 58 else { continue }
            guard let key = try? JSONDecoder().decode(String.self, from: Data(bytes[start..<i])),
                  allowed.contains(key), keys.insert(key).inserted else { return false }
            guard key == "formatVersion" else { continue }
            versions += 1
            next += 1
            while next < bytes.count && whitespace(bytes[next]) { next += 1 }
            guard next < bytes.count, bytes[next] == 49 else { return false }
            next += 1
            while next < bytes.count && whitespace(bytes[next]) { next += 1 }
            guard next < bytes.count, bytes[next] == 44 || bytes[next] == 125 else { return false }
        }
        return versions == 1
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
            guard let data, data.count <= 65536, integerVersion(data),
                  let manifest = try? JSONDecoder().decode(Manifest.self, from: data),
                  manifest.formatVersion == 1, manifest.id == id,
                  !manifest.name.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty,
                  !manifest.version.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty,
                  manifest.name.count <= 128, manifest.version.count <= 128,
                  (manifest.author ?? "").count <= 1024,
                  (manifest.description ?? "").count <= 1024,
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

    static func remove(_ id: String, in root: URL) throws -> URL {
        guard let pack = try installed(in: root).first(where: { $0.id == id }) else {
            throw CocoaError(.fileReadCorruptFile)
        }
        let directory = root.standardizedFileURL
        guard directory.path != "/" else { throw CocoaError(.fileWriteInvalidFileName) }
        let backups = directory.deletingLastPathComponent()
            .appendingPathComponent(directory.lastPathComponent + "-backups", isDirectory: true)
        let fm = FileManager.default
        if fm.fileExists(atPath: backups.path) && !plain(backups, directory: true) {
            throw CocoaError(.fileWriteInvalidFileName)
        }
        try fm.createDirectory(at: backups, withIntermediateDirectories: true)
        guard plain(backups, directory: true) else { throw CocoaError(.fileWriteInvalidFileName) }
        let container = backups.appendingPathComponent(pack.id + "-" + UUID().uuidString, isDirectory: true)
        try fm.createDirectory(at: container, withIntermediateDirectories: false)
        let saved = container.appendingPathComponent(pack.id, isDirectory: true)
        try fm.moveItem(at: directory.appendingPathComponent(pack.id), to: saved)
        return saved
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
                        Text([pack.version, pack.author].filter { !$0.isEmpty }.joined(separator: " Â· "))
                            .font(.caption).foregroundStyle(.secondary)
                        if !pack.requires.isEmpty { Text("Requires: " + pack.requires).font(.caption) }
                        if !pack.incompatible.isEmpty { Text("Conflicts: " + pack.incompatible).font(.caption) }
                        if pack.clientRequired { Text("Client content required").font(.caption) }
                    }
                }
                Button("Remove " + pack.name) {
                    let alert = NSAlert()
                    alert.messageText = "Remove " + pack.name + "?"
                    alert.informativeText = "Close the game first. The pack will be moved to a backup folder."
                    alert.addButton(withTitle: "Cancel")
                    alert.addButton(withTitle: "Remove")
                    if alert.runModal() == .alertSecondButtonReturn {
                        do {
                            let saved = try ModPacks.remove(pack.id, in: ModPacks.folder)
                            let result = NSAlert()
                            result.messageText = "Pack moved to backup"
                            result.informativeText = saved.path
                            result.runModal()
                        } catch { self.error = error.localizedDescription }
                        refresh()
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
