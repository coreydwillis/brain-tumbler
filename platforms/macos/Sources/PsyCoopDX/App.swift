import AppKit
import Combine
import LauncherCore
import SwiftUI
import UniformTypeIdentifiers

enum SidebarTab: String, Hashable, CaseIterable {
    case join = "Join Game"
    case host = "Host Game"
    case profile = "Your Profile"
    case guide = "Controls & Guide"

    var icon: String {
        switch self {
        case .join: return "network"
        case .host: return "server.rack"
        case .profile: return "person.crop.circle"
        case .guide: return "book.pages"
        }
    }
}

enum HostConnectionMode: String, Hashable, CaseIterable {
    case relay = "relay"
    case lan = "lan"

    var title: String {
        switch self {
        case .relay: return "Online (PsyNet)"
        case .lan: return "LAN / Direct IP"
        }
    }

    var hint: String {
        switch self {
        case .relay:
            return "Play over the internet with anyone (direct P2P, no port forwarding or VPN needed). Share your Room Code or list publicly."
        case .lan:
            return "Play on the same Wi-Fi/LAN (auto-discovered) or over Tailscale / Direct UDP with your Invite Code."
        }
    }
}

struct CharacterVisualInfo {
    let role: String
    let usesRazRig: Bool
    let color: Color

    static func info(for id: String) -> CharacterVisualInfo {
        switch id {
        case "raz": return .init(role: "Psychic Cadet", usesRazRig: true, color: Color(red: 0.37, green: 0.88, blue: 0.42))
        case "lili": return .init(role: "Psychic Camper", usesRazRig: false, color: Color(red: 0.91, green: 0.34, blue: 0.60))
        case "dogen": return .init(role: "Tin-Foil Telepath", usesRazRig: false, color: Color(red: 0.36, green: 0.64, blue: 0.96))
        case "sasha": return .init(role: "Psychonauts Agent", usesRazRig: false, color: Color(red: 0.56, green: 0.64, blue: 0.72))
        case "milla": return .init(role: "Levitation Master", usesRazRig: false, color: Color(red: 0.23, green: 0.83, blue: 0.64))
        case "ford": return .init(role: "Camp Leader", usesRazRig: false, color: Color(red: 0.85, green: 0.60, blue: 0.31))
        case "oleander": return .init(role: "Basic Braining Coach", usesRazRig: false, color: Color(red: 0.49, green: 0.66, blue: 0.35))
        case "boyd": return .init(role: "The Milkman", usesRazRig: false, color: Color(red: 0.71, green: 0.49, blue: 0.88))
        case "straitjacket": return .init(role: "Asylum Disguise", usesRazRig: true, color: Color(red: 0.78, green: 0.81, blue: 0.88))
        case "bobby": return .init(role: "Camp Bully", usesRazRig: false, color: Color(red: 0.95, green: 0.49, blue: 0.22))
        case "censor": return .init(role: "Mental Security", usesRazRig: false, color: Color(red: 0.90, green: 0.28, blue: 0.33))
        case "sheegor": return .init(role: "Turtle Lady", usesRazRig: false, color: Color(red: 0.44, green: 0.78, blue: 0.52))
        case "loboto": return .init(role: "Mad Dentist", usesRazRig: false, color: Color(red: 0.76, green: 0.88, blue: 0.94))
        case "gman": return .init(role: "Road Crew Agent", usesRazRig: false, color: Color(red: 0.32, green: 0.38, blue: 0.48))
        case "gloria": return .init(role: "Theater Star", usesRazRig: false, color: Color(red: 0.86, green: 0.42, blue: 0.72))
        case "fred": return .init(role: "Asylum Orderly", usesRazRig: false, color: Color(red: 0.34, green: 0.56, blue: 0.86))
        case "chloe": return .init(role: "Space Believer", usesRazRig: false, color: Color(red: 0.94, green: 0.76, blue: 0.30))
        case "benny": return .init(role: "Bobby's Sidekick", usesRazRig: false, color: Color(red: 0.92, green: 0.62, blue: 0.34))
        case "maloof": return .init(role: "Whispering Rock Camper", usesRazRig: false, color: Color(red: 0.85, green: 0.52, blue: 0.78))
        case "mikhail": return .init(role: "Bear Fighter", usesRazRig: false, color: Color(red: 0.88, green: 0.36, blue: 0.32))
        case "phoebe": return .init(role: "Camp Drummer", usesRazRig: false, color: Color(red: 0.96, green: 0.44, blue: 0.68))
        case "quentin": return .init(role: "Camp DJ", usesRazRig: false, color: Color(red: 0.34, green: 0.84, blue: 0.96))
        case "vernon": return .init(role: "Camp Storyteller", usesRazRig: false, color: Color(red: 0.72, green: 0.82, blue: 0.44))
        case "matador": return .init(role: "Velvetopia Boss", usesRazRig: false, color: Color(red: 0.96, green: 0.24, blue: 0.34))
        case "napoleon": return .init(role: "Waterloo General", usesRazRig: false, color: Color(red: 0.32, green: 0.48, blue: 0.96))
        case "bvraz": return .init(role: "Neon Blacklight Raz", usesRazRig: true, color: Color(red: 0.98, green: 0.28, blue: 0.88))
        case "ninjaford": return .init(role: "Secret Ninja Disguise", usesRazRig: false, color: Color(red: 0.22, green: 0.86, blue: 0.72))
        case "chefford": return .init(role: "Lodge Chef", usesRazRig: false, color: Color(red: 0.96, green: 0.94, blue: 0.86))
        case "kidcoach": return .init(role: "Meat Circus Kid", usesRazRig: false, color: Color(red: 0.92, green: 0.46, blue: 0.28))
        case "cobra": return .init(role: "Velvetopia Wrestler", usesRazRig: false, color: Color(red: 0.24, green: 0.88, blue: 0.42))
        case "butcher": return .init(role: "Meat Circus Boss", usesRazRig: false, color: Color(red: 0.86, green: 0.24, blue: 0.24))
        case "fredtshirt": return .init(role: "Off-Duty Orderly", usesRazRig: false, color: Color(red: 0.72, green: 0.84, blue: 0.96))
        case "crystal": return .init(role: "Camp Cheerleader", usesRazRig: false, color: Color(red: 0.98, green: 0.56, blue: 0.82))
        case "elton": return .init(role: "Lake Explorer", usesRazRig: false, color: Color(red: 0.44, green: 0.86, blue: 0.62))
        case "nils": return .init(role: "Whispering Rock Camper", usesRazRig: false, color: Color(red: 0.56, green: 0.72, blue: 0.96))
        case "jt": return .init(role: "Camp Guitarist", usesRazRig: false, color: Color(red: 0.92, green: 0.68, blue: 0.34))
        case "kitty": return .init(role: "Camp Cheerleader", usesRazRig: false, color: Color(red: 0.96, green: 0.42, blue: 0.72))
        case "franke": return .init(role: "Camp Cheerleader", usesRazRig: false, color: Color(red: 0.72, green: 0.48, blue: 0.96))
        case "clem": return .init(role: "Camp Cheerleader", usesRazRig: false, color: Color(red: 0.36, green: 0.88, blue: 0.78))
        case "scoutford": return .init(role: "Camp Ranger", usesRazRig: false, color: Color(red: 0.62, green: 0.84, blue: 0.44))
        case "skipperford": return .init(role: "Boathouse Captain", usesRazRig: false, color: Color(red: 0.28, green: 0.64, blue: 0.96))
        case "tiger": return .init(role: "Velvetopia Wrestler", usesRazRig: false, color: Color(red: 0.98, green: 0.62, blue: 0.18))
        case "dragon": return .init(role: "Velvetopia Wrestler", usesRazRig: false, color: Color(red: 0.96, green: 0.28, blue: 0.28))
        case "eagle": return .init(role: "Velvetopia Wrestler", usesRazRig: false, color: Color(red: 0.96, green: 0.86, blue: 0.28))
        case "edgar": return .init(role: "Velvetopia Artist", usesRazRig: false, color: Color(red: 0.88, green: 0.34, blue: 0.62))
        case "crispin": return .init(role: "Asylum Orderly", usesRazRig: false, color: Color(red: 0.82, green: 0.90, blue: 0.96))
        case "becky": return .init(role: "Gloria's Theater", usesRazRig: false, color: Color(red: 0.70, green: 0.56, blue: 0.92))
        case "jasper": return .init(role: "Theater Critic", usesRazRig: false, color: Color(red: 0.90, green: 0.64, blue: 0.36))
        case "phantom": return .init(role: "Masked Saboteur", usesRazRig: false, color: Color(red: 0.62, green: 0.28, blue: 0.78))
        case "denmother": return .init(role: "Milkman Boss", usesRazRig: false, color: Color(red: 0.86, green: 0.34, blue: 0.56))
        case "squirt": return .init(role: "Milkman Scout", usesRazRig: false, color: Color(red: 0.34, green: 0.86, blue: 0.52))
        case "kochamara": return .init(role: "Lungfishopolis Boss", usesRazRig: false, color: Color(red: 0.98, green: 0.32, blue: 0.22))
        case "knifethrower": return .init(role: "Meat Circus Troupe", usesRazRig: false, color: Color(red: 0.94, green: 0.44, blue: 0.36))
        case "augustus": return .init(role: "Circus Acrobat", usesRazRig: false, color: Color(red: 0.88, green: 0.24, blue: 0.42))
        case "demonbunny": return .init(role: "Flaming Menace", usesRazRig: false, color: Color(red: 0.98, green: 0.42, blue: 0.56))
        case "burlycensor": return .init(role: "Heavy Enforcer", usesRazRig: false, color: Color(red: 0.92, green: 0.20, blue: 0.26))
        case "bulldog": return .init(role: "Velvetopia Painter", usesRazRig: false, color: Color(red: 0.92, green: 0.54, blue: 0.34))
        case "knight": return .init(role: "Waterloo Champion", usesRazRig: false, color: Color(red: 0.78, green: 0.82, blue: 0.90))
        case "milka": return .init(role: "Camp Secret Agent", usesRazRig: false, color: Color(red: 0.64, green: 0.42, blue: 0.88))
        case "chops": return .init(role: "Whispering Rock Camper", usesRazRig: false, color: Color(red: 0.94, green: 0.62, blue: 0.40))
        case "elka": return .init(role: "Whispering Rock Camper", usesRazRig: false, color: Color(red: 0.71, green: 0.55, blue: 0.88))
        case "bear": return .init(role: "Whispering Rock Wildlife", usesRazRig: false, color: Color(red: 0.67, green: 0.50, blue: 0.35))
        case "cougar": return .init(role: "Whispering Rock Wildlife", usesRazRig: false, color: Color(red: 0.81, green: 0.68, blue: 0.47))
        case "elodio": return .init(role: "Black Velvetopia Boss", usesRazRig: false, color: Color(red: 0.75, green: 0.31, blue: 0.34))
        case "linda": return .init(role: "Lake Oblongata", usesRazRig: false, color: Color(red: 0.56, green: 0.62, blue: 0.39))
        case "megacensor": return .init(role: "Mind Enemy", usesRazRig: false, color: Color(red: 0.74, green: 0.47, blue: 0.35))
        case "squirrel": return .init(role: "Whispering Rock Wildlife", usesRazRig: false, color: Color(red: 0.89, green: 0.60, blue: 0.38))
        case "salamander": return .init(role: "Whispering Rock Wildlife", usesRazRig: false, color: Color(red: 0.50, green: 0.70, blue: 0.52))
        case "collie": return .init(role: "Velvetopia Painter", usesRazRig: false, color: Color(red: 0.79, green: 0.34, blue: 0.25))
        case "dalmatian": return .init(role: "Velvetopia Painter", usesRazRig: false, color: Color(red: 0.85, green: 0.84, blue: 0.29))
        case "stbernard": return .init(role: "Velvetopia Painter", usesRazRig: false, color: Color(red: 0.85, green: 0.61, blue: 0.24))
        case "lampita": return .init(role: "Flamenco Dancer", usesRazRig: false, color: Color(red: 0.85, green: 0.20, blue: 0.23))
        case "bigcensor": return .init(role: "Mind Enemy", usesRazRig: false, color: Color(red: 0.55, green: 0.29, blue: 0.32))
        case "bombcensor": return .init(role: "Mind Enemy", usesRazRig: false, color: Color(red: 0.94, green: 0.54, blue: 0.24))
        case "pokeylope": return .init(role: "Asylum Turtle", usesRazRig: false, color: Color(red: 0.56, green: 0.68, blue: 0.38))
        case "milkman": return .init(role: "Conspiracy Legend", usesRazRig: false, color: Color(red: 0.91, green: 0.93, blue: 0.96))
        case "pigtaildancer": return .init(role: "Party Dancer", usesRazRig: false, color: Color(red: 0.56, green: 0.53, blue: 0.84))
        case "afrodancer": return .init(role: "Party Dancer", usesRazRig: false, color: Color(red: 0.82, green: 0.18, blue: 0.55))
        case "conedancer": return .init(role: "Party Dancer", usesRazRig: false, color: Color(red: 0.89, green: 0.38, blue: 0.23))
        case "tophatdancer": return .init(role: "Party Dancer", usesRazRig: false, color: Color(red: 0.42, green: 0.31, blue: 0.82))
        case "zealot": return .init(role: "Resistance Fighter", usesRazRig: false, color: Color(red: 0.31, green: 0.53, blue: 0.79))
        case "lungfishofficer": return .init(role: "Lungfishopolis Police", usesRazRig: false, color: Color(red: 0.18, green: 0.50, blue: 0.53))
        case "lungfishlady": return .init(role: "Lungfishopolis Citizen", usesRazRig: false, color: Color(red: 0.79, green: 0.47, blue: 0.25))
        case "lungfishgent": return .init(role: "Lungfishopolis Citizen", usesRazRig: false, color: Color(red: 0.49, green: 0.29, blue: 0.59))
        case "hellhound": return .init(role: "Theater Enemy", usesRazRig: false, color: Color(red: 0.27, green: 0.34, blue: 0.72))
        case "thistle": return .init(role: "Theater Actor", usesRazRig: false, color: Color(red: 0.66, green: 0.79, blue: 0.24))
        case "flower": return .init(role: "Theater Actor", usesRazRig: false, color: Color(red: 0.27, green: 0.78, blue: 0.87))
        case "puppy": return .init(role: "Theater Actor", usesRazRig: false, color: Color(red: 0.81, green: 0.61, blue: 0.29))
        case "harpy": return .init(role: "Theater Enemy", usesRazRig: false, color: Color(red: 0.54, green: 0.25, blue: 0.76))
        case "birdie": return .init(role: "Theater Actor", usesRazRig: false, color: Color(red: 0.38, green: 0.71, blue: 0.88))
        case "snails": return .init(role: "Waterloo Piece", usesRazRig: false, color: Color(red: 0.72, green: 0.63, blue: 0.45))
        case "carpenter": return .init(role: "Waterloo Piece", usesRazRig: false, color: Color(red: 0.81, green: 0.68, blue: 0.42))
        case "militia": return .init(role: "Waterloo Piece", usesRazRig: false, color: Color(red: 0.66, green: 0.39, blue: 0.18))
        case "soldier": return .init(role: "Waterloo Piece", usesRazRig: false, color: Color(red: 0.30, green: 0.47, blue: 0.77))
        case "cannon": return .init(role: "Waterloo Enemy", usesRazRig: false, color: Color(red: 0.42, green: 0.35, blue: 0.53))
        case "nightmare": return .init(role: "Mind Enemy", usesRazRig: false, color: Color(red: 0.42, green: 0.23, blue: 0.66))
        case "rat": return .init(role: "Asylum Pest", usesRazRig: false, color: Color(red: 0.60, green: 0.44, blue: 0.38))
        case "rabbit": return .init(role: "Meat Circus Pet", usesRazRig: false, color: Color(red: 0.95, green: 0.72, blue: 0.74))
        case "seagull": return .init(role: "Lake Oblongata Wildlife", usesRazRig: false, color: Color(red: 0.79, green: 0.83, blue: 0.86))
        case "crow": return .init(role: "Asylum Wildlife", usesRazRig: false, color: Color(red: 0.35, green: 0.37, blue: 0.55))
        default: return .init(role: "Playable Character", usesRazRig: false, color: .accentColor)
        }
    }
}

