import AppKit
import SwiftUI
import UniformTypeIdentifiers

@MainActor
final class HostingModel: ObservableObject {
    @Published private(set) var setup = Hosting.load()
    @Published var password = ""

    func change(_ edit: (inout HostingSetup) -> Void) {
        edit(&setup)
        try? Hosting.save(setup) // starting a game saves again, and says when it can't
    }

    /// Shows what was changed in the game's own Host menu since
    func reload() {
        let saved = Hosting.load()
        if saved != setup { setup = saved }
    }

    func binding<Value>(_ path: WritableKeyPath<HostingSetup, Value>) -> Binding<Value> {
        Binding(get: { self.setup[keyPath: path] }, set: { value in self.change { $0[keyPath: path] = value } })
    }

    func rule(_ rule: HostingRule) -> Binding<HostingValue> {
        Binding(get: { self.setup.rules[rule.id] ?? rule.normal }, set: { value in self.change { $0.rules[rule.id] = value } })
    }
}

/// The Hosting tab: set up a multiplayer room, start it, and import or export the setup
struct HostingSections: View {
    @ObservedObject var model: HostingModel
    let start: () -> Void
    let notify: (String) -> Void

    private var setup: HostingSetup { model.setup }
    private var mode: HostingChoice {
        Hosting.modes.first { $0.id == setup.mode } ?? HostingChoice(id: setup.mode, name: setup.mode, help: "From a Lua mod.")
    }

    var body: some View {
        Section {
            action("Start Hosting", "Starts Psychonauts and opens your room.") {
                Button("Start Hosting", action: start)
                    .buttonStyle(.borderedProminent)
                    .accessibilityIdentifier("Start Hosting")
            }
            action("Setup File", "Save this setup as a JSON file, or use one you have.") {
                Button("Import…", action: importSetup)
                Button("Export…", action: exportSetup)
            }
            action("Reset Hosting", "Puts every setting on this page back to normal.") {
                Button("Reset", action: reset)
            }
        } header: {
            Text("Host a Game")
        } footer: {
            Text("The Host menu in the game has the same settings. Either one works.")
        }

        Section("Game") {
            Picker(selection: Binding(get: { setup.mode }, set: { new in model.change { $0.setMode(new) } })) {
                ForEach(Hosting.modes) { Text($0.name).tag($0.id) }
                if !Hosting.modes.contains(where: { $0.id == setup.mode }) { Text(setup.mode).tag(setup.mode) }
            } label: {
                Text("Game Mode")
                Text(mode.help)
            }
            if setup.picksWorld {
                Picker("Start In", selection: model.binding(\.startLevel)) {
                    ForEach(Hosting.worlds) { Text($0.name).tag($0.id) }
                }
            }
            if setup.mode == "coop" {
                Toggle(isOn: model.binding(\.storyCutscenes)) {
                    Text("Story Cutscenes")
                    Text("Off skips them, so the group can keep playing.")
                }
            }
        }

        Section {
            Picker(selection: model.binding(\.who)) {
                ForEach(Hosting.whoCanJoin) { Text($0.name).tag($0.id) }
            } label: {
                Text("Who Can Join")
                Text(Hosting.whoCanJoin.first { $0.id == setup.who }?.help ?? "")
            }
            HostingTextRow(title: "Password", prompt: "None", secret: true, value: model.password,
                           valid: { Hosting.validText($0, limit: 64) }, set: { model.password = $0 })
            if setup.who != "network" && !model.password.isEmpty {
                Toggle(isOn: model.binding(\.invitesIncludePassword)) {
                    Text("Invites Include Password")
                    Text("Invited friends skip typing it. Anyone who gets the invite can join.")
                }
            }
            HostingTextRow(title: "Room Name", prompt: "Your name's Lobby", value: setup.roomName,
                           valid: { Hosting.validText($0, limit: 48) }, set: { new in model.change { $0.roomName = new } })
            if setup.who != "network" {
                HostingTextRow(title: "Room Code", prompt: "New each time", value: setup.roomCode,
                               valid: Hosting.validRoomCode, set: { new in model.change { $0.roomCode = new } })
            }
            HostingTextRow(title: "Game Port", prompt: "27777", value: String(setup.port),
                           valid: { (1024...65535).contains(Int($0) ?? 0) },
                           set: { new in model.change { $0.port = Int(new) ?? 27777 } })
        } header: {
            Text("Room")
        } footer: {
            Text("Set a password to limit who can join. It isn't saved, so type it each time.")
        }

        ForEach(Hosting.groups, id: \.self) { group in
            let rules = Hosting.rules.filter { $0.group == group && $0.applies(to: setup.mode) }
            if !rules.isEmpty {
                Section(group == "This Mode" ? mode.name : group) {
                    ForEach(rules) { row($0) }
                }
            }
        }
    }

