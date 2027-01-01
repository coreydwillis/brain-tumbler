import Foundation

@main
struct ReadModPacks {
    static func main() throws {
        let root = URL(fileURLWithPath: CommandLine.arguments[1], isDirectory: true)
        for pack in try ModPacks.installed(in: root) {
            print("\(pack.id):\(pack.enabled ? "1" : "0")")
        }
        try ModPacks.setEnabled("alpha", false, in: root)
        try ModPacks.setEnabled("beta", true, in: root)
        _ = try ModPacks.remove("beta", in: root)
    }
}