struct PasswordPromptTarget: Identifiable {
    let id = UUID()
    let title: String
    let subtitle: String
    let hostIP: String
    let gamePort: UInt16
    let level: String
    let relayHost: String
    let relayPort: UInt16
    let roomCode: String
    var hostFingerprint: String = ""
}

final class LauncherModel: ObservableObject {
    static let defaultPsyNetDirectory = "2.31.227.157:27779"

    @Published var selectedTab: SidebarTab = .join
    @Published var theme: String = UserDefaults.standard.string(forKey: "psycoop.theme") ?? "system" {
        didSet { UserDefaults.standard.set(theme, forKey: "psycoop.theme") }
    }

    @Published var lanIP: String = NetworkUtils.detectLanIP()
    @Published var localRelayRunning: Bool = false
    @Published var localRelayAddress: String = ""
    @Published var discoveredDirectory: String = LauncherModel.defaultPsyNetDirectory
    @Published var showHostAdvancedRelay: Bool = !(UserDefaults.standard.string(forKey: "psycoop.relayServer") ?? "").isEmpty {
        didSet {
            if oldValue != showHostAdvancedRelay {
                relayTestStatus = nil
                relayTestOnline = nil
            }
        }
    }
    @Published var showJoinAdvancedRelay: Bool = !(UserDefaults.standard.string(forKey: "psycoop.relayServer") ?? "").isEmpty {
        didSet {
            if oldValue != showJoinAdvancedRelay {
                relayTestStatus = nil
                relayTestOnline = nil
            }
        }
    }
    private var localRelayProcess: Process?
    @Published var appPath: String = UserDefaults.standard.string(forKey: "psycoop.appPath") ?? GameLauncher.defaultAppURL().path {
        didSet {
            UserDefaults.standard.set(appPath, forKey: "psycoop.appPath")
            refreshPortraits(force: false)
        }
    }
    @Published var characterPortraits: [String: URL] = [:]
    @Published var charPortraitSize: Double = 48
    @Published var isLaunching: Bool = false

    // Host tab
    @Published var hostName: String = UserDefaults.standard.string(forKey: "psycoop.hostName") ?? (PsyCoopCatalog.characters.randomElement()?.displayName ?? "Raz") {
        didSet { UserDefaults.standard.set(hostName, forKey: "psycoop.hostName") }
    }
    @Published var hostPort: String = UserDefaults.standard.string(forKey: "psycoop.hostPort") ?? "27777" {
        didSet { UserDefaults.standard.set(hostPort, forKey: "psycoop.hostPort") }
    }
    @Published var hostCharacter: String = UserDefaults.standard.string(forKey: "psycoop.hostChar") ?? "raz" {
        didSet { UserDefaults.standard.set(hostCharacter, forKey: "psycoop.hostChar") }
    }
    @Published var hostGamemode: String = UserDefaults.standard.string(forKey: "psycoop.gamemode") ?? "coop" {
        didSet {
            UserDefaults.standard.set(hostGamemode, forKey: "psycoop.gamemode")
            if hostGamemode == "freeroam" && oldValue != "freeroam" {
                enemiesAttack = false
            } else if oldValue == "freeroam" && hostGamemode != "freeroam" {
                enemiesAttack = true
            }
        }
    }
    @Published var skipIntro: Bool = (UserDefaults.standard.object(forKey: "psycoop.skipIntro") as? Bool) ?? true {
        didSet { UserDefaults.standard.set(skipIntro, forKey: "psycoop.skipIntro") }
    }
    @Published var keepCutscenes: Bool = (UserDefaults.standard.object(forKey: "psycoop.keepCutscenes") as? Bool) ?? false {
        didSet { UserDefaults.standard.set(keepCutscenes, forKey: "psycoop.keepCutscenes") }
    }
    @Published var unlockAllPowers: Bool = (UserDefaults.standard.object(forKey: "psycoop.unlockAllPowers") as? Bool) ?? false {
        didSet { UserDefaults.standard.set(unlockAllPowers, forKey: "psycoop.unlockAllPowers") }
    }
    @Published var unlockAllItems: Bool = (UserDefaults.standard.object(forKey: "psycoop.unlockAllItems") as? Bool) ?? false {
        didSet { UserDefaults.standard.set(unlockAllItems, forKey: "psycoop.unlockAllItems") }
    }
    @Published var playerCollision: Bool = (UserDefaults.standard.object(forKey: "psycoop.playerCollision") as? Bool) ?? false {
        didSet { UserDefaults.standard.set(playerCollision, forKey: "psycoop.playerCollision") }
    }
    @Published var friendlyFire: Bool = (UserDefaults.standard.object(forKey: "psycoop.friendlyFire") as? Bool) ?? false {
        didSet { UserDefaults.standard.set(friendlyFire, forKey: "psycoop.friendlyFire") }
    }
    @Published var enemyDamagePct: Int = {
        let v = UserDefaults.standard.integer(forKey: "psycoop.enemyDamagePct")
        return v >= 50 ? v : 100
    }() {
        didSet { UserDefaults.standard.set(enemyDamagePct, forKey: "psycoop.enemyDamagePct") }
    }
    @Published var enemyHealthPct: Int = {
        let v = UserDefaults.standard.integer(forKey: "psycoop.enemyHealthPct")
        return v >= 50 ? v : 100
    }() {
        didSet { UserDefaults.standard.set(enemyHealthPct, forKey: "psycoop.enemyHealthPct") }
    }
    @Published var enemySpeedPct: Int = {
        let v = UserDefaults.standard.integer(forKey: "psycoop.enemySpeedPct")
        return v >= 75 ? v : 100
    }() {
        didSet { UserDefaults.standard.set(enemySpeedPct, forKey: "psycoop.enemySpeedPct") }
    }
    @Published var gravityPct: Int = {
        let v = UserDefaults.standard.integer(forKey: "psycoop.gravityPct")
        return v >= 25 ? v : 100
    }() {
        didSet { UserDefaults.standard.set(gravityPct, forKey: "psycoop.gravityPct") }
    }
    @Published var playerSpeedPct: Int = {
        let v = UserDefaults.standard.integer(forKey: "psycoop.playerSpeedPct")
        return v >= 50 ? v : 100
    }() {
        didSet { UserDefaults.standard.set(playerSpeedPct, forKey: "psycoop.playerSpeedPct") }
    }
    @Published var coopRevive: Bool = (UserDefaults.standard.object(forKey: "psycoop.coopRevive") as? Bool) ?? true {
        didSet { UserDefaults.standard.set(coopRevive, forKey: "psycoop.coopRevive") }
    }
    @Published var sharedHealing: Bool = (UserDefaults.standard.object(forKey: "psycoop.sharedHealing") as? Bool) ?? true {
        didSet { UserDefaults.standard.set(sharedHealing, forKey: "psycoop.sharedHealing") }
    }
    @Published var showRadar: Bool = (UserDefaults.standard.object(forKey: "psycoop.showRadar") as? Bool) ?? true {
        didSet { UserDefaults.standard.set(showRadar, forKey: "psycoop.showRadar") }
    }
    @Published var compactHud: Bool = UserDefaults.standard.bool(forKey: "psycoop.compactHud") {
        didSet { UserDefaults.standard.set(compactHud, forKey: "psycoop.compactHud") }
    }
    @Published var showStoryIntro: Bool = (UserDefaults.standard.object(forKey: "psycoop.showStoryIntro") as? Bool) ?? false {
        didSet { UserDefaults.standard.set(showStoryIntro, forKey: "psycoop.showStoryIntro") }
    }
    @Published var freeRoamOverride: Bool = (UserDefaults.standard.object(forKey: "psycoop.freeRoamOverride") as? Bool) ?? false {
        didSet { UserDefaults.standard.set(freeRoamOverride, forKey: "psycoop.freeRoamOverride") }
    }
    @Published var coopSaveSlot: String = UserDefaults.standard.string(forKey: "psycoop.coopSaveSlot") ?? "" {
        didSet { UserDefaults.standard.set(coopSaveSlot, forKey: "psycoop.coopSaveSlot") }
    }
    @Published var coopSaveSlots: [CoopSaveSlotOption] = CoopSaveBrowser.listSlots()
    @Published var hideTimeSec: Int = {
        let v = UserDefaults.standard.integer(forKey: "psycoop.hideTimeSec")
        return v > 0 ? v : 20
    }() {
        didSet { UserDefaults.standard.set(hideTimeSec, forKey: "psycoop.hideTimeSec") }
    }
    @Published var roundTimeSec: Int = {
        let v = UserDefaults.standard.integer(forKey: "psycoop.roundTimeSec")
        return v > 0 ? v : 180
    }() {
        didSet { UserDefaults.standard.set(roundTimeSec, forKey: "psycoop.roundTimeSec") }
    }
    @Published var caughtJoinSeekers: Bool = (UserDefaults.standard.object(forKey: "psycoop.caughtJoinSeekers") as? Bool) ?? true {
        didSet { UserDefaults.standard.set(caughtJoinSeekers, forKey: "psycoop.caughtJoinSeekers") }
    }
    @Published var initialSeekers: Int = {
        let v = UserDefaults.standard.integer(forKey: "psycoop.initialSeekers")
        return (1...3).contains(v) ? v : 1
    }() {
        didSet { UserDefaults.standard.set(initialSeekers, forKey: "psycoop.initialSeekers") }
    }
    @Published var seekerStartMap: String = UserDefaults.standard.string(forKey: "psycoop.seekerStartMap") ?? "CAMA" {
        didSet { UserDefaults.standard.set(seekerStartMap, forKey: "psycoop.seekerStartMap") }
    }
    @Published var tagShieldSec: Int = {
        let v = UserDefaults.standard.integer(forKey: "psycoop.tagShieldSec")
        return v > 0 ? v : 3
    }() {
        didSet { UserDefaults.standard.set(tagShieldSec, forKey: "psycoop.tagShieldSec") }
    }
    @Published var scoreGoal: Int = {
        let v = UserDefaults.standard.integer(forKey: "psycoop.scoreGoal")
        return v > 0 ? v : 200
    }() {
        didSet { UserDefaults.standard.set(scoreGoal, forKey: "psycoop.scoreGoal") }
    }
    @Published var startLevel: String = UserDefaults.standard.string(forKey: "psycoop.startLevel") ?? "CAMA" {
        didSet { UserDefaults.standard.set(startLevel, forKey: "psycoop.startLevel") }
    }
    @Published var playerScalePct: Int = {
        let v = UserDefaults.standard.integer(forKey: "psycoop.playerScalePct")
        return (v >= 50 && v <= 175) ? v : 100
    }() {
        didSet { UserDefaults.standard.set(playerScalePct, forKey: "psycoop.playerScalePct") }
    }
    @Published var showAdvancedCoop: Bool = false
    @Published var oneHitKo: Bool = (UserDefaults.standard.object(forKey: "psycoop.oneHitKo") as? Bool) ?? false {
        didSet { UserDefaults.standard.set(oneHitKo, forKey: "psycoop.oneHitKo") }
    }
    @Published var enemiesAttack: Bool = (UserDefaults.standard.object(forKey: "psycoop.enemiesAttack") as? Bool) ?? true {
        didSet { UserDefaults.standard.set(enemiesAttack, forKey: "psycoop.enemiesAttack") }
    }
    @Published var attackPassiveAnimals: Bool = (UserDefaults.standard.object(forKey: "psycoop.attackPassiveAnimals") as? Bool) ?? true {
        didSet { UserDefaults.standard.set(attackPassiveAnimals, forKey: "psycoop.attackPassiveAnimals") }
    }
    @Published var peacefulAggressiveAnimals: Bool = (UserDefaults.standard.object(forKey: "psycoop.peacefulAggressiveAnimals") as? Bool) ?? false {
        didSet { UserDefaults.standard.set(peacefulAggressiveAnimals, forKey: "psycoop.peacefulAggressiveAnimals") }
    }

