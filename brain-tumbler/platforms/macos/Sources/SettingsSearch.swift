import Foundation

struct SettingSearchItem: Identifiable {
    let tab: String
    let title: String
    let keywords: String
    var id: String { "\(tab):\(title)" }

    init(_ tab: String, _ title: String, _ keywords: String) {
        self.tab = tab
        self.title = title
        self.keywords = keywords
    }
}

enum SettingsSearch {
    private static func words(_ text: String) -> [String] {
        text.lowercased().components(separatedBy: CharacterSet(charactersIn: "abcdefghijklmnopqrstuvwxyz0123456789").inverted)
            .filter { !$0.isEmpty }
    }

    static func find(_ query: String) -> [SettingSearchItem] {
        let tokens = words(query)
        guard !tokens.isEmpty else { return [] }
        let phrase = tokens.joined(separator: " ")
        return catalog.enumerated().compactMap { index, item -> (Int, Int, SettingSearchItem)? in
            let name = words(item.title).joined(separator: " ")
            let haystack = "\(name) \(item.tab) \(item.keywords)".lowercased()
            guard tokens.allSatisfy({ haystack.contains($0) }) else { return nil }
            let rank = name.hasPrefix(phrase) ? 0 : name.contains(phrase) ? 1 :
                tokens.allSatisfy({ name.contains($0) }) ? 2 : 3
            return (rank, index, item)
        }.sorted { $0.0 == $1.0 ? $0.1 < $1.1 : $0.0 < $1.0 }.prefix(12).map { $0.2 }
    }
}