    private func action<Buttons: View>(_ title: String, _ detail: String, @ViewBuilder buttons: () -> Buttons) -> some View {
        LabeledContent {
            HStack { buttons() }
        } label: {
            Text(title)
            Text(detail)
        }
    }

    @ViewBuilder
    private func row(_ rule: HostingRule) -> some View {
        let value = model.rule(rule)
        if rule.type == "switch" {
            Toggle(isOn: Binding(get: { value.wrappedValue.isOn }, set: { value.wrappedValue = .on($0) })) {
                Text(rule.label)
                if !rule.help.isEmpty { Text(rule.help) }
            }
        } else {
            Picker(selection: value) {
                ForEach(rule.choices, id: \.value) { Text($0.label).tag($0.value) }
                // Set in a file, to something between the usual choices
                if !rule.choices.contains(where: { $0.value == value.wrappedValue }) {
                    Text(value.wrappedValue.label).tag(value.wrappedValue)
                }
            } label: {
                Text(rule.label)
                if !rule.help.isEmpty { Text(rule.help) }
            }
        }
    }

    // MARK: Files

    private func ask(_ title: String, _ text: String, _ buttons: [String]) -> Int {
        let alert = NSAlert()
        alert.messageText = title
        alert.informativeText = text
        for button in buttons { alert.addButton(withTitle: button) }
        return alert.runModal().rawValue - NSApplication.ModalResponse.alertFirstButtonReturn.rawValue
    }

    private func reset() {
        guard ask("Reset Hosting?", "This puts every setting on this page back to normal.", ["Reset", "Cancel"]) == 0 else { return }
        model.password = ""
        model.change { $0 = HostingSetup() }
    }

    private func importSetup() {
        let panel = NSOpenPanel()
        panel.allowedContentTypes = [.json]
        guard panel.runModal() == .OK, let url = panel.url else { return }
        do {
            let given = try Hosting.read(url, current: setup)
            if let password = given.password { model.password = password }
            model.change { $0 = given.setup }
            if given.skipped.isEmpty {
                notify("Setup imported.")
            } else {
                _ = ask("Setup Imported", "These settings were left out, because they don't exist or can't have that value: "
                    + given.skipped.prefix(12).joined(separator: ", ") + (given.skipped.count > 12 ? " and more." : "."), ["OK"])
            }
        } catch {
            _ = ask("The Setup Wasn't Imported", error.localizedDescription, ["OK"])
        }
    }

    /// Leaves out what lets people in, unless asked
    private func exportSetup() {
        var secrets: [String] = []
        if !model.password.isEmpty { secrets.append("password") }
        if !setup.roomCode.isEmpty { secrets.append("room code") }
        var include = false
        if !secrets.isEmpty {
            let what = secrets.joined(separator: " and ")
            let answer = ask("Include the \(what)?",
                             "Anyone who gets the file can read the \(what). Leave this out if you're sharing it.",
                             ["Leave Out", "Include", "Cancel"])
            if answer == 2 { return }
            include = answer == 1
        }
        let panel = NSSavePanel()
        panel.allowedContentTypes = [.json]
        panel.nameFieldStringValue = "hosting-setup.json"
        guard panel.runModal() == .OK, let url = panel.url else { return }
        do {
            try Hosting.export(setup, to: url, password: include ? model.password : "", withRoomCode: include)
            notify("Setup exported.")
        } catch {
            _ = ask("The Setup Wasn't Exported", error.localizedDescription, ["OK"])
        }
    }
}

/// A text field that keeps the last text that can be used, and turns red for text that can't
private struct HostingTextRow: View {
    let title: String
    let prompt: String
    var secret = false
    let value: String
    let valid: (String) -> Bool
    let set: (String) -> Void
    @State private var text = ""

    var body: some View {
        Group {
            if secret {
                SecureField(title, text: $text, prompt: Text(prompt))
            } else {
                TextField(title, text: $text, prompt: Text(prompt))
            }
        }
        .foregroundStyle(valid(text) ? Color.primary : Color.red)
        .onAppear { text = value }
        .onChange(of: text) { _, new in
            if new != value && valid(new) { set(new) }
        }
        .onChange(of: value) { _, new in
            if new != text { text = new }
        }
    }
}