    // Join tab
    @Published var joinCode: String = ""
    var activeCharacterName: String {
        PsyCoopCatalog.characters.first(where: { $0.id == hostCharacter })?.displayName ?? "Razputin Aquato"
    }
    var activePlayerName: String {
        let t = hostName.trimmingCharacters(in: .whitespacesAndNewlines)
        return t.isEmpty ? "Raz" : t
    }
    func refreshCoopSaveSlots() {
        coopSaveSlots = CoopSaveBrowser.listSlots()
    }
    func resetSelectedCoopSaveSlot() {
        guard !coopSaveSlot.isEmpty else {
            showToast("Select Slot 1, 2, or 3 first to reset a save.")
            return
        }
        let alert = NSAlert()
        alert.messageText = "Reset \(coopSaveSlot)?"
        alert.informativeText = "This permanently deletes the saved Co-op Campaign progress in \(coopSaveSlot)."
        alert.alertStyle = .warning
        alert.addButton(withTitle: "Reset Save Slot")
        alert.addButton(withTitle: "Cancel")
        guard alert.runModal() == .alertFirstButtonReturn else { return }
        if CoopSaveBrowser.deleteSlot(coopSaveSlot) {
            refreshCoopSaveSlots()
            showToast("Reset \(coopSaveSlot) to a fresh Co-op adventure.")
        } else {
            showToast("\(coopSaveSlot) is already empty.")
        }
    }
    @Published var hostConnectionMode: HostConnectionMode = {
        if let saved = UserDefaults.standard.string(forKey: "psycoop.hostConnMode"),
           let parsed = HostConnectionMode(rawValue: saved) {
            return parsed
        }
        return .relay
    }() {
        didSet { UserDefaults.standard.set(hostConnectionMode.rawValue, forKey: "psycoop.hostConnMode") }
    }
    @Published var relayServer: String = {
        let raw = (UserDefaults.standard.string(forKey: "psycoop.relayServer") ?? "").trimmingCharacters(in: .whitespacesAndNewlines)
        if !raw.isEmpty && raw.allSatisfy(\.isNumber) { return "" }
        return raw
    }() {
        didSet {
            UserDefaults.standard.set(relayServer, forKey: "psycoop.relayServer")
            if oldValue != relayServer {
                relayTestStatus = nil
                relayTestOnline = nil
            }
        }
    }
    @Published var recentRelays: [String] = (UserDefaults.standard.stringArray(forKey: "psycoop.recentRelays") ?? []) {
        didSet { UserDefaults.standard.set(recentRelays, forKey: "psycoop.recentRelays") }
    }
    @Published var roomCode: String = {
        let saved = (UserDefaults.standard.string(forKey: "psycoop.roomCode") ?? "").trimmingCharacters(in: .whitespacesAndNewlines)
        return saved.isEmpty ? NetworkUtils.generateRoomCode() : saved
    }() {
        didSet { UserDefaults.standard.set(roomCode, forKey: "psycoop.roomCode") }
    }
    @Published var serverName: String = UserDefaults.standard.string(forKey: "psycoop.serverName") ?? "" {
        didSet { UserDefaults.standard.set(serverName, forKey: "psycoop.serverName") }
    }
    @Published var hostPassword: String = ""
    @Published var relayOnly = (UserDefaults.standard.object(forKey: "psycoop.relayOnly") as? Bool) ?? true {
        didSet { UserDefaults.standard.set(relayOnly, forKey: "psycoop.relayOnly") }
    }
    @Published var publicListing: Bool = (UserDefaults.standard.object(forKey: "psycoop.publicListing") as? Bool) ?? true {
        didSet { UserDefaults.standard.set(publicListing, forKey: "psycoop.publicListing") }
    }
    @Published var dedicatedHost: Bool = UserDefaults.standard.bool(forKey: "psycoop.dedicatedHost") {
        didSet { UserDefaults.standard.set(dedicatedHost, forKey: "psycoop.dedicatedHost") }
    }
    @Published var dedicatedServer: Bool = UserDefaults.standard.bool(forKey: "psycoop.dedicatedServer") {
        didSet { UserDefaults.standard.set(dedicatedServer, forKey: "psycoop.dedicatedServer") }
    }
    @Published var joinPassword: String = ""
    @Published var onlineSearch: String = ""
    @Published var characterSearch: String = ""
    @Published var passwordPromptTarget: PasswordPromptTarget? = nil
    @Published var passwordPromptText: String = ""
    @Published var onlineLobbies: [RelayLobby] = []
    @Published var queriedOnlineRelay: (host: String, port: UInt16)? = nil
    @Published var isQueryingOnline = false
    @Published var isTestingRelay = false
    @Published var relayTestStatus: String? = nil
    @Published var relayTestOnline: Bool? = nil
    @Published var onlineLastReachable: Bool? = nil
    private var relayPingSeq: Int = 0
    private var onlineQuerySeq: Int = 0
    @Published var lanLobbies: [LanLobby] = []

    @Published var toastMessage: String? = nil
    @Published var availableUpdate: ReleaseUpdate?
    @Published var isUpdating: Bool = false

    let currentTag: String = {
        let ver = (Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String) ?? "1.1.0"
        return "v\(ver)"
    }()

    var preferredColorScheme: ColorScheme? {
        switch theme {
        case "light": return .light
        case "dark": return .dark
        default: return nil
        }
    }

    private let scanner = LanLobbyScanner()
    let wordFilter = CommunityWordFilter()
    private var timer: Timer?
    private var toastWorkItem: DispatchWorkItem?

    init() {
        scanner.start()
        if UserDefaults.standard.string(forKey: "psycoop.hostName") == nil {
            UserDefaults.standard.set(hostName, forKey: "psycoop.hostName")
        }
        wordFilter.refreshInBackground()
        Task { @MainActor [weak self] in
            guard let self else { return }
            self.refreshOnlineLobbies(silent: true)
            var spec = (ProcessInfo.processInfo.environment["PSYCOOP_DIRECTORY"] ?? "").trimmingCharacters(in: .whitespacesAndNewlines)
            if spec.isEmpty {
                let url = URL(string: "https://raw.githubusercontent.com/coreydwillis/psycoopdx/main/deploy/psynet.txt")!
                var request = URLRequest(url: url)
                request.timeoutInterval = 5
                if let (data, response) = try? await URLSession.shared.data(for: request),
                   (response as? HTTPURLResponse)?.statusCode == 200, data.count <= 264,
                   let text = String(data: data, encoding: .ascii) {
                    spec = text.trimmingCharacters(in: .whitespacesAndNewlines)
                }
            }
            if !spec.isEmpty, NetworkUtils.parseHostPort(spec, defaultPort: 27779) != nil {
                let prev = self.discoveredDirectory
                self.discoveredDirectory = spec
                if UserDefaults.standard.string(forKey: "psycoop.hostConnMode") == nil {
                    self.hostConnectionMode = .relay
                }
                if spec.lowercased() != prev.lowercased() && !self.localRelayRunning {
                    self.refreshOnlineLobbies(silent: true)
                }
            }
        }
        timer = Timer.scheduledTimer(withTimeInterval: 1.0, repeats: true) { [weak self] _ in
            guard let self else { return }
            let polled = self.scanner.poll()
            if polled != self.lanLobbies {
                self.lanLobbies = polled
            }
        }
        checkForUpdates(silent: true)
        refreshPortraits(force: false)
    }

    func refreshPortraits(force: Bool = false) {
        let cached = CharacterPortraitExtractor.cachedPortraits()
        if !cached.isEmpty {
            characterPortraits = cached
        }
        let targetApp = URL(fileURLWithPath: appPath)
        DispatchQueue.global(qos: .utility).async { [weak self] in
            let extracted = CharacterPortraitExtractor.extractPortraits(gameAppURL: targetApp, force: force)
            guard !extracted.isEmpty else { return }
            DispatchQueue.main.async {
                self?.characterPortraits = extracted
            }
        }
    }

    deinit {
        timer?.invalidate()
        scanner.stop()
    }

    func showToast(_ message: String) {
        toastWorkItem?.cancel()
        withAnimation(.easeInOut(duration: 0.2)) {
            toastMessage = message
        }
        let item = DispatchWorkItem { [weak self] in
            withAnimation(.easeInOut(duration: 0.25)) {
                self?.toastMessage = nil
            }
        }
        toastWorkItem = item
        DispatchQueue.main.asyncAfter(deadline: .now() + 3.2, execute: item)
    }

    var currentInviteCode: String {
        let rawPort = UInt16(hostPort.trimmingCharacters(in: .whitespaces)) ?? 27777
        let port = rawPort > 0 ? rawPort : 27777
        return RoomCode.encode(ip: lanIP, port: port) ?? "\(lanIP):\(port)"
    }

    var isGameInstalled: Bool {
        let bin = URL(fileURLWithPath: appPath).appendingPathComponent("Contents/MacOS/Psychonauts").path
        return FileManager.default.isExecutableFile(atPath: bin)
    }


    func selectCharacter(_ id: String, displayName: String) {
        hostCharacter = id
        showToast("Selected \(displayName)")
    }

    func choosePsychonautsApp() {
        let panel = NSOpenPanel()
        panel.title = "Choose Psychonauts.app"
        panel.allowedContentTypes = [.applicationBundle]
        panel.allowsMultipleSelection = false
        panel.directoryURL = URL(fileURLWithPath: "/Applications")
        if panel.runModal() == .OK, let url = panel.url {
            appPath = url.path
            showToast(
                isGameInstalled
                    ? "Selected \(url.lastPathComponent)"
                    : "Selected app does not contain Contents/MacOS/Psychonauts."
            )
        }
    }

    func installFromGogPkg() {
        let panel = NSOpenPanel()
        panel.title = "Choose GOG Psychonauts macOS Installer (.pkg)"
        panel.allowedContentTypes = [UTType(filenameExtension: "pkg") ?? .data]
        panel.allowsMultipleSelection = false
        panel.directoryURL = FileManager.default.urls(for: .downloadsDirectory, in: .userDomainMask).first
        if panel.runModal() == .OK, let url = panel.url {
            NSWorkspace.shared.open(url)
            showToast("Opened \(url.lastPathComponent) in macOS Installer.")
        }
    }

    var isCustomRelayEnabled: Bool {
        !relayServer.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty
    }

    var activeDirectoryServer: String {
        if localRelayRunning, !localRelayAddress.isEmpty {
            return localRelayAddress
        }
        if isCustomRelayEnabled {
            let custom = relayServer.trimmingCharacters(in: .whitespacesAndNewlines)
            if !custom.isEmpty {
                return custom
            }
        }
        let disc = discoveredDirectory.trimmingCharacters(in: .whitespacesAndNewlines)
        return disc.isEmpty ? Self.defaultPsyNetDirectory : disc
    }

    var joinTargetInfo: NetworkUtils.JoinTargetInfo {
        NetworkUtils.classifyJoinTarget(joinCode, relaySpec: activeDirectoryServer)
    }

    var hostRelayValidationHint: (pill: String, tint: Color, detail: String) {
        if localRelayRunning, !localRelayAddress.isEmpty {
            return ("Local Relay", .green, "Using local PsyNet relay at \(localRelayAddress).")
        }
        if let status = relayTestStatus, let ok = relayTestOnline {
            return (ok ? "Online" : "Unreachable", ok ? .green : .red, status)
        }
        let custom = relayServer.trimmingCharacters(in: .whitespacesAndNewlines)
        if isCustomRelayEnabled && !custom.isEmpty {
            if let parsed = NetworkUtils.parseHostPort(custom, defaultPort: 27779) {
                return ("Custom Server", .accentColor, "Custom server \(parsed.host):\(parsed.port) (click Ping to verify).")
            }
            return ("Invalid Address", .red, NetworkUtils.explainRelayError(custom))
        }
        return ("Public Directory", .green, "Using Public Community Directory (\(activeDirectoryServer)).")
    }

    func generateRoomCode() {
        let code = NetworkUtils.generateRoomCode()
        roomCode = code
        showToast("Generated Room Code: \(code)")
    }

    func copyRelayCommand() {
        let cmd = "./psycoop_relay 27779"
        NSPasteboard.general.clearContents()
        NSPasteboard.general.setString(cmd, forType: .string)
        showToast("Copied '\(cmd)' to clipboard")
    }

    private func findLocalRelayBinary() -> String? {
        let fm = FileManager.default
        var candidates: [String] = []
        if let resURL = Bundle.main.resourceURL {
            candidates.append(resURL.appendingPathComponent("psycoop_relay").path)
        }
        if let execURL = Bundle.main.executableURL {
            candidates.append(execURL.deletingLastPathComponent().appendingPathComponent("psycoop_relay").path)
        }
        let bundleParent = Bundle.main.bundleURL.deletingLastPathComponent()
        candidates.append(bundleParent.appendingPathComponent("psycoop_relay").path)
        candidates.append("/usr/local/bin/psycoop_relay")
        for path in candidates where fm.isExecutableFile(atPath: path) {
            return path
        }
        return nil
    }

    func stopLocalRelay() {
        if let proc = localRelayProcess {
            if proc.isRunning {
                proc.terminate()
            }
            localRelayProcess = nil
        }
        localRelayRunning = false
        localRelayAddress = ""
        relayTestStatus = nil
        relayTestOnline = nil
    }

    func toggleLocalRelay() {
        if let proc = localRelayProcess, proc.isRunning {
            stopLocalRelay()
            refreshOnlineLobbies(silent: true)
            showToast("Stopped local PsyNet relay")
            return
        }
        guard let bin = findLocalRelayBinary() else {
            showToast("psycoop_relay binary not found in this app bundle.")
            return
        }
        let proc = Process()
        proc.executableURL = URL(fileURLWithPath: bin)
        proc.arguments = ["27779"]
        proc.standardOutput = FileHandle.nullDevice
        proc.standardError = FileHandle.nullDevice
        proc.terminationHandler = { [weak self] _ in
            Task { @MainActor in
                self?.localRelayRunning = false
                self?.localRelayAddress = ""
                self?.localRelayProcess = nil
            }
        }
        do {
            try proc.run()
            localRelayProcess = proc
            let ip = lanIP.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty ? "127.0.0.1" : lanIP
            let addr = "\(ip):27779"
            localRelayAddress = addr
            localRelayRunning = true
            showHostAdvancedRelay = true
            showJoinAdvancedRelay = true
            relayTestStatus = nil
            relayTestOnline = nil
            refreshOnlineLobbies(silent: true)
            showToast("Local PsyNet relay running on \(addr)")
        } catch {
            showToast("Could not start psycoop_relay: \(error.localizedDescription)")
        }
    }

    func copyInviteCode() {
        NSPasteboard.general.clearContents()
        if hostConnectionMode == .relay {
            let cleanCode = roomCode.trimmingCharacters(in: .whitespacesAndNewlines)
            let invite = NetworkUtils.formatOnlineInvite(roomCode: cleanCode, relaySpec: activeDirectoryServer)
            if let target = NetworkUtils.parseOnlineInvite(invite) {
                let link = "psycoop://\(target.host):\(target.port)/\(target.roomCode)"
                NSPasteboard.general.setString("Join my PsyCoopDX room. Paste this in Join Game: " + link, forType: .string)
            } else {
                NSPasteboard.general.setString(invite, forType: .string)
            }
            showToast("Invite copied. Share it in Discord or chat.")
        } else {
            NSPasteboard.general.setString(currentInviteCode, forType: .string)
            showToast("Copied \(currentInviteCode) to clipboard")
        }
    }

    func recordRecentRelay(_ spec: String) {
        let updated = NetworkUtils.recordRecentRelay(recentRelays, relaySpec: spec)
        if updated != recentRelays {
            recentRelays = updated
        }
    }

    func handleIncomingInvite(_ raw: String) {
        let cleaned = String(raw.unicodeScalars.filter { $0.value >= 0x20 && $0.value != 0x7F })
            .trimmingCharacters(in: .whitespacesAndNewlines)
        let trimmed = String(cleaned.prefix(160))
        guard !trimmed.isEmpty else { return }
        selectedTab = .join
        joinCode = trimmed
        if let bundled = NetworkUtils.parseOnlineInvite(trimmed) {
            // Joining uses the invite's own server, so the player's server setting stays as it is
            recordRecentRelay("\(bundled.host):\(bundled.port)")
        }
        showToast("Loaded invite: \(joinTargetInfo.summary)")
    }

    private var discordJoin: DiscordJoin.Listener?

    /// Lets a friend's Discord Join or Invite to Join button open their room here.
    func startDiscordJoin() {
        guard discordJoin == nil else { return }
        DiscordJoin.registerLaunchHandler()
        discordJoin = DiscordJoin.start { [weak self] invite in
            DispatchQueue.main.async {
                guard let self else { return }
                // Only a valid PsyNet invite gets here (checked with the normal invite parser)
                self.handleIncomingInvite(invite)
                NSApp.activate(ignoringOtherApps: true)
                self.showToast("Joining your friend's room from Discord…")
                self.joinByCode()
            }
        }
    }

    func handleCommandLineArgs() {
        let args = CommandLine.arguments
        for idx in 1..<args.count {
            let a = args[idx]
            if a == "--join", idx + 1 < args.count {
                handleIncomingInvite(args[idx + 1])
                return
            }
            if a.lowercased().hasPrefix("psycoop://") {
                handleIncomingInvite(a)
                return
            }
        }
    }

    func testRelayConnection() {
        let raw = activeDirectoryServer
        guard let parsed = NetworkUtils.parseHostPort(raw, defaultPort: 27779) else {
            let err = NetworkUtils.explainRelayError(raw)
            relayTestStatus = err
            relayTestOnline = false
            showToast(err)
            return
        }
        isTestingRelay = true
        relayPingSeq += 1
        let reqSeq = relayPingSeq
        relayTestStatus = "Testing \(parsed.host):\(parsed.port)…"
        relayTestOnline = nil
        Task.detached {
            let res = NetworkUtils.pingRelayServer(relayHost: parsed.host, relayPort: parsed.port)
            await MainActor.run {
                guard reqSeq == self.relayPingSeq else { return }
                self.isTestingRelay = false
                self.relayTestStatus = res.message
                self.relayTestOnline = res.reachable
                if res.reachable {
                    self.recordRecentRelay("\(parsed.host):\(parsed.port)")
                }
                self.showToast(res.reachable ? "Relay connected! \(res.message)" : res.message)
            }
        }
    }

    func pasteJoinCode() {
        if let str = NSPasteboard.general.string(forType: .string)?.trimmingCharacters(in: .whitespacesAndNewlines),
           !str.isEmpty {
            joinCode = str
        }
    }

    func checkForUpdates(silent: Bool = false) {
        if !silent { showToast("Checking GitHub Releases for updates…") }
        Task {
            do {
                let upd = try await Updates.check(currentTag: currentTag)
                await MainActor.run {
                    self.availableUpdate = upd
                    if let upd {
                        if !silent { self.showToast("Update available: \(upd.tag)") }
                    } else if !silent {
                        self.showToast("PsyCoopDX is up to date (\(currentTag)).")
                    }
                }
            } catch {
                if !silent {
                    await MainActor.run { self.showToast("Update check failed: \(error.localizedDescription)") }
                }
            }
        }
    }

    func installAvailableUpdate() {
        guard let upd = availableUpdate, !isUpdating else { return }
        isUpdating = true
        showToast("Downloading & installing \(upd.tag)…")
        Task {
            do {
                let installing = try await Updates.downloadAndInstallDMG(upd)
                if !installing {
                    await MainActor.run {
                        self.isUpdating = false
                        self.showToast("Opened release page in browser.")
                    }
                }
            } catch {
                await MainActor.run {
                    self.isUpdating = false
                    self.showToast("Update failed: \(error.localizedDescription)")
                }
            }
        }
    }

    func openLogsFolder() {
        let logsDir = FileManager.default.homeDirectoryForCurrentUser
            .appendingPathComponent("Library/Logs", isDirectory: true)
        try? FileManager.default.createDirectory(at: logsDir, withIntermediateDirectories: true)
        NSWorkspace.shared.open(logsDir)
    }

    func openNetworkLog() {
        let logURL = FileManager.default.homeDirectoryForCurrentUser
            .appendingPathComponent("Library/Logs/psycoopdx.log")
        if !FileManager.default.fileExists(atPath: logURL.path) {
            try? "[psycoopdx] Log initialized. Launch Psychonauts to see live network events.\n"
                .write(to: logURL, atomically: true, encoding: .utf8)
        }
        NSWorkspace.shared.open(logURL)
    }

    private func validatePublicText(_ label: String, _ value: String) -> Bool {
        let limit = label == "Server Name" ? 48 : 32
        guard CommunityWordFilter.validPublicName(value, limit: limit) else {
            showToast("\(label) must fit in \(limit) UTF-8 bytes and contain visible characters without |.")
            return false
        }
        if !value.isEmpty && wordFilter.containsBlocked(value) {
            showToast("\(label) contains blocked language. Please choose a different name.")
            return false
        }
        return true
    }

    var filteredOnlineLobbies: [RelayLobby] {
        let q = onlineSearch.trimmingCharacters(in: .whitespacesAndNewlines).lowercased()
        return onlineLobbies.filter { room in
            if wordFilter.containsBlocked(room.serverName) || wordFilter.containsBlocked(room.hostName) {
                return false
            }
            if q.isEmpty { return true }
            let hay = "\(room.serverName) \(room.hostName) \(room.roomCode) \(room.hostLevel) \(room.gamemode)".lowercased()
            return hay.contains(q)
        }
    }

    /// "menu" opens the game's brain menu instead, where the Host door uses these settings.
    func hostAndLaunch(mode: String = "host") {
        let playerName = hostName.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty ? "Raz" : hostName.trimmingCharacters(in: .whitespacesAndNewlines)
        let cleanServer = serverName.trimmingCharacters(in: .whitespacesAndNewlines)
        var trimmedRoom = roomCode.trimmingCharacters(in: .whitespacesAndNewlines)
        guard validatePublicText("Player Name", playerName),
              validatePublicText("Server Name", cleanServer),
              validatePublicText("Room Code", trimmedRoom) else {
            return
        }
        let rawPort = UInt16(hostPort.trimmingCharacters(in: .whitespaces)) ?? 27777
        let port = rawPort > 0 ? rawPort : 27777

        var rhost = ""
        var rport: UInt16 = 27779
        var finalRoom = ""
        var isPublic = false
        if hostConnectionMode == .relay {
            let rawRelay = activeDirectoryServer
            guard let parsedRelay = NetworkUtils.parseHostPort(rawRelay, defaultPort: 27779) else {
                let err = NetworkUtils.explainRelayError(rawRelay)
                relayTestStatus = err
                relayTestOnline = false
                showToast(err)
                return
            }
            rhost = parsedRelay.host
            rport = parsedRelay.port
            recordRecentRelay("\(rhost):\(rport)")
            if trimmedRoom.isEmpty {
                trimmedRoom = NetworkUtils.generateRoomCode()
                roomCode = trimmedRoom
            } else {
                let allowedRoom = CharacterSet(charactersIn: "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_")
                let filtered = String(trimmedRoom.unicodeScalars.filter { allowedRoom.contains($0) }.prefix(32))
                if filtered.count < 2 || filtered.allSatisfy(\.isNumber) {
                    showToast("Room Code must be 2-32 letters, numbers, '-' or '_' (not all digits).")
                    return
                }
                trimmedRoom = filtered
                roomCode = trimmedRoom
            }
            finalRoom = trimmedRoom
            isPublic = publicListing
        } else if mode == "menu" {
            // No room, so the Host door starts as a local game. The Join door still needs the server.
            if let parsedRelay = NetworkUtils.parseHostPort(activeDirectoryServer, defaultPort: 27779) {
                rhost = parsedRelay.host
                rport = parsedRelay.port
            }
            isPublic = publicListing
        }
        let isCoop = (hostGamemode == "coop")
        let isBossRush = (hostGamemode == "boss_rush")
        let cfg = CoopLaunchConfig(
            mode: mode,
            hostIP: "127.0.0.1",
            port: port,
            playerName: playerName,
            character: hostCharacter,
            gamemode: hostGamemode,
            skipIntro: isCoop ? skipIntro : true,
            keepCutscenes: isCoop ? keepCutscenes : false,
            startLevel: (isCoop && !freeRoamOverride) ? "CAMA" : (isBossRush ? "LLLL" : startLevel),
            relayHost: rhost,
            relayPort: rport,
            roomCode: finalRoom,
            serverName: cleanServer.isEmpty ? "\(playerName)'s Lobby" : cleanServer,
            lobbyPassword: hostPassword.trimmingCharacters(in: .whitespacesAndNewlines),
            publicListing: isPublic,
            unlockAllPowers: isCoop ? unlockAllPowers : true,
            unlockAllItems: isCoop ? unlockAllItems : true,
            hubWarpPortal: isCoop ? freeRoamOverride : true,
            showStoryIntro: isCoop ? showStoryIntro : false,
            freeRoamOverride: isCoop ? freeRoamOverride : true,
            coopSaveSlot: isCoop ? coopSaveSlot : "",
            hideTimeSec: hideTimeSec,
            roundTimeSec: roundTimeSec,
            caughtJoinSeekers: caughtJoinSeekers,
            initialSeekers: initialSeekers,
            seekerStartMap: seekerStartMap,
            tagShieldSec: tagShieldSec,
            scoreGoal: scoreGoal,
            playerCollision: playerCollision,
            friendlyFire: friendlyFire,
            enemyDamagePct: enemyDamagePct,
            enemyHealthPct: enemyHealthPct,
            enemySpeedPct: enemySpeedPct,
            gravityPct: gravityPct,
            playerSpeedPct: playerSpeedPct,
            playerScalePct: playerScalePct,
            oneHitKo: oneHitKo,
            enemiesAttack: enemiesAttack,
            attackPassiveAnimals: attackPassiveAnimals,
            peacefulAggressiveAnimals: peacefulAggressiveAnimals,
            coopRevive: (isCoop || isBossRush) ? coopRevive : false,
            sharedHealing: (isCoop || isBossRush) ? sharedHealing : false,
            showRadar: showRadar,
            compactHud: compactHud,
            dedicatedHost: dedicatedHost,
            dedicatedServer: dedicatedServer
        )
        launch(cfg)
    }

    func refreshOnlineLobbies(silent: Bool = false) {
        let raw = activeDirectoryServer
        guard let parsed = NetworkUtils.parseHostPort(raw, defaultPort: 27779) else {
            let err = NetworkUtils.explainRelayError(raw)
            relayTestStatus = err
            relayTestOnline = false
            if !silent {
                showToast(err)
            }
            return
        }
        isQueryingOnline = true
        onlineQuerySeq += 1
        let reqSeq = onlineQuerySeq
        relayTestStatus = "Querying \(parsed.host):\(parsed.port)..."
        relayTestOnline = nil
        Task.detached {
            let res = NetworkUtils.queryRelayLobbiesEx(relayHost: parsed.host, relayPort: parsed.port)
            await MainActor.run {
                guard reqSeq == self.onlineQuerySeq else { return }
                self.onlineLobbies = res.lobbies
                self.queriedOnlineRelay = (parsed.host, parsed.port)
                self.onlineLastReachable = res.reachable
                self.relayTestStatus = res.message
                self.relayTestOnline = res.reachable
                self.isQueryingOnline = false
                if res.reachable {
                    self.recordRecentRelay("\(parsed.host):\(parsed.port)")
                } else if !silent {
                    self.showToast(res.message)
                }
            }
        }
    }

    static let onlineRefreshSeconds: UInt64 = 5
    private var onlinePollTicks = 0
    private var onlinePollRunning = false
    private var onlinePollMisses = 0

    /// Keeps the open Online list current, without touching anything that hasn't changed.
    func pollOnlineLobbies() {
        onlinePollTicks += 1
        guard !onlinePollRunning, !isQueryingOnline, NSApp.occlusionState.contains(.visible),
              // Slower while another app is in front
              NSApp.isActive || onlinePollTicks % 3 == 0,
              // A different address may still be half typed. It's used once the player refreshes.
              let target = NetworkUtils.parseHostPort(activeDirectoryServer, defaultPort: 27779),
              let queried = queriedOnlineRelay, queried.host == target.host, queried.port == target.port
        else { return }
        onlinePollRunning = true
        let seq = onlineQuerySeq
        Task.detached {
            let res = NetworkUtils.queryRelayLobbiesEx(relayHost: target.host, relayPort: target.port)
            await MainActor.run {
                self.onlinePollRunning = false
                // The address may have changed while this was running
                guard seq == self.onlineQuerySeq,
                      let current = NetworkUtils.parseHostPort(self.activeDirectoryServer, defaultPort: 27779),
                      current.host == target.host, current.port == target.port
                else { return }
                if res.reachable {
                    self.onlinePollMisses = 0
                    if self.onlineLastReachable == true && res.lobbies == self.onlineLobbies { return }
                } else {
                    self.onlinePollMisses += 1
                    // One lost reply doesn't mean the server is down
                    if self.onlineLastReachable != true || self.onlinePollMisses < 3 { return }
                }
                self.onlineLobbies = res.lobbies
                self.onlineLastReachable = res.reachable
                self.relayTestStatus = res.message
                self.relayTestOnline = res.reachable
            }
        }
    }

    func joinByCode() {
        let trimmed = joinCode.trimmingCharacters(in: .whitespacesAndNewlines)
        let pw = joinPassword.trimmingCharacters(in: .whitespacesAndNewlines)
        if trimmed.isEmpty {
            showToast("Click Join on a lobby, or paste a Room Code, Invite Code, or IP:Port.")
            return
        }
        let info = NetworkUtils.classifyJoinTarget(trimmed, relaySpec: activeDirectoryServer)
        switch info.kind {
        case .inviteCode, .directIP:
            if info.ready {
                if pw.isEmpty,
                   let match = lanLobbies.first(where: { $0.hostIP == info.host && $0.gamePort == info.port && $0.hasPassword }) {
                    passwordPromptText = ""
                    passwordPromptTarget = PasswordPromptTarget(
                        title: match.serverName,
                        subtitle: "\(match.hostIP):\(match.gamePort)",
                        hostIP: match.hostIP,
                        gamePort: match.gamePort,
                        level: match.hostLevel,
                        relayHost: "",
                        relayPort: 27779,
                        roomCode: ""
                    )
                    return
                }
                join(ip: info.host, port: info.port, level: nil, password: pw)
                return
            }
        case .roomCode:
            if info.ready {
                recordRecentRelay("\(info.host):\(info.port)")
                if let directory = queriedOnlineRelay,
                   directory.host.caseInsensitiveCompare(info.host) == .orderedSame,
                   directory.port == info.port,
                   let match = onlineLobbies.first(where: {
                       $0.roomCode.caseInsensitiveCompare(info.roomCode) == .orderedSame && (!$0.joinable || ($0.hasPassword && pw.isEmpty))
                   }) {
                    guard match.joinable else {
                        showToast("This room uses a different version of PsyCoopDX. You and the host both need the latest one.")
                        return
                    }
                    passwordPromptText = ""
                    passwordPromptTarget = PasswordPromptTarget(
                        title: match.serverName,
                        subtitle: match.roomCode,
                        hostIP: info.host,
                        gamePort: info.port,
                        level: match.hostLevel,
                        relayHost: info.host,
                        relayPort: info.port,
                        roomCode: info.roomCode,
                        hostFingerprint: info.hostFingerprint
                    )
                    return
                }
                join(ip: info.host, port: info.port, level: nil, relayHost: info.host, relayPort: info.port, roomCode: info.roomCode, password: pw,
                     hostFingerprint: info.hostFingerprint)
                return
            }
            showToast("Room '\(info.roomCode)' needs a Custom PsyNet Server: \(NetworkUtils.explainRelayError(activeDirectoryServer))")
            return
        case .empty, .invalidInvite, .invalid:
            break
        }
        showToast(info.summary)
    }

    func join(ip: String, port: UInt16, level: String? = nil, relayHost: String = "", relayPort: UInt16 = 27779, roomCode: String = "", password: String = "",
              hostFingerprint: String = "") {
        let cleanJoinName = activePlayerName
        guard validatePublicText("Player Name", cleanJoinName) else { return }
        let targetLevel: String
        if let lvl = level, !lvl.isEmpty, lvl.uppercased() != "MENU", !lvl.uppercased().hasPrefix("ST") {
            targetLevel = lvl
        } else {
            // Leave empty so the joining Client waits for and loads directly into the Host's active level
            targetLevel = ""
        }
        var cfg = CoopLaunchConfig(
            mode: "client",
            hostIP: ip,
            port: port,
            playerName: cleanJoinName,
            character: hostCharacter,
            gamemode: "coop",
            skipIntro: true,
            keepCutscenes: false,
            startLevel: targetLevel,
            relayHost: relayHost,
            relayPort: relayPort,
            roomCode: roomCode,
            lobbyPassword: password,
            showRadar: showRadar,
            compactHud: compactHud
        )
        cfg.hostFingerprint = hostFingerprint
        launch(cfg)
    }

    /// Told when a launch has started the game (nil) or failed (why). Used by Starter.
    var launchFinished: ((String?) -> Void)?

    private func launch(_ input: CoopLaunchConfig) {
        var settings = input
        settings.relayOnly = relayOnly
        let cfg = settings
        guard !isLaunching else { return }
        isLaunching = true
        let targetURL = URL(fileURLWithPath: appPath)
        showToast("Preparing Psychonauts…")
        Task.detached { [weak self] in
            do {
                try GameLauncher.launch(appURL: targetURL, config: cfg)
                await MainActor.run {
                    self?.isLaunching = false
                    self?.launchFinished?(nil)
                    let msg: String
                    if cfg.mode == "menu" {
                        msg = "Psychonauts launched! Walk to a door in the main menu to host or join."
                    } else if cfg.mode == "host" {
                        if !cfg.relayHost.isEmpty && !cfg.roomCode.isEmpty {
                            msg = "Hosting online room \(cfg.roomCode) via \(cfg.relayHost):\(cfg.relayPort) - Psychonauts launched!"
                        } else {
                            msg = "Hosting on UDP \(cfg.port) - Psychonauts launched!"
                        }
                    } else {
                        if !cfg.relayHost.isEmpty && !cfg.roomCode.isEmpty {
                            msg = "Joining online room \(cfg.roomCode) via \(cfg.relayHost):\(cfg.relayPort) - Psychonauts launched!"
                        } else {
                            msg = "Joining \(cfg.hostIP):\(cfg.port) - Psychonauts launched!"
                        }
                    }
                    self?.showToast(msg)
                }
            } catch {
                await MainActor.run {
                    self?.isLaunching = false
                    self?.launchFinished?(error.localizedDescription)
                    self?.showToast(error.localizedDescription)
                }
            }
        }
    }
}

struct PillBadge: View {
    let text: String
    var tint: Color = .secondary

    var body: some View {
        Text(text)
            .font(.caption2.weight(.semibold))
            .padding(.horizontal, 8)
            .padding(.vertical, 3)
            .background(tint.opacity(0.18), in: Capsule())
            .foregroundColor(tint == .secondary ? .primary : tint)
    }
}

struct KbdBadge: View {
    let text: String

    var body: some View {
        Text(text)
            .font(.system(.caption, design: .monospaced).weight(.bold))
            .padding(.horizontal, 8)
            .padding(.vertical, 4)
            .background(Color.primary.opacity(0.08), in: RoundedRectangle(cornerRadius: 6))
            .overlay(RoundedRectangle(cornerRadius: 6).stroke(Color.primary.opacity(0.15), lineWidth: 1))
    }
}

struct ContentView: View {
    @StateObject private var model = LauncherModel()
    @State private var joinLocal = false
    @State private var hoveredCharId: String? = nil

    var body: some View {
        NavigationSplitView {
            List(SidebarTab.allCases, id: \.self, selection: $model.selectedTab) { tab in
                HStack {
                    Label(tab.rawValue, systemImage: tab.icon)
                    Spacer()
                    if tab == .join {
                        let totalLobbies = model.lanLobbies.count + model.filteredOnlineLobbies.count
                        if totalLobbies > 0 {
                            PillBadge(text: "\(totalLobbies)", tint: .accentColor)
                        }
                    } else if tab == .profile {
                        PillBadge(text: "\(PsyCoopCatalog.characters.count)")
                    }
                }
                .tag(tab)
            }
            .navigationTitle("PsyCoopDX")
            .navigationSplitViewColumnWidth(min: 205, ideal: 225, max: 260)
            .safeAreaInset(edge: .bottom) {
                VStack(spacing: 8) {
                    Divider()
                    HStack {
                        Button {
                            model.selectedTab = .profile
                        } label: {
                            PillBadge(
                                text: model.isGameInstalled ? "Game Ready" : "Not Found",
                                tint: model.isGameInstalled ? .green : .orange
                            )
                        }
                        .buttonStyle(.plain)
                        .help(model.isGameInstalled ? "Psychonauts.app ready: \(model.appPath) (click to change)" : "Click to select Psychonauts.app")
                        Spacer()
                        Text(model.lanIP)
                            .font(.system(.caption2, design: .monospaced))
                            .foregroundColor(.secondary)
                    }
                    Button {
                        model.hostAndLaunch(mode: "menu")
                    } label: {
                        Label("In-Game Menu", systemImage: "gamecontroller")
                            .frame(maxWidth: .infinity)
                    }
                    .controlSize(.regular)
                    .disabled(model.isLaunching)
                    .help("Start Psychonauts at its main menu, then host or join from there")
                    Button {
                        model.hostAndLaunch()
                    } label: {
                        Label(model.isLaunching ? "Launching…" : "Quick Host", systemImage: "play.fill")
                            .frame(maxWidth: .infinity)
                    }
                    .buttonStyle(.borderedProminent)
                    .controlSize(.regular)
                    .disabled(model.isLaunching)
                }
                .padding(.horizontal, 12)
                .padding(.bottom, 12)
                .padding(.top, 4)
            }
        } detail: {
            ZStack(alignment: .bottom) {
                VStack(spacing: 0) {
                    if let upd = model.availableUpdate {
                        HStack(spacing: 10) {
                            Image(systemName: "arrow.down.circle.fill").foregroundColor(.accentColor)
                            Text("Update available: \(upd.tag)").font(.callout.weight(.semibold))
                            Spacer()
                            Button(model.isUpdating ? "Updating…" : "Install Update") {
                                model.installAvailableUpdate()
                            }
                            .buttonStyle(.borderedProminent)
                            .controlSize(.small)
                            .disabled(model.isUpdating)
                        }
                        .padding(.horizontal, 16)
                        .padding(.vertical, 8)
                        .background(Color.accentColor.opacity(0.12))
                        Divider()
                    }

                    Group {
                        switch model.selectedTab {
                        case .join: joinView
                        case .host: hostView
                        case .profile: profileView
                        case .guide: guideView
                        }
                    }
                    .frame(maxWidth: .infinity, maxHeight: .infinity)
                }

                if let toast = model.toastMessage {
                    Text(toast)
                        .font(.callout.weight(.medium))
                        .padding(.horizontal, 16)
                        .padding(.vertical, 9)
                        .background(.ultraThinMaterial, in: Capsule())
                        .overlay(Capsule().stroke(Color.primary.opacity(0.12), lineWidth: 1))
                        .shadow(color: .black.opacity(0.22), radius: 8, y: 4)
                        .padding(.bottom, 16)
                        .transition(.move(edge: .bottom).combined(with: .opacity))
                        .allowsHitTesting(false)
                }
            }
            .navigationTitle(model.selectedTab.rawValue)
            .toolbar {
            ToolbarItem {
                Menu {
                    Button(SidebarTab.join.rawValue) { model.selectedTab = .join }
                        .keyboardShortcut("1", modifiers: .command)
                    Button(SidebarTab.host.rawValue) { model.selectedTab = .host }
                        .keyboardShortcut("2", modifiers: .command)
                    Button(SidebarTab.profile.rawValue) { model.selectedTab = .profile }
                        .keyboardShortcut("3", modifiers: .command)
                    Button(SidebarTab.guide.rawValue) { model.selectedTab = .guide }
                        .keyboardShortcut("4", modifiers: .command)
                } label: {
                    Label("Go to Section", systemImage: "sidebar.left")
                }
                .help("Go to Section")
            }
                ToolbarItemGroup(placement: .primaryAction) {
                    Button { model.openLogsFolder() } label: {
                        Image(systemName: "folder")
                    }
                    .help("Open Logs Folder")

                    Button { model.checkForUpdates(silent: false) } label: {
                        Image(systemName: "arrow.triangle.2.circlepath")
                    }
                    .help("Check for Updates (\(model.currentTag))")

                    Menu {
                        Picker("Appearance", selection: $model.theme) {
                            Text("Follow System").tag("system")
                            Text("Dark").tag("dark")
                            Text("Light").tag("light")
                        }
                        Divider()
                        Button("Open Network Log") { model.openNetworkLog() }
                    } label: {
                        Image(systemName: "ellipsis.circle")
                    }
                    .help("Appearance & Options")
                }
            }
        }
        .frame(minWidth: 760, minHeight: 580)
        .preferredColorScheme(model.preferredColorScheme)
        .onAppear {
            model.handleCommandLineArgs()
            model.startDiscordJoin()
            if let error = UserDefaults.standard.string(forKey: "psycoop.startError") {
                UserDefaults.standard.removeObject(forKey: "psycoop.startError")
                model.showToast("Couldn't start Psychonauts: \(error)")
            }
            if model.localRelayRunning {
                model.showHostAdvancedRelay = true
                model.showJoinAdvancedRelay = true
            }
        }
        .onChange(of: model.localRelayRunning) { running in
            if running {
                model.showHostAdvancedRelay = true
                model.showJoinAdvancedRelay = true
            }
        }
        .onOpenURL { url in
            // Discord's own launch link carries no invite; that arrives on Discord's socket
            if DiscordJoin.isDiscordLaunchArg(url.absoluteString) { return }
            model.handleIncomingInvite(url.absoluteString)
        }
        .onReceive(NotificationCenter.default.publisher(for: NSApplication.didBecomeActiveNotification)) { _ in
            model.objectWillChange.send()
            if model.characterPortraits.isEmpty {
                model.refreshPortraits(force: false)
            }
        }
    }

    @ViewBuilder
    private func advancedRelayContent(onSubmit: @escaping () -> Void) -> some View {
        HStack {
            TextField("Custom PsyNet Server (host:port)", text: $model.relayServer)
                .onChange(of: model.relayServer) { _ in
                    model.relayTestStatus = nil
                    model.relayTestOnline = nil
                }
                .onSubmit {
                    onSubmit()
                }
            Button(model.isTestingRelay ? "Pinging..." : "Ping") {
                model.testRelayConnection()
            }
            .disabled(model.isTestingRelay)
            Button("Use Default") {
                model.relayServer = ""
                model.refreshOnlineLobbies(silent: true)
            }
            .disabled(!model.isCustomRelayEnabled)
            .help("Clear the custom server and go back to the default one")
        }
        if !model.recentRelays.isEmpty {
            HStack(spacing: 6) {
                Text("Recent:")
                    .font(.caption)
                    .foregroundColor(.secondary)
                ScrollView(.horizontal, showsIndicators: false) {
                    HStack(spacing: 6) {
                        ForEach(model.recentRelays, id: \.self) { spec in
                            Button(spec) {
                                model.relayServer = spec
                            }
                            .buttonStyle(.bordered)
                            .controlSize(.mini)
                        }
                    }
                }
            }
        }
        let relayStatus = model.hostRelayValidationHint
        HStack {
            VStack(alignment: .leading, spacing: 2) {
                Text("Server Status").font(.subheadline)
                Text(relayStatus.detail)
                    .font(.caption)
                    .foregroundColor(.secondary)
            }
            Spacer()
            PillBadge(text: relayStatus.pill, tint: relayStatus.tint)
        }
        HStack {
            VStack(alignment: .leading, spacing: 2) {
                Text("Local or Dedicated Relay Server").font(.subheadline)
                Text("Start a local relay on UDP 27779 (LAN/testing or forwarded port), or run Docker Compose on a VPS.")
                    .font(.caption)
                    .foregroundColor(.secondary)
            }
            Spacer()
            Button(model.localRelayRunning ? "Stop Local Relay" : "Start Local Relay") {
                model.toggleLocalRelay()
            }
            .buttonStyle(.borderedProminent)
            Button("Copy Command") {
                model.copyRelayCommand()
            }
        }
    }

    private var hostView: some View {
        ScrollView {
            VStack(spacing: 16) {
                HStack(spacing: 12) {
                    Text("Host a Lobby").font(.title2.bold())
                    Spacer()
                    Button {
                        model.hostAndLaunch()
                    } label: {
                        Label(model.isLaunching ? "Launching…" : "Host & Launch", systemImage: "play.fill")
                    }
                    .buttonStyle(.borderedProminent)
                    .controlSize(.large)
                    .disabled(model.isLaunching)
                }
                .padding(18)
                .background(Color.primary.opacity(0.04), in: RoundedRectangle(cornerRadius: 14))
                .overlay(RoundedRectangle(cornerRadius: 14).stroke(Color.primary.opacity(0.09), lineWidth: 1))

                // Compact Profile Summary Bar
                let hostVis = CharacterVisualInfo.info(for: model.hostCharacter)
                HStack(spacing: 10) {
                    CharacterAvatarView(
                        displayName: model.activeCharacterName,
                        portraitURL: model.characterPortraits[model.hostCharacter],
                        color: hostVis.color,
                        size: 28
                    )
                    Text("Playing as \(model.activePlayerName) · \(model.activeCharacterName)")
                        .font(.subheadline.weight(.semibold))
                    Spacer()
                    Button("Edit Profile") {
                        model.selectedTab = .profile
                    }
                    .buttonStyle(.bordered)
                    .controlSize(.small)
                }
                .padding(.horizontal, 14)
                .padding(.vertical, 10)
                .background(Color.primary.opacity(0.035), in: RoundedRectangle(cornerRadius: 10))
                .overlay(RoundedRectangle(cornerRadius: 10).stroke(Color.primary.opacity(0.08), lineWidth: 1))

                // Connection Mode Selector (2 clean choices)
                VStack(alignment: .leading, spacing: 8) {
                    Text("How Friends Join")
                        .font(.headline)
                    Picker("Connection Mode", selection: $model.hostConnectionMode) {
                        ForEach(HostConnectionMode.allCases, id: \.self) { cm in
                            Text(cm.title).tag(cm)
                        }
                    }
                    .pickerStyle(.segmented)
                    .labelsHidden()
                    Text(model.hostConnectionMode.hint)
                        .font(.caption)
                        .foregroundColor(.secondary)
                        .padding(10)
                        .frame(maxWidth: .infinity, alignment: .leading)
                        .background(Color.primary.opacity(0.035), in: RoundedRectangle(cornerRadius: 10))
                        .overlay(RoundedRectangle(cornerRadius: 10).stroke(Color.primary.opacity(0.08), lineWidth: 1))
                }

                // Dynamic Share Card
                HStack {
                    VStack(alignment: .leading, spacing: 3) {
                        if model.hostConnectionMode == .relay {
                            let activeRelay = model.activeDirectoryServer
                            let cleanCode = model.roomCode.trimmingCharacters(in: .whitespacesAndNewlines)
                            let bundledInvite = (model.isCustomRelayEnabled || model.localRelayRunning)
                                ? NetworkUtils.formatOnlineInvite(roomCode: cleanCode, relaySpec: activeRelay)
                                : cleanCode
                            Text((model.isCustomRelayEnabled || model.localRelayRunning) ? "1-STEP ONLINE INVITE" : "ONLINE ROOM CODE")
                                .font(.caption2.weight(.bold))
                                .foregroundColor(.secondary)
                            Text(bundledInvite)
                                .font(.system(.title3, design: .monospaced).bold())
                                .textSelection(.enabled)
                            if NetworkUtils.parseHostPort(activeRelay, defaultPort: 27779) != nil {
                                Text("Friends paste this under Join Game  |  \(model.publicListing ? "Public Browser" : "Private Invite")")
                                    .font(.caption)
                                    .foregroundColor(.secondary)
                            } else {
                                Text("Configure a valid Custom PsyNet Server under Advanced below before launching.")
                                    .font(.caption)
                                    .foregroundColor(.orange)
                            }
                        } else {
                            Text("LOCAL NETWORK (LAN) & DIRECT INVITE CODE")
                                .font(.caption2.weight(.bold))
                                .foregroundColor(.secondary)
                            Text(model.currentInviteCode)
                                .font(.system(.title3, design: .monospaced).bold())
                                .textSelection(.enabled)
                            Text("Auto-discovered on Wi-Fi (\(model.lanIP):\(model.hostPort)) or paste Invite Code over Tailscale / Direct UDP")
                                .font(.caption)
                                .foregroundColor(.secondary)
                        }
                    }
                    Spacer()
                    Button {
                        model.copyInviteCode()
                    } label: {
                        Label("Copy Invite", systemImage: "doc.on.doc")
                    }
                    .buttonStyle(.bordered)
                    .controlSize(.regular)
                }
                .padding(16)
                .background(Color.accentColor.opacity(0.10), in: RoundedRectangle(cornerRadius: 12))
                .overlay(RoundedRectangle(cornerRadius: 12).stroke(Color.accentColor.opacity(0.32), lineWidth: 1))

                Form {
                    Section("Game Mode & Lobby") {
                        Picker("Game Mode", selection: $model.hostGamemode) {
                            ForEach(PsyCoopCatalog.gamemodes) { m in
                                Text(m.displayName).tag(m.id)
                            }
                        }
                        if let activeMode = PsyCoopCatalog.gamemodes.first(where: { $0.id == model.hostGamemode }) {
                            VStack(alignment: .leading, spacing: 5) {
                                Text(activeMode.summary)
                                    .font(.caption)
                                    .foregroundColor(.secondary)
                                    .fixedSize(horizontal: false, vertical: true)
                                let rules = PsyCoopCatalog.modeRulesPreview(model.hostGamemode, round: model.roundTimeSec,
                                    score: model.scoreGoal, hiding: model.hideTimeSec, shield: model.tagShieldSec)
                                if !rules.isEmpty {
                                    Text(rules).font(.caption).foregroundColor(.secondary)
                                }
                            }
                            .padding(.vertical, 4)
                        }
                        if model.hostGamemode != "boss_rush" && (model.hostGamemode != "coop" || (model.showAdvancedCoop && model.freeRoamOverride)) {
                            Picker("Starting / Arena Map", selection: $model.startLevel) {
                                ForEach(PsyCoopCatalog.levelCategories) { cat in
                                    Section(cat.name) {
                                        ForEach(cat.levels) { lvl in
                                            Text(lvl.displayName).tag(lvl.id)
                                        }
                                    }
                                }
                            }
                        }
                        if model.hostConnectionMode != .relay {
                            SecureField("Lobby Password (Optional)", text: $model.hostPassword)
                            TextField("Local UDP Game Port", text: $model.hostPort)
                        }
                        Toggle("Always-On Host Mode (Dedicated Lobby)", isOn: $model.dedicatedHost)
                        Toggle("Dedicated Server (Host Doesn't Play)", isOn: $model.dedicatedServer)
                            .help("This Mac runs the world with no character, so everyone who joins plays. Type host commands in the game's chat.")
                    }

                    if model.hostConnectionMode == .relay {
                        Section("Online Lobby Settings") {
                            HStack {
                                TextField("Room Code", text: $model.roomCode)
                                Button("Random Code") {
                                    model.generateRoomCode()
                                }
                            }
                            Toggle("List Publicly in Online Browser", isOn: $model.publicListing)
                            TextField("Lobby Name (Optional)", text: $model.serverName)
                            SecureField("Lobby Password (Optional)", text: $model.hostPassword)
                            DisclosureGroup("Advanced: Custom Server & Local Relay", isExpanded: $model.showHostAdvancedRelay) {
                                advancedRelayContent(onSubmit: { model.testRelayConnection() })
                            }
                        }
                    }

                    if model.hostGamemode == "coop" {
                        Section("Co-op Campaign Settings") {
                            let selectedHasSave = model.coopSaveSlots.first(where: { $0.id == model.coopSaveSlot })?.hasSave ?? false
                            HStack {
                                Picker("Co-op Save Slot", selection: $model.coopSaveSlot) {
                                    ForEach(model.coopSaveSlots) { slot in
                                        Text(slot.label).tag(slot.id)
                                    }
                                }
                                Button("Reset") {
                                    model.resetSelectedCoopSaveSlot()
                                }
                                .disabled(!selectedHasSave)
                            }
                            if !selectedHasSave {
                                Toggle("Play Opening Story Cutscene", isOn: $model.showStoryIntro)
                            }
                            Toggle("Keep In-Game Story Cutscenes", isOn: $model.keepCutscenes)
                            Toggle("Advanced Co-op Settings", isOn: $model.showAdvancedCoop)
                            if model.showAdvancedCoop {
                                Toggle("Override Gated Progression (Unlock All 48 Areas & Hub Portal)", isOn: $model.freeRoamOverride)
                                Toggle("Unlock All 8 PSI Powers in Co-op", isOn: $model.unlockAllPowers)
                                Toggle("Unlock All Key Items & Collective Unconscious Doors", isOn: $model.unlockAllItems)
                                Toggle("Skip Title Menus on Launch", isOn: $model.skipIntro)
                            }
                        }
                    } else if model.hostGamemode == "freeroam" {
                        Section("Free-Roam Hangout (All 8 Powers, Key Items & 48 Maps Unlocked)") {
                            Text("Chill sandbox mode with everything unlocked automatically. Drop 3D Town Portals (/townportal), emote (B), or take screenshots (/photo).")
                                .font(.caption)
                                .foregroundColor(.secondary)
                        }
                    } else if model.hostGamemode == "boss_rush" {
                        Section("Boss Rush Gauntlet (All 8 Powers, Key Items & Revive ON)") {
                            Text("7 consecutive Psychonauts boss arenas (Linda, Brain Tank, Kochamara, Den Mother, Jasper Rolls, El Odio, The Butcher) with live speedrun clock. Host can press Option+0 to restart or /nextboss to advance.")
                                .font(.caption)
                                .foregroundColor(.secondary)
                        }
                    } else {
                        Section("Match Rules (All 8 Powers, Key Items & 48 Maps Unlocked)") {
                            if PsyCoopCatalog.timedModes.contains(model.hostGamemode) {
                                Picker("Round Length", selection: $model.roundTimeSec) {
                                    Text("1 minute (60s)").tag(60)
                                    Text("1.5 minutes (90s)").tag(90)
                                    Text("2 minutes (120s)").tag(120)
                                    Text("3 minutes (180s)").tag(180)
                                    Text("4 minutes (240s)").tag(240)
                                    Text("5 minutes (300s)").tag(300)
                                }
                            }
                            if model.hostGamemode == "hide_and_seek" {
                                Picker("Hiding Countdown", selection: $model.hideTimeSec) {
                                    Text("10 seconds").tag(10)
                                    Text("15 seconds").tag(15)
                                    Text("20 seconds (Default)").tag(20)
                                    Text("30 seconds").tag(30)
                                    Text("45 seconds").tag(45)
                                    Text("60 seconds").tag(60)
                                }
                                Toggle("Caught Players Become Seekers", isOn: $model.caughtJoinSeekers)
                                Picker("Seeker Start Map", selection: $model.seekerStartMap) {
                                    ForEach(PsyCoopCatalog.levelCategories) { cat in
                                        Section(cat.name) {
                                            ForEach(cat.levels) { lvl in
                                                Text(lvl.displayName).tag(lvl.id)
                                            }
                                        }
                                    }
                                }
                            }
                            if model.hostGamemode == "hide_and_seek" || model.hostGamemode == "infection" || model.hostGamemode == "freeze_tag" {
                                Picker("Starting Seekers / Alphas", selection: $model.initialSeekers) {
                                    Text("1 Starting Seeker / Alpha").tag(1)
                                    Text("2 Starting Seekers / Alphas").tag(2)
                                    Text("3 Starting Seekers / Alphas").tag(3)
                                }
                            }
                            if model.hostGamemode == "tag" {
                                Picker("Tag-Back Shield", selection: $model.tagShieldSec) {
                                    Text("1 second").tag(1)
                                    Text("3 seconds (Default)").tag(3)
                                    Text("5 seconds").tag(5)
                                    Text("8 seconds").tag(8)
                                }
                            }
                            if PsyCoopCatalog.sharedScoreModes.contains(model.hostGamemode) {
                                Picker("Target Score", selection: $model.scoreGoal) {
                                    Text("100 points").tag(100)
                                    Text("150 points").tag(150)
                                    Text("200 points (Default)").tag(200)
                                    Text("300 points").tag(300)
                                }
                            }
                        }
                    }

                    if model.hostGamemode != "coop" || model.showAdvancedCoop {
                        Section("Player Interaction") {
                            Toggle("Player-to-Player Collision (Solid Blocking)", isOn: $model.playerCollision)
                            Toggle("Friendly Fire (PvP Damage & Knockback)", isOn: $model.friendlyFire)
                            if model.hostGamemode == "coop" || model.hostGamemode == "boss_rush" {
                                Toggle("Co-op Psychic Revive (Rescue Downed Teammates)", isOn: $model.coopRevive)
                                Toggle("Shared Co-op Healing (Health Orbs Heal Team)", isOn: $model.sharedHealing)
                            }
                        }

                        Section("Difficulty & Challenge") {
                            Picker("Enemy Damage", selection: $model.enemyDamagePct) {
                                Text("0.5x (Easy - 50%)").tag(50)
                                Text("1.0x (Normal - 100%)").tag(100)
                                Text("1.5x (Hard - 150%)").tag(150)
                                Text("2.0x (Nightmare - 200%)").tag(200)
                                Text("3.0x (Brutal - 300%)").tag(300)
                                Text("4.0x (One-Hit - 400%)").tag(400)
                            }
                            Picker("Enemy & Boss Health", selection: $model.enemyHealthPct) {
                                Text("0.5x (Easy - 50%)").tag(50)
                                Text("1.0x (Normal - 100%)").tag(100)
                                Text("1.5x (Hard - 150%)").tag(150)
                                Text("2.0x (Co-op 2P - 200%)").tag(200)
                                Text("3.0x (Co-op 4P - 300%)").tag(300)
                                Text("5.0x (Boss Raid - 500%)").tag(500)
                            }
                            Picker("Enemy & Boss Speed", selection: $model.enemySpeedPct) {
                                Text("0.75x (Slower - 75%)").tag(75)
                                Text("1.0x (Normal - 100%)").tag(100)
                                Text("1.25x (Fast - 125%)").tag(125)
                                Text("1.5x (Turbo - 150%)").tag(150)
                                Text("2.0x (Hyper - 200%)").tag(200)
                            }
                            Toggle("One-Hit KO Challenge (Hardcore)", isOn: $model.oneHitKo)
                            Toggle("Enemies Attack (Off = Peaceful Mode)", isOn: $model.enemiesAttack)
                            Toggle("Attack Passive Animals (Off = Squirrels/Birds/Bunnies Safe)", isOn: $model.attackPassiveAnimals)
                            Toggle("Peaceful Aggressive Animals (Bears/Cougars/Rats Safe & Friendly)", isOn: $model.peacefulAggressiveAnimals)
                        }

                        Section("Physics Modifiers") {
                            Picker("Server Gravity", selection: $model.gravityPct) {
                                Text("50% (Moon Gravity)").tag(50)
                                Text("75% (Low Gravity)").tag(75)
                                Text("100% (Normal Gravity)").tag(100)
                                Text("150% (Heavy Gravity)").tag(150)
                            }
                            Picker("Player Speed", selection: $model.playerSpeedPct) {
                                Text("75% (Slow)").tag(75)
                                Text("100% (Normal Speed)").tag(100)
                                Text("125% (Fast)").tag(125)
                                Text("150% (Turbo Speed)").tag(150)
                                Text("200% (Hyper Speed)").tag(200)
                            }
                            Picker("Character Scale", selection: $model.playerScalePct) {
                                Text("55% (Tiny Mode)").tag(55)
                                Text("75% (Small)").tag(75)
                                Text("100% (Normal Size)").tag(100)
                                Text("135% (Big)").tag(135)
                                Text("165% (Giant Mode)").tag(165)
                            }
                        }
                    }
                }
                .formStyle(.grouped)
                .scrollDisabled(true)
            }
            .padding(20)
            .frame(maxWidth: 760)
            .frame(maxWidth: .infinity)
        }
    }

    private var joinView: some View {
        ScrollView {
            VStack(spacing: 16) {
                // Compact Profile Summary Bar
                let joinVis = CharacterVisualInfo.info(for: model.hostCharacter)
                HStack(spacing: 10) {
                    CharacterAvatarView(
                        displayName: model.activeCharacterName,
                        portraitURL: model.characterPortraits[model.hostCharacter],
                        color: joinVis.color,
                        size: 28
                    )
                    Text("Joining as \(model.activePlayerName) · \(model.activeCharacterName)")
                        .font(.subheadline.weight(.semibold))
                    Spacer()
                    Button("Edit Profile") {
                        model.selectedTab = .profile
                    }
                    .buttonStyle(.bordered)
                    .controlSize(.small)
                }
                .padding(.horizontal, 14)
                .padding(.vertical, 10)
                .background(Color.primary.opacity(0.035), in: RoundedRectangle(cornerRadius: 10))
                .overlay(RoundedRectangle(cornerRadius: 10).stroke(Color.primary.opacity(0.08), lineWidth: 1))

                Picker("Join method", selection: $joinLocal) {
                    Text("Online").tag(false)
                    Text("Local").tag(true)
                }
                .pickerStyle(.segmented)
                .labelsHidden()
                .frame(width: 264)
                .frame(maxWidth: .infinity, alignment: .leading)
                .task(id: joinLocal) {
                    while !joinLocal {
                        do { try await Task.sleep(nanoseconds: LauncherModel.onlineRefreshSeconds * 1_000_000_000) } catch { return }
                        model.pollOnlineLobbies()
                    }
                }

                Form {
                    Section("Join with an invite") {
                        HStack {
                            TextField(joinLocal ? "Invite or IP address" : "Room code or invite", text: $model.joinCode)
                                .onSubmit {
                                    model.joinByCode()
                                }
                            Button("Paste") { model.pasteJoinCode() }
                            Button("Join & Launch") { model.joinByCode() }
                                .buttonStyle(.borderedProminent)
                                .disabled(model.isLaunching)
                        }
                        let target = model.joinTargetInfo
                        let hasBundledRelay = NetworkUtils.parseOnlineInvite(model.joinCode) != nil
                        if target.kind != .empty {
                        HStack {
                            VStack(alignment: .leading, spacing: 2) {
                                Text("Connection Target").font(.subheadline)
                                Text(target.summary)
                                    .font(.caption)
                                    .foregroundColor(.secondary)
                            }
                            Spacer()
                            switch target.kind {
                            case .inviteCode:
                                PillBadge(text: "Invite Code", tint: .green)
                            case .directIP:
                                PillBadge(text: "Direct IP", tint: .green)
                            case .roomCode:
                                PillBadge(text: target.ready ? (hasBundledRelay ? "Online Invite" : "Online Room") : "Needs Relay", tint: target.ready ? .green : .orange)
                            case .invalidInvite, .invalid:
                                PillBadge(text: "Invalid", tint: .red)
                            case .empty:
                                PillBadge(text: "Waiting")
                            }
                        }
                        }
                        DisclosureGroup("Lobby Password") {
                            SecureField("Password", text: $model.joinPassword)
                                .onSubmit { model.joinByCode() }
                        }
                    }

                    if !joinLocal {
                    Section("Public Online Lobbies") {
                        HStack {
                            TextField("Filter lobbies (name, host, world, mode)", text: $model.onlineSearch)
                            Button(model.isQueryingOnline ? "Scanning..." : "Refresh") {
                                model.refreshOnlineLobbies()
                            }
                            .buttonStyle(.borderedProminent)
                            .disabled(model.isQueryingOnline)
                        }
                        if model.filteredOnlineLobbies.isEmpty {
                            let trimmedSearch = model.onlineSearch.trimmingCharacters(in: .whitespacesAndNewlines)
                            if model.isQueryingOnline {
                                HStack(spacing: 10) {
                                    ProgressView().controlSize(.small)
                                    Text("Loading public online lobbies...")
                                        .font(.caption)
                                        .foregroundColor(.secondary)
                                }
                            } else if model.onlineLastReachable == true && !trimmedSearch.isEmpty {
                                Text("No public lobbies match '\(trimmedSearch)'. Clear the filter to see all active lobbies.")
                                    .font(.caption)
                                    .foregroundColor(.secondary)
                            } else if model.onlineLastReachable == true {
                                Text("Connected! No public lobbies are active right now. Host a public lobby or enter a room code.")
                                    .font(.caption)
                                    .foregroundColor(.secondary)
                            } else {
                                Text("Click Refresh to browse public online lobbies, or configure a custom server under Advanced below.")
                                    .font(.caption)
                                    .foregroundColor(.secondary)
                            }
                        } else {
                            ForEach(model.filteredOnlineLobbies) { room in
                                HStack(spacing: 10) {
                                    Circle().fill(Color.green).frame(width: 8, height: 8)
                                    VStack(alignment: .leading, spacing: 2) {
                                        HStack(spacing: 6) {
                                            if room.hasPassword {
                                                Image(systemName: "lock.fill")
                                                    .font(.caption)
                                                    .foregroundColor(.orange)
                                            }
                                            Text(room.serverName).font(.headline)
                                        }
                                        Text("Host: \(room.hostName) • Code: \(room.roomCode) • World: \(room.hostLevel)")
                                            .font(.caption)
                                            .foregroundColor(.secondary)
                                    }
                                    Spacer()
                                    if room.hasPassword {
                                        PillBadge(text: "Locked", tint: .orange)
                                    }
                                    let onlineModeName = PsyCoopCatalog.gamemodes.first(where: { $0.id == room.gamemode })?.displayName
                                        ?? room.gamemode.replacingOccurrences(of: "_", with: " ").capitalized
                                    PillBadge(text: onlineModeName.components(separatedBy: " (").first ?? onlineModeName, tint: .accentColor)
                                    PillBadge(text: "\(room.playerCount)/\(room.maxPlayers)")
                                    Button(room.joinable ? "Join" : "Other Version") {
                                        guard let target = model.queriedOnlineRelay ?? NetworkUtils.parseHostPort(model.activeDirectoryServer, defaultPort: 27779) else {
                                            model.showToast("Enter a valid Custom PsyNet Server (host:port) under Advanced before joining.")
                                            return
                                        }
                                        if room.hasPassword {
                                            model.passwordPromptText = ""
                                            model.passwordPromptTarget = PasswordPromptTarget(
                                                title: room.serverName,
                                                subtitle: room.roomCode,
                                                hostIP: room.hostIP,
                                                gamePort: room.gamePort,
                                                level: room.hostLevel,
                                                relayHost: target.host,
                                                relayPort: target.port,
                                                roomCode: room.roomCode
                                            )
                                        } else {
                                            model.join(ip: room.hostIP, port: room.gamePort, level: room.hostLevel,
                                                       relayHost: target.host, relayPort: target.port, roomCode: room.roomCode)
                                        }
                                    }
                                    .buttonStyle(.borderedProminent)
                                    .controlSize(.small)
                                    .disabled(!room.joinable)
                                    .help(room.joinable ? "" : "This room uses a different version of PsyCoopDX. You and the host both need the latest one.")
                                }
                                .opacity(room.joinable ? 1 : 0.5)
                            }
                        }
                    }

                    } else {
                    Section("Local Network Lobbies") {
                        if model.lanLobbies.isEmpty {
                            HStack(spacing: 10) {
                                ProgressView().controlSize(.small)
                                VStack(alignment: .leading, spacing: 2) {
                                    Text("Listening for LAN lobbies...")
                                    Text("Ask the host to click 'Host & Launch', browse Online Lobbies above, or enter a Room Code / Invite.")
                                        .font(.caption)
                                        .foregroundColor(.secondary)
                                }
                            }
                        } else {
                            ForEach(model.lanLobbies) { lobby in
                                HStack(spacing: 10) {
                                    Circle().fill(Color.green).frame(width: 8, height: 8)
                                    VStack(alignment: .leading, spacing: 2) {
                                        HStack(spacing: 6) {
                                            if lobby.hasPassword {
                                                Image(systemName: "lock.fill")
                                                    .font(.caption)
                                                    .foregroundColor(.orange)
                                            }
                                            Text(lobby.serverName).font(.headline)
                                        }
                                        Text("\(lobby.hostIP):\(String(lobby.gamePort)) • Host: \(lobby.hostName) • World: \(lobby.hostLevel)")
                                            .font(.caption)
                                            .foregroundColor(.secondary)
                                    }
                                    Spacer()
                                    if lobby.hasPassword {
                                        PillBadge(text: "Locked", tint: .orange)
                                    }
                                    let lanModeName = PsyCoopCatalog.gamemodes.first(where: { $0.id == lobby.gamemode })?.displayName
                                        ?? lobby.gamemode.replacingOccurrences(of: "_", with: " ").capitalized
                                    PillBadge(text: lanModeName.components(separatedBy: " (").first ?? lanModeName, tint: .accentColor)
                                    PillBadge(text: "\(lobby.playerCount)/\(lobby.maxPlayers)")
                                    Button("Join") {
                                        let existingPw = model.joinPassword.trimmingCharacters(in: .whitespacesAndNewlines)
                                        if lobby.hasPassword && existingPw.isEmpty {
                                            model.passwordPromptText = ""
                                            model.passwordPromptTarget = PasswordPromptTarget(
                                                title: lobby.serverName,
                                                subtitle: "\(lobby.hostIP):\(lobby.gamePort)",
                                                hostIP: lobby.hostIP,
                                                gamePort: lobby.gamePort,
                                                level: lobby.hostLevel,
                                                relayHost: "",
                                                relayPort: 27779,
                                                roomCode: ""
                                            )
                                        } else {
                                            model.join(
                                                ip: lobby.hostIP,
                                                port: lobby.gamePort,
                                                level: lobby.hostLevel,
                                                password: existingPw
                                            )
                                        }
                                    }
                                    .buttonStyle(.borderedProminent)
                                    .controlSize(.small)
                                }
                            }
                        }
                    }
                    }
                    if !joinLocal {
                    Section {
                        DisclosureGroup("Advanced: Custom Server & Local Relay", isExpanded: $model.showJoinAdvancedRelay) {
                            advancedRelayContent(onSubmit: { model.refreshOnlineLobbies() })
                        }
                    }
                    }
                }
                .formStyle(.grouped)
                .scrollDisabled(true)
            }
            .padding(20)
            .frame(maxWidth: 760)
            .frame(maxWidth: .infinity)
        }
        .sheet(item: $model.passwordPromptTarget) { req in
            let submitPassword = {
                let pw = model.passwordPromptText.trimmingCharacters(in: .whitespacesAndNewlines)
                guard !pw.isEmpty else { return }
                model.passwordPromptTarget = nil
                model.passwordPromptText = ""
                model.join(ip: req.hostIP, port: req.gamePort, level: req.level,
                           relayHost: req.relayHost, relayPort: req.relayPort,
                           roomCode: req.roomCode, password: pw, hostFingerprint: req.hostFingerprint)
            }
            VStack(alignment: .leading, spacing: 14) {
                HStack(spacing: 8) {
                    Image(systemName: "lock.fill").foregroundColor(.orange)
                    Text("Password Required").font(.headline)
                }
                Text("'\(req.title)' (\(req.subtitle)) is password protected. Enter the server password to join:")
                    .font(.caption)
                    .foregroundColor(.secondary)
                SecureField("Server Password", text: $model.passwordPromptText)
                    .textFieldStyle(.roundedBorder)
                    .onSubmit { submitPassword() }
                HStack {
                    Spacer()
                    Button("Cancel") {
                        model.passwordPromptTarget = nil
                        model.passwordPromptText = ""
                    }
                    .keyboardShortcut(.cancelAction)
                    Button("Join & Launch") {
                        submitPassword()
                    }
                    .buttonStyle(.borderedProminent)
                    .keyboardShortcut(.defaultAction)
                    .disabled(model.passwordPromptText.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty)
                }
            }
            .padding(20)
            .frame(width: 380)
        }
    }

    private var profileView: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 16) {
                Form {
                    Section("Player Identity & Installation") {
                        TextField("Display Name", text: $model.hostName)
                        Toggle("Keep my IP private from other players", isOn: $model.relayOnly)
                            .help("Skip direct connections to keep your network addresses private from other players.")
                        HStack {
                            Image(systemName: model.isGameInstalled ? "checkmark.circle.fill" : "exclamationmark.triangle.fill")
                                .foregroundColor(model.isGameInstalled ? .green : .orange)
                            VStack(alignment: .leading, spacing: 2) {
                                Text(model.isGameInstalled ? "Psychonauts.app Ready" : "Psychonauts.app Not Found")
                                    .font(.headline)
                                Text(model.appPath)
                                    .font(.caption)
                                    .foregroundColor(.secondary)
                                    .lineLimit(1)
                                    .truncationMode(.middle)
                            }
                            Spacer()
                            Button("Choose…") { model.choosePsychonautsApp() }
                            if !model.isGameInstalled {
                                Button("Install .pkg…") { model.installFromGogPkg() }
                            }
                        }
                    }
                    Section("In-Game HUD Preferences") {
                        VStack(alignment: .leading, spacing: 2) {
                            Toggle("Show Psychic Compass Radar (/radar)", isOn: $model.showRadar)
                            Text("Displays the rotating bottom-right compass showing teammates, pings, and mode objectives.")
                                .font(.caption)
                                .foregroundColor(.secondary)
                        }
                        VStack(alignment: .leading, spacing: 2) {
                            Toggle("Compact HUD Layout (/compacthud)", isOn: $model.compactHud)
                            Text("Hides the bottom hotkey strip and trims the top-left status pill for a cleaner view.")
                                .font(.caption)
                                .foregroundColor(.secondary)
                        }
                    }
                }
                .formStyle(.grouped)
                .scrollDisabled(true)

                let trimmedCharQ = model.characterSearch.trimmingCharacters(in: .whitespacesAndNewlines).lowercased()
                let shownChars = PsyCoopCatalog.characters.filter { c in
                    guard !trimmedCharQ.isEmpty else { return true }
                    let vis = CharacterVisualInfo.info(for: c.id)
                    return c.displayName.lowercased().contains(trimmedCharQ) ||
                           c.id.lowercased().contains(trimmedCharQ) ||
                           vis.role.lowercased().contains(trimmedCharQ)
                }

                HStack(spacing: 10) {
                    Text("Playable Characters (\(PsyCoopCatalog.characters.count))")
                        .font(.headline)
                    if !trimmedCharQ.isEmpty {
                        PillBadge(text: "\(shownChars.count) of \(PsyCoopCatalog.characters.count)")
                    }
                    Spacer()
                    Button {
                        let pool = PsyCoopCatalog.characters.filter { $0.id != model.hostCharacter }
                        if let pick = (pool.isEmpty ? PsyCoopCatalog.characters : pool).randomElement() {
                            model.characterSearch = ""
                            model.selectCharacter(pick.id, displayName: pick.displayName)
                        }
                    } label: {
                        Label("Surprise Me", systemImage: "shuffle")
                    }
                    .buttonStyle(.bordered)
                    .controlSize(.small)
                }

                HStack(spacing: 6) {
                    TextField("Search by name or role", text: $model.characterSearch)
                        .textFieldStyle(.roundedBorder)
                    if !model.characterSearch.isEmpty {
                        Button {
                            model.characterSearch = ""
                        } label: {
                            Image(systemName: "xmark.circle.fill")
                                .foregroundColor(.secondary)
                        }
                        .buttonStyle(.plain)
                        .help("Clear Search")
                    }
                }

                HStack(spacing: 10) {
                    Text("Portrait Size")
                        .font(.caption)
                        .foregroundColor(.secondary)
                    Slider(value: $model.charPortraitSize, in: 36...96, step: 4)
                    Text("\(Int(model.charPortraitSize)) px")
                        .font(.caption.monospacedDigit())
                        .foregroundColor(.secondary)
                        .frame(width: 44, alignment: .trailing)
                }

                if shownChars.isEmpty {
                    HStack(spacing: 12) {
                        Image(systemName: "magnifyingglass")
                            .foregroundColor(.secondary)
                        Text("No characters match '\(model.characterSearch.trimmingCharacters(in: .whitespacesAndNewlines))'.")
                            .font(.callout)
                            .foregroundColor(.secondary)
                        Spacer()
                        Button("Clear Search") {
                            model.characterSearch = ""
                        }
                        .buttonStyle(.bordered)
                        .controlSize(.small)
                    }
                    .padding(14)
                    .background(Color.primary.opacity(0.035), in: RoundedRectangle(cornerRadius: 12))
                    .overlay(RoundedRectangle(cornerRadius: 12).stroke(Color.primary.opacity(0.08), lineWidth: 1))
                } else {
                    let pSize = CGFloat(model.charPortraitSize)
                    let verticalCard = pSize >= 64
                    let minCardW: CGFloat = verticalCard ? max(144, pSize + 56) : max(175, pSize + 145)
                    LazyVGrid(columns: [GridItem(.adaptive(minimum: minCardW), spacing: 12)], spacing: 12) {
                        ForEach(shownChars) { c in
                            let vis = CharacterVisualInfo.info(for: c.id)
                            let selected = model.hostCharacter == c.id
                            let hovered = hoveredCharId == c.id
                            Button {
                                model.selectCharacter(c.id, displayName: c.displayName)
                            } label: {
                                Group {
                                    if verticalCard {
                                        VStack(spacing: 8) {
                                            ZStack(alignment: .topTrailing) {
                                                CharacterAvatarView(
                                                    displayName: c.displayName,
                                                    portraitURL: model.characterPortraits[c.id],
                                                    color: vis.color,
                                                    size: pSize
                                                )
                                                .frame(maxWidth: .infinity)
                                                if selected {
                                                    Image(systemName: "checkmark.circle.fill")
                                                        .foregroundColor(.accentColor)
                                                        .font(.title3)
                                                }
                                            }
                                            VStack(spacing: 2) {
                                                Text(c.displayName)
                                                    .font(.headline)
                                                    .lineLimit(1)
                                                Text(vis.role)
                                                    .font(.caption)
                                                    .foregroundColor(.secondary)
                                                    .lineLimit(1)
                                            }
                                        }
                                    } else {
                                        HStack(spacing: 12) {
                                            CharacterAvatarView(
                                                displayName: c.displayName,
                                                portraitURL: model.characterPortraits[c.id],
                                                color: vis.color,
                                                size: pSize
                                            )
                                            VStack(alignment: .leading, spacing: 3) {
                                                Text(c.displayName)
                                                    .font(.headline)
                                                    .lineLimit(1)
                                                Text(vis.role)
                                                    .font(.caption)
                                                    .foregroundColor(.secondary)
                                                    .lineLimit(1)
                                            }
                                            Spacer(minLength: 0)
                                            if selected {
                                                Image(systemName: "checkmark.circle.fill")
                                                    .foregroundColor(.accentColor)
                                                    .font(.title3)
                                            }
                                        }
                                    }
                                }
                                .padding(12)
                                .background(
                                    (selected ? Color.accentColor.opacity(0.14) : (hovered ? Color.primary.opacity(0.07) : Color.primary.opacity(0.035))),
                                    in: RoundedRectangle(cornerRadius: 12)
                                )
                                .overlay(
                                    RoundedRectangle(cornerRadius: 12)
                                        .stroke(selected ? Color.accentColor : (hovered ? Color.accentColor.opacity(0.45) : Color.primary.opacity(0.08)), lineWidth: selected ? 2 : 1)
                                )
                            }
                            .buttonStyle(.plain)
                            .help("\(c.displayName) - \(vis.role)")
                            .onHover { isInside in
                                hoveredCharId = isInside ? c.id : (hoveredCharId == c.id ? nil : hoveredCharId)
                            }
                        }
                    }
                }
            }
            .padding(20)
            .frame(maxWidth: 760)
            .frame(maxWidth: .infinity)
        }
    }

    private var guideView: some View {
        Form {
            Section("In-Game Multiplayer Hotkeys (macOS Option Shortcuts + Optional F2-F12)") {
                HStack {
                    VStack(alignment: .leading, spacing: 2) {
                        Text("Interactive Quick-Action Menu").font(.headline)
                        Text("Open the in-game menu with Up/Down + Enter navigation, live session info, and keybind badges.").font(.caption).foregroundColor(.secondary)
                    }
                    Spacer()
                    KbdBadge(text: "⌥2 / F2")
                }
                HStack {
                    VStack(alignment: .leading, spacing: 2) {
                        Text("In-Game Chat & Slash Console").font(.headline)
                        Text("Type chat or commands (/char, /warp, /mode, /invite, /help) with TAB cycling autocomplete.").font(.caption).foregroundColor(.secondary)
                    }
                    Spacer()
                    KbdBadge(text: "⌥3 / F3 / /")
                }
                HStack {
                    VStack(alignment: .leading, spacing: 2) {
                        Text("Emote Wheel").font(.headline)
                        Text("Point with the mouse and click, or use the arrow keys and Enter. Your character stays still until you pick.").font(.caption).foregroundColor(.secondary)
                    }
                    Spacer()
                    KbdBadge(text: "B")
                }
                HStack {
                    VStack(alignment: .leading, spacing: 2) {
                        Text("Quick-Chat, Emote & Co-op Psychic Rally").font(.headline)
                        Text("Send a callout and restore 2 health to nearby teammates in Co-op.").font(.caption).foregroundColor(.secondary)
                    }
                    Spacer()
                    KbdBadge(text: "⌥4 / F4")
                }
                HStack {
                    VStack(alignment: .leading, spacing: 2) {
                        Text("Drop Psychic Waypoint Ping").font(.headline)
                        Text("Place an 8-second 3D Thought Bubble beacon and pulsing radar marker for teammates.").font(.caption).foregroundColor(.secondary)
                    }
                    Spacer()
                    KbdBadge(text: "⌥5 / F5")
                }
                HStack {
                    VStack(alignment: .leading, spacing: 2) {
                        Text("Cycle Playable Character (2.5s Cooldown)").font(.headline)
                        Text("Switch characters during a game. Browse the roster with F2.").font(.caption).foregroundColor(.secondary)
                    }
                    Spacer()
                    KbdBadge(text: "⌥6 / F6")
                }
                HStack {
                    VStack(alignment: .leading, spacing: 2) {
                        Text("Teleport / Warp to Teammate").font(.headline)
                        Text("Cycle through connected teammates, warping to their level or beside them.").font(.caption).foregroundColor(.secondary)
                    }
                    Spacer()
                    KbdBadge(text: "⌥7 / F7")
                }
                HStack {
                    VStack(alignment: .leading, spacing: 2) {
                        Text("Summon All Players (Host)").font(.headline)
                        Text("Bring every connected teammate into your current level.").font(.caption).foregroundColor(.secondary)
                    }
                    Spacer()
                    KbdBadge(text: "⌥8 / F8")
                }
                HStack {
                    VStack(alignment: .leading, spacing: 2) {
                        Text("Centered Roster, Ping & Scores Modal").font(.headline)
                        Text("Hold TAB or press ⌥9 to open the centered live player list, RTT ping (ms), scores, and roles.").font(.caption).foregroundColor(.secondary)
                    }
                    Spacer()
                    KbdBadge(text: "TAB / ⌥9")
                }
                HStack {
                    VStack(alignment: .leading, spacing: 2) {
                        Text("Start / Restart Match Round (Host)").font(.headline)
                        Text("Start or restart the active competitive round (Hide & Seek, Tag, Hunt, KotH, Race, Infection, Boss Rush, Crown, Lava, Freeze Tag, Hot Potato, Bounty Hunt, Battle Royale).").font(.caption).foregroundColor(.secondary)
                    }
                    Spacer()
                    KbdBadge(text: "⌥0 / F10")
                }
                HStack {
                    VStack(alignment: .leading, spacing: 2) {
                        Text("Switch Gamemode Live (Host)").font(.headline)
                        Text("Cycle across all 15 gameplay modes live without restarting the game.").font(.caption).foregroundColor(.secondary)
                    }
                    Spacer()
                    KbdBadge(text: "⌥- / F11")
                }
                HStack {
                    VStack(alignment: .leading, spacing: 2) {
                        Text("Leave Multiplayer (2x Press)").font(.headline)
                        Text("Press ⌥⌫ (or F12) twice within 5s to cleanly disconnect and return to Main Menu.").font(.caption).foregroundColor(.secondary)
                    }
                    Spacer()
                    KbdBadge(text: "⌥⌫ / F12")
                }
            }

            Section("How to Play Together") {
                LabeledContent("1. Online (PsyNet)") {
                    Text("Pick 'Online (PsyNet)' in Host Game (default) to play over the internet with direct P2P and no port forwarding or VPN. Share your Room Code or list publicly in the Online Browser.")
                }
                LabeledContent("2. LAN / Direct IP") {
                    Text("Pick 'LAN / Direct IP' for same Wi-Fi/LAN auto-discovery under Join Game, or share your Invite Code over Tailscale or Direct UDP.")
                }
                LabeledContent("3. Always-On Host Mode") {
                    Text("Enable 'Always-On Host Mode (Dedicated Lobby)' in Host Game to keep your lobby running persistently in the background for friends to drop in and out.")
                }
                LabeledContent("4. Crossplay") {
                    Text("Players on Linux, macOS, and Windows can join the same lobby.")
                }
            }

            Section("In-Game Chat Commands") {
                LabeledContent("/char <name> | /char random") {
                    Text("All 100 playable characters (raz, lili, dogen, sasha, milla, ford, crispin, becky, jasper, phantom, denmother, kochamara, augustus, bulldog, knight, luchadores, camp kids, etc.) or Option+2 -> Browse All Characters")
                        .font(.caption.monospaced())
                }
                LabeledContent("/goto <world> | /worlds") {
                    Text("Travel independently (camp, milkman, velvetopia, milla, meat, etc.) or list all 48 worlds").font(.caption)
                }
                LabeledContent("/tp [player] | /unstuck") {
                    Text("Warp beside a teammate (with auto-arrival) or safely unstuck from geometry").font(.caption)
                }
                LabeledContent("/w <p> <msg> | /ready | /readycheck") {
                    Text("Private whisper, toggle Ready ([RDY]), or run a 20s Lobby Ready-Check with auto-start (Host)").font(.caption)
                }
                LabeledContent("/merits | /title <name|next|clear>") {
                    Text("View all 10 Psychic Merit Badges and equip an unlocked title on the TAB Roster").font(.caption)
                }
                LabeledContent("/mode <mode>") {
                    Text("coop | freeroam | hide_and_seek | tag | figment_hunt | koth | race | infection | boss_rush | keep_away | lava | freeze | hot_potato | bounty_hunt | battle_royale").font(.caption.monospaced())
                }
                LabeledContent("/chaos | /playlist | /nextmode | /vote | /firstto | /modeset | /lastround") {
                    Text("Roll Chaos Mutators, auto-rotate party modes, play to a number of wins or change mode settings (Host), vote on the next mode or world (/yes, /no), or see the last results").font(.caption)
                }
                LabeledContent("/duel <player> | /accept | /decline") {
                    Text("Challenge a same-level teammate to a 1v1 Psychic Duel (auto-PvP, +50 pts & 1W to winner)").font(.caption)
                }
                LabeledContent("/radar | /compacthud | /photo") {
                    Text("Toggle Psychic Compass Radar, Compact HUD layout, or Photo Mode for screenshots").font(.caption)
                }
                LabeledContent("/scale | /onehit | /countdown | /mvp") {
                    Text("Scale characters (50%-175%), toggle One-Hit KO, run a synced 3-2-1-GO! countdown, or show Session MVP").font(.caption)
                }
                LabeledContent("/gravity | /moon | /speed | /turbo") {
                    Text("Adjust server gravity (50% Moon Gravity) or player speed (150% Turbo Speed) live (Host)").font(.caption)
                }
                LabeledContent("/checkpoint (/cp) | /returncp | /cu") {
                    Text("Drop/return to a Team Checkpoint, or jump straight into the Collective Unconscious (10 Mental Doors)").font(.caption)
                }
                LabeledContent("/spectate [player|next|off]") {
                    Text("Ghost-cam spectate a teammate in your map, cycle targets, or return to your body").font(.caption)
                }
                LabeledContent("/bountystart .. /brstart [world]") {
                    Text("Start any competitive round (Bounty Hunt, Battle Royale Sky-Drop, Hot Potato, Freeze Tag, Lava, Crown, Boss Rush, Hide & Seek, etc.) with Top-3 Podium (Host)").font(.caption)
                }
                LabeledContent("/freeroam | /peaceful | /passiveanimals | /peacefulanimals") {
                    Text("Free-Roam Hangout, Peaceful Mode, protect passive wildlife, or make aggressive animals peaceful & unattackable").font(.caption)
                }
                LabeledContent("/townportal | /cu | /allitems") {
                    Text("Drop a shared Town Portal, jump to the Collective Unconscious (10 Doors), or unlock all Key Items").font(.caption)
                }
                LabeledContent("/stopround | /scores | /resetscores") {
                    Text("Cancel an active round back to Waiting, or show/reset session scores").font(.caption)
                }
                LabeledContent("/warp <world> | /bring <player>") {
                    Text("Warp everyone to a named world or summon one player beside Host").font(.caption)
                }
                LabeledContent("/allpowers | /cutscenes | /rules") {
                    Text("Toggle All 8 PSI Powers, Story Co-op cutscenes, or print active server rules").font(.caption)
                }
                LabeledContent("/lock | /kick | /ban | /unban") {
                    Text("Lock/unlock lobby access or moderate disruptive joiners (Host)").font(.caption)
                }
                LabeledContent("/mods | /reloadmods | /invite | /leave") {
                    Text("Manage Lua 5.4 community mods, view invite, or leave to Main Menu").font(.caption)
                }
            }
        }
        .formStyle(.grouped)
    }
}

private enum PortraitImageCache {
    static var cache: [URL: NSImage] = [:]
    static func image(for url: URL) -> NSImage? {
        if let hit = cache[url] { return hit }
        guard let img = NSImage(contentsOfFile: url.path) else { return nil }
        cache[url] = img
        return img
    }
}

struct CharacterAvatarView: View {
    let displayName: String
    let portraitURL: URL?
    let color: Color
    let size: CGFloat

    var body: some View {
        if let url = portraitURL, let nsImage = PortraitImageCache.image(for: url) {
            Image(nsImage: nsImage)
                .resizable()
                .scaledToFill()
                .frame(width: size, height: size)
                .clipShape(Circle())
                .overlay(Circle().stroke(Color.primary.opacity(0.15), lineWidth: 1))
        } else {
            ZStack {
                Circle().fill(color).frame(width: size, height: size)
                Text(String(displayName.prefix(1)).uppercased())
                    .font(size >= 36 ? .headline.bold() : .caption.bold())
                    .foregroundColor(Color(red: 0.06, green: 0.08, blue: 0.11))
            }
        }
    }
}

@main
enum PsyCoopDXMain {
    static func main() {
        // Without --launcher, start the game on its own multiplayer menu after any update the
        // player wants (Starter.swift). If the game can't start, the window opens to say why.
        if Starter.wanted(CommandLine.arguments) {
            if Starter.updateIfWanted() { exit(0) }
            if let error = Starter.startGame() {
                UserDefaults.standard.set(error, forKey: "psycoop.startError")
            } else {
                exit(0)
            }
        }
        PsyCoopDXApp.main()
    }
}

struct PsyCoopDXApp: App {
    var body: some Scene {
        WindowGroup {
            ContentView()
        }
        .handlesExternalEvents(matching: Set(["*"]))
        .defaultSize(width: 900, height: 640)
    }
}
