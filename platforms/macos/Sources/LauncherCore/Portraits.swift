// Clean-room runtime character portrait extractor for multiplayer on macOS.
// Reads official in-game character sayline head textures (textures/ui/sayline heads/*.dds)
// from the user's own locally installed Psychonauts.app WorkResource/PCLevelPackFiles/*.ppf
// archives and caches decoded PNGs in ~/Library/Caches/BrainTumblerMultiplayer/portraits/.
//
// No copyrighted game assets are shipped or stored in the multiplayer repository.

import Foundation
import CoreGraphics
import ImageIO
import UniformTypeIdentifiers

public enum CharacterPortraitExtractor {
    public static let markerFileName = ".portraits_v4"

    public static var defaultCacheDirectory: URL {
        let base = FileManager.default.urls(for: .cachesDirectory, in: .userDomainMask).first
            ?? FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent("Library/Caches", isDirectory: true)
        return base.appendingPathComponent("BrainTumblerMultiplayer/portraits", isDirectory: true)
    }

    // Mapping from multiplayer character id -> (preferred .ppf filenames, sayline .dds basename)
    public static let sources: [String: (ppfs: [String], dds: String)] = [
        "raz":          (["ASCO.ppf", "CAMA.ppf"], "raz.dds"),
        "lili":         (["ASLB.ppf", "CAMA.ppf"], "lili.dds"),
        "dogen":        (["common.ppf"], "dogen.dds"),
        "sasha":        (["ASLB.ppf", "CASA.ppf"], "sasha_sayline.dds"),
        "milla":        (["ASLB.ppf", "MIFL.ppf"], "milla.dds"),
        "ford":         (["CABH.ppf", "CAJA.ppf"], "fordjanitor_sayline.dds"),
        "oleander":     (["ASCO.ppf", "BBA1.ppf"], "coach.dds"),
        "boyd":         (["ASGR.ppf", "MMI1.ppf"], "boyd.dds"),
        "straitjacket": (["ASCO.ppf", "CAMA.ppf"], "raz.dds"),
        "bobby":        (["common.ppf"], "bobby.dds"),
        "censor":       (["BVRB.ppf", "SACU.ppf"], "censoricon.dds"),
        "sheegor":      (["ASLB.ppf", "ASUP.ppf"], "sheegor_sayline.dds"),
        "loboto":       (["common.ppf", "ASLB.ppf"], "lobato_sayline.dds"),
        "gman":         (["MMI1.ppf", "MMI2.ppf"], "gman.dds"),
        "gloria":       (["ASGR.ppf", "THMS.ppf"], "gloria.dds"),
        "fred":         (["ASCO.ppf", "WWMA.ppf"], "fred.dds"),
        "chloe":        (["common.ppf"], "chloe.dds"),
        "benny":        (["common.ppf"], "benny.dds"),
        "maloof":       (["common.ppf"], "maloof.dds"),
        "mikhail":      (["common.ppf"], "mikhail.dds"),
        "phoebe":       (["common.ppf"], "phoebe.dds"),
        "quentin":      (["common.ppf"], "quentin.dds"),
        "vernon":       (["common.ppf"], "vernon.dds"),
        "edgar":        (["ASCO.ppf", "BVES.ppf"], "edgar.dds"),
        "matador":      (["BVMA.ppf", "BVRB.ppf"], "matador.dds"),
        "cobra":        (["BVWC.ppf", "BVRB.ppf"], "cobra_sayline.dds"),
        "napoleon":     (["WWMA.ppf"], "napoleon_sayline.dds"),
        "bvraz":        (["BVES.ppf", "BVRB.ppf"], "bvraz.dds"),
        "ninjaford":    (["ASCO.ppf", "CAJA.ppf"], "fordninja_sayline.dds"),
        "chefford":     (["CALI.ppf", "CAMA.ppf"], "fordcook_sayline.dds"),
        "kidcoach":     (["MCBB.ppf", "MCTC.ppf"], "kidcoach.dds"),
        "butcher":      (["MCBB.ppf", "MCTC.ppf"], "butcher.dds"),
        "fredtshirt":   (["WWMA.ppf", "ASCO.ppf"], "fred_ww.dds"),
        "crystal":      (["common.ppf"], "crystal.dds"),
        "elton":        (["common.ppf"], "elton.dds"),
        "nils":         (["common.ppf"], "nils.dds"),
        "jt":           (["common.ppf"], "jt.dds"),
        "kitty":        (["common.ppf"], "kitty.dds"),
        "franke":       (["common.ppf"], "franke.dds"),
        "clem":         (["common.ppf"], "clem.dds"),
        "scoutford":    (["ASGR.ppf", "CABH.ppf"], "fordscout_sayline.dds"),
        "skipperford":  (["CABH.ppf"], "fordskipper_sayline.dds"),
        "tiger":        (["BVWT.ppf", "BVRB.ppf"], "tiger_sayline.dds"),
        "dragon":       (["BVWD.ppf", "BVRB.ppf"], "dragon_sayline.dds"),
        "eagle":        (["BVWE.ppf", "BVRB.ppf"], "eagle_sayline.dds"),
        "crispin":      (["ASCO.ppf", "ASUP.ppf"], "cryspen.dds"),
        "becky":        (["THMS.ppf"], "becky_sayline.dds"),
        "jasper":       (["THFB.ppf", "THMS.ppf"], "jasper_sayline.dds"),
        "phantom":      (["THCW.ppf", "THMS.ppf"], "phantom_sayline.dds"),
        "denmother":    (["MMDM.ppf", "MMI2.ppf"], "denmother.dds"),
        "squirt":       (["MMI1.ppf", "MMI2.ppf"], "rainbowsquirt_sayline.dds"),
        "kochamara":    (["LOCB.ppf", "LOMA.ppf"], "ultracoach.dds"),
        "knifethrower": (["MCTC.ppf", "MCBB.ppf"], "butchersilhouette.dds"),
        "augustus":     (["MCBB.ppf", "MCTC.ppf"], "evilrazdad.dds"),
        "demonbunny":   (["MIFL.ppf", "THFB.ppf"], "demonchildren.dds"),
        "burlycensor":  (["BVRB.ppf", "SACU.ppf"], "suicidecensoricon.dds"),
        "bulldog":      (["BVES.ppf", "BVRB.ppf"], "streetpainter_bulldog.dds"),
        "knight":       (["WWMA.ppf"], "knight_sayline.dds"),
        "milka":        (["common.ppf"], "milka.dds"),
        "chops":        (["common.ppf"], "chops.dds"),
        "elka": (["common.ppf"], "textures/icons/inventoryitems/co_brainpolaroidelka.dds"),
        "bear": (["CAGP.ppf"], "characters/bear.plb"),
        "cougar": (["CAGP.ppf"], "characters/cougar.plb"),
        "elodio": (["BVMA.ppf"], "textures/leveltextures/bv_blackvelvetopia/bv_healthbar_bull.dds"),
        "linda": (["LLLL.ppf"], "textures/leveltextures/ll_lungfishlair/ll_healthbar_lungfish.dds"),
        "megacensor": (["SACU.ppf"], "textures/leveltextures/sa_sashabrain/sa_healthbar_megacensor.dds"),
        "squirrel": (["CAGP.ppf"], "characters/squirrel.plb"),
        "salamander": (["CAGP.ppf"], "characters/salamander.plb"),
        "collie": (["BVES.ppf", "BVRB.ppf"], "streetpainter_collie.dds"),
        "dalmatian": (["BVES.ppf", "BVRB.ppf"], "streetpainter_dalmation.dds"),
        "stbernard": (["BVES.ppf", "BVRB.ppf"], "streetpainter_stbernard.dds"),
        "lampita": (["BVMA.ppf"], "characters/flamencodancer.plb"),
        "bigcensor": (["SACU.ppf"], "characters/censorlevel2.plb"),
        "bombcensor": (["SACU.ppf"], "characters/censorsuicide.plb"),
        "pokeylope": (["ASLB.ppf"], "pokelope_sayline.dds"),
        "milkman": (["MMI2.ppf"], "milkman.dds"),
        "pigtaildancer": (["MIFL.ppf", "MILL.ppf"], "dancera.dds"),
        "afrodancer": (["MIFL.ppf", "MILL.ppf"], "dancerb.dds"),
        "conedancer": (["MIFL.ppf", "MILL.ppf"], "dancerd.dds"),
        "tophatdancer": (["MIFL.ppf", "MILL.ppf"], "dancere.dds"),
        "zealot": (["LOCB.ppf", "LOMA.ppf"], "lfczealot.dds"),
        "lungfishofficer": (["LOMA.ppf"], "lfcpoliceman.dds"),
        "lungfishlady": (["LOMA.ppf"], "lfcwoman.dds"),
        "lungfishgent": (["LOMA.ppf"], "lfctophat.dds"),
        "hellhound": (["THFB.ppf", "THMS.ppf"], "hellhound.dds"),
        "thistle": (["THFB.ppf", "THMS.ppf"], "thistle.dds"),
        "flower": (["THMS.ppf"], "flower.dds"),
        "puppy": (["THMS.ppf"], "puppie.dds"),
        "harpy": (["THFB.ppf", "THMS.ppf"], "harpie.dds"),
        "birdie": (["THMS.ppf"], "birdie.dds"),
        "snails": (["WWMA.ppf"], "wwsnail_sayline.dds"),
        "carpenter": (["WWMA.ppf"], "carpenter_sayline.dds"),
        "militia": (["WWMA.ppf"], "peasant_sayline.dds"),
        "soldier": (["WWMA.ppf"], "soldier.dds"),
        "cannon": (["WWMA.ppf"], "characters/walkingcannon.plb"),
        "nightmare": (["MMI1.ppf", "MMI2.ppf"], "textures/leveltextures/mm_milkmanconspiracy/mm_healthbar_deamon.dds"),
        "rat": (["ASUP.ppf"], "characters/as_rat.plb"),
        "rabbit": (["MCTC.ppf"], "characters/meatcircus_bunny.plb"),
        "seagull": (["CABH.ppf"], "characters/seagull.plb"),
        "crow": (["ASLB.ppf"], "characters/crow.plb"),
    ]

    private static let atlasCrops: [String: (x: Int, y: Int, size: Int)] = [
        "textures/icons/inventoryitems/co_brainpolaroidelka.dds": (19, 6, 100),
        "textures/leveltextures/bv_blackvelvetopia/bv_healthbar_bull.dds": (61, 6, 114),
        "textures/leveltextures/ll_lungfishlair/ll_healthbar_lungfish.dds": (61, 6, 114),
        "textures/leveltextures/sa_sashabrain/sa_healthbar_megacensor.dds": (61, 6, 114),
        "textures/leveltextures/mm_milkmanconspiracy/mm_healthbar_deamon.dds": (61, 6, 114),
    ]

    struct ModelView {
        let yaw, pitch: Double
        let lookAt: (x: Double, y: Double, z: Double)
        let half: Double
        let textures: [String]
    }

    // These characters have no portrait in the game, and their textures are unwrapped skins, so their models are drawn instead.
    // One texture for each part of the model; "" skips a far-away copy.
    static let modelSize = 160
    static let modelViews: [String: ModelView] = [
        "characters/bear.plb": ModelView(yaw: 0.4, pitch: 0.1, lookAt: (8, 132, 200), half: 88,
                                         textures: ["bear/bear", "bear/bear", "bear/bear"]),
        "characters/cougar.plb": ModelView(yaw: 0.45, pitch: 0.05, lookAt: (4, 132, 135), half: 47,
                                           textures: Array(repeating: "cougar/cougar", count: 5)),
        "characters/squirrel.plb": ModelView(yaw: 0.5, pitch: 0.1, lookAt: (2, 21, 15), half: 25,
                                             textures: ["squirrel/furplate", "squirrel/squirrel", "", "", ""]),
        "characters/salamander.plb": ModelView(yaw: 1.3, pitch: 3.55, lookAt: (30, 14, -16), half: 27,
                                               textures: ["salamander/salamander"]),
        "characters/flamencodancer.plb": ModelView(yaw: 0.4, pitch: 0.05, lookAt: (3, 384, 0), half: 52,
            textures: ["flamenco dancer/flamencodancer_body", "flamenco dancer/flamencodancer_body", "flamenco dancer/flamencodancer_body", "flamenco dancer/flamencodancer_body", "flamenco dancer/flamencodancer_head", "flamenco dancer/flamencodancer_head",
                       "flamenco dancer/flamencodancer_head", "flamenco dancer/flamencodancer_head", "flamenco dancer/flamencodancer_head", "flamenco dancer/flamencodancer_head", "flamenco dancer/flamencodancer_head", "flamenco dancer/flamencodancer_head",
                       "flamenco dancer/flamencodancer_head", "flamenco dancer/flamencodancer_head", "flamenco dancer/flamencodancer_head", "flamenco dancer/flamencodancer_head", "flamenco dancer/flamencodancer_head", "flamenco dancer/flamencodancer_head",
                       "flamenco dancer/flamencodancer_head", "flamenco dancer/flamencodancer_head", "flamenco dancer/flamencodancer_head", "flamenco dancer/flamencodancer_head", "flamenco dancer/flamencodancer_head", "flamenco dancer/flamencodancer_head",
                       "flamenco dancer/flamencodancer_head", "flamenco dancer/flamencodancer_head", "flamenco dancer/flamencodancer_head", "flamenco dancer/flamencodancer_head", "", "",
                       "", "", "", "", "", "",
                       "", "", "", "", "", "",
                       "", "", ""]),
        "characters/censorlevel2.plb": ModelView(yaw: 0.35, pitch: 0.05, lookAt: (0, 232, 10), half: 82,
            textures: ["censor/level2censor_head", "censor/level2censor_head", "censor/level2censor_head", "censor/level2censor_head", "censor/level2censor_body", "censor/level2censor_body",
                       "censor/level2censor_body", "", "", "", "censor/level2censor_head", "censor/level2censor_head"]),
        "characters/censorsuicide.plb": ModelView(yaw: 0.35, pitch: 0.05, lookAt: (0, 60, 0), half: 48,
            textures: ["censorsuicide/censorsuicide_reg", "censorsuicide/censorsuicide_reg"]),
        "characters/walkingcannon.plb": ModelView(yaw: 0.35, pitch: 0.0, lookAt: (0, 262, -110), half: 150,
            textures: ["walkingcannon/walkingcannon", "walkingcannon/walkingcannon", "walkingcannon/mean_eyes", "walkingcannon/walkingcannon"]),
        "characters/as_rat.plb": ModelView(yaw: 0.6, pitch: 0.1, lookAt: (2, 24, 8), half: 34,
            textures: ["as_rat/rat", "as_rat/rat", "as_rat/rat"]),
        "characters/meatcircus_bunny.plb": ModelView(yaw: 0.4, pitch: 0.1, lookAt: (0, 46, 0), half: 56,
            textures: ["meat bunny/meatbunnycircusmodel_uv", "meat bunny/meatbunnycircusmodel_uv", "meat bunny/meatbunnycircusmodel_uv"]),
        "characters/seagull.plb": ModelView(yaw: 0.5, pitch: 0.05, lookAt: (2, 70, 12), half: 32,
            textures: ["seagull/seagull", "seagull/seagull"]),
        "characters/crow.plb": ModelView(yaw: 0.75, pitch: 0.0, lookAt: (0, 42, 20), half: 40,
            textures: ["crow/crow", "crow/crow", "", "", "", "",
                       "crow/crow"]),
    ]

    private static let modelCharacters = Set(sources.compactMap { id, source in
        modelViews[source.dds] == nil ? nil : id
    })

    private static let requiredCharacters = modelCharacters.union(sources.compactMap { id, source in
        atlasCrops[source.dds] == nil ? nil : id
    })


    public static func findPackfilesDirectory(gameAppURL: URL) -> URL? {
        let fm = FileManager.default
        let fastCandidates: [URL] = [
            gameAppURL.appendingPathComponent("Contents/Resources/WorkResource/PCLevelPackFiles", isDirectory: true),
            gameAppURL.appendingPathComponent("Contents/Resources/WorkResource/MacLevelPackFiles", isDirectory: true),
            gameAppURL.appendingPathComponent("Contents/Resources/WorkResource/LevelPackFiles", isDirectory: true),
            gameAppURL.appendingPathComponent("Contents/MacOS/WorkResource/PCLevelPackFiles", isDirectory: true),
            gameAppURL.appendingPathComponent("Contents/MacOS/WorkResource/MacLevelPackFiles", isDirectory: true),
            gameAppURL.appendingPathComponent("Contents/MacOS/WorkResource/LevelPackFiles", isDirectory: true),
            gameAppURL.appendingPathComponent("Contents/Resources/PCLevelPackFiles", isDirectory: true),
            gameAppURL.appendingPathComponent("Contents/Resources/MacLevelPackFiles", isDirectory: true),
            gameAppURL.appendingPathComponent("Contents/Resources/game/WorkResource/PCLevelPackFiles", isDirectory: true),
            gameAppURL.appendingPathComponent("WorkResource/PCLevelPackFiles", isDirectory: true),
            gameAppURL.appendingPathComponent("game/WorkResource/PCLevelPackFiles", isDirectory: true),
            gameAppURL.deletingLastPathComponent().appendingPathComponent("WorkResource/PCLevelPackFiles", isDirectory: true),
        ]
        for cand in fastCandidates {
            if directoryHasPackfiles(cand, fm: fm) {
                return cand
            }
        }
        // Bounded recursive scan inside Psychonauts.app (and APFS clone fallback) so any macOS
        // bundle layout (Steam, GOG, Humble, MacLevelPackFiles, Resources/Data, etc.) is found.
        var scanRoots: [URL] = [gameAppURL]
        if let support = fm.urls(for: .applicationSupportDirectory, in: .userDomainMask).first {
            let cloneApp = support.appendingPathComponent("BrainTumblerMultiplayer/Psychonauts.app", isDirectory: true)
            if fm.fileExists(atPath: cloneApp.path) && cloneApp.standardizedFileURL != gameAppURL.standardizedFileURL {
                scanRoots.append(cloneApp)
            }
        }
        for root in scanRoots {
            if let found = scanForPackfilesDirectory(under: root, maxDepth: 5, fm: fm) {
                return found
            }
        }
        return nil
    }

    private static func directoryHasPackfiles(_ dir: URL, fm: FileManager) -> Bool {
        var isDir: ObjCBool = false
        guard fm.fileExists(atPath: dir.path, isDirectory: &isDir), isDir.boolValue else {
            return false
        }
        guard let entries = try? fm.contentsOfDirectory(atPath: dir.path) else {
            return false
        }
        var ppfCount = 0
        for name in entries {
            let low = name.lowercased()
            if low == "common.ppf" || low == "cama.ppf" || low == "asco.ppf" {
                return true
            }
            if low.hasSuffix(".ppf") {
                ppfCount += 1
                if ppfCount >= 3 { return true }
            }
        }
        return false
    }

    private static func scanForPackfilesDirectory(under root: URL, maxDepth: Int, fm: FileManager) -> URL? {
        var queue: [(URL, Int)] = [(root, 0)]
        var idx = 0
        while idx < queue.count {
            let (dir, depth) = queue[idx]
            idx += 1
            if directoryHasPackfiles(dir, fm: fm) {
                return dir
            }
            if depth >= maxDepth { continue }
            guard let children = try? fm.contentsOfDirectory(
                at: dir,
                includingPropertiesForKeys: [.isDirectoryKey, .isSymbolicLinkKey],
                options: [.skipsHiddenFiles]
            ) else { continue }
            for child in children {
                let vals = try? child.resourceValues(forKeys: [.isDirectoryKey, .isSymbolicLinkKey])
                if vals?.isDirectory == true && vals?.isSymbolicLink != true {
                    queue.append((child, depth + 1))
                }
            }
        }
        return nil
    }

    private static func appendPortraitLog(_ line: String) {
        let fm = FileManager.default
        let logsDir = fm.homeDirectoryForCurrentUser.appendingPathComponent("Library/Logs", isDirectory: true)
        try? fm.createDirectory(at: logsDir, withIntermediateDirectories: true)
        let logURL = logsDir.appendingPathComponent("brain-tumbler-multiplayer.log")
        let entry = "\(ISO8601DateFormatter().string(from: Date())) [portraits] \(line)\n"
        if let data = entry.data(using: .utf8) {
            if fm.fileExists(atPath: logURL.path), let handle = try? FileHandle(forWritingTo: logURL) {
                _ = try? handle.seekToEnd()
                try? handle.write(contentsOf: data)
                try? handle.close()
            } else {
                try? data.write(to: logURL)
            }
        }
    }

    public static func portraitURL(for charId: String, cacheDir: URL? = nil) -> URL? {
        let dir = cacheDir ?? defaultCacheDirectory
        let url = dir.appendingPathComponent("\(charId).png")
        return FileManager.default.fileExists(atPath: url.path) ? url : nil
    }

    public static func cachedPortraits(cacheDir: URL? = nil) -> [String: URL] {
        let dir = cacheDir ?? defaultCacheDirectory
        let fm = FileManager.default
        var out: [String: URL] = [:]
        for cid in sources.keys {
            let url = dir.appendingPathComponent("\(cid).png")
            if fm.fileExists(atPath: url.path) {
                out[cid] = url
            }
        }
        return out
    }

    public static func extractPortraits(
        gameAppURL: URL,
        cacheDir: URL? = nil,
        force: Bool = false
    ) -> [String: URL] {
        let dir = cacheDir ?? defaultCacheDirectory
        let fm = FileManager.default
        var out: [String: URL] = force ? [:] : cachedPortraits(cacheDir: dir)

        let marker = dir.appendingPathComponent(markerFileName)
        if !force && fm.fileExists(atPath: marker.path) && requiredCharacters.isSubset(of: out.keys) {
            return out
        }

        guard let packDir = findPackfilesDirectory(gameAppURL: gameAppURL) else {
            appendPortraitLog("no packfiles directory found under \(gameAppURL.path)")
            return out
        }

        do {
            try fm.createDirectory(at: dir, withIntermediateDirectories: true)
        } catch {
            return out
        }

        var ppfMap: [String: URL] = [:]
        if let entries = try? fm.contentsOfDirectory(at: packDir, includingPropertiesForKeys: nil) {
            for entry in entries where entry.pathExtension.lowercased() == "ppf" {
                ppfMap[entry.lastPathComponent.lowercased()] = entry
            }
        }
        if ppfMap.isEmpty {
            return out
        }

        // Versions before this marker cached pieces of the animals' skins; draw those again
        if !fm.fileExists(atPath: marker.path) {
            for cid in modelCharacters {
                out[cid] = nil
                try? fm.removeItem(at: dir.appendingPathComponent("\(cid).png"))
            }
        }

        var ppfToBases: [String: Set<String>] = [:]
        var baseToCids: [String: [String]] = [:]
        for (cid, entry) in sources {
            let baseLow = entry.dds.lowercased()
            let target = dir.appendingPathComponent("\(cid).png")
            if !force && fm.fileExists(atPath: target.path) {
                out[cid] = target
                continue
            }
            baseToCids[baseLow, default: []].append(cid)
            for pref in entry.ppfs {
                let key = pref.lowercased()
                if ppfMap[key] != nil {
                    ppfToBases[key, default: []].insert(baseLow)
                    break
                }
            }
        }

        var extractedPngs: [String: Data] = [:]
        for (ppfKey, bases) in ppfToBases {
            let pending = bases.filter { extractedPngs[$0] == nil }
            if pending.isEmpty { continue }
            guard let ppfURL = ppfMap[ppfKey],
                  let ppfData = try? Data(contentsOf: ppfURL, options: [.mappedIfSafe]) else {
                continue
            }
            let found = extractHeadDDS(from: ppfData, wantedBasenames: Set(pending))
            for (k, v) in found {
                extractedPngs[k] = v
            }
        }

        // Fallback sweep across remaining .ppf archives if any sayline textures were not in preferred files
        let stillMissing = Set(baseToCids.keys).subtracting(extractedPngs.keys)
        if !stillMissing.isEmpty {
            for (ppfKey, ppfURL) in ppfMap where ppfToBases[ppfKey] == nil {
                let remaining = stillMissing.subtracting(extractedPngs.keys)
                if remaining.isEmpty { break }
                guard let ppfData = try? Data(contentsOf: ppfURL, options: [.mappedIfSafe]) else {
                    continue
                }
                let found = extractHeadDDS(from: ppfData, wantedBasenames: remaining)
                for (k, v) in found {
                    extractedPngs[k] = v
                }
            }
        }

        for (baseLow, pngData) in extractedPngs {
            guard let cids = baseToCids[baseLow] else { continue }
            for cid in cids {
                let target = dir.appendingPathComponent("\(cid).png")
                let tmp = dir.appendingPathComponent(".\(cid).\(ProcessInfo.processInfo.processIdentifier).tmp")
                do {
                    try pngData.write(to: tmp, options: .atomic)
                    if fm.fileExists(atPath: target.path) {
                        try fm.removeItem(at: target)
                    }
                    try fm.moveItem(at: tmp, to: target)
                    out[cid] = target
                } catch {
                    try? fm.removeItem(at: tmp)
                }
            }
        }

        if requiredCharacters.isSubset(of: out.keys) {
            try? "ok\n".data(using: .utf8)?.write(to: marker, options: .atomic)
        }
        appendPortraitLog("packDir=\(packDir.path) ppfs=\(ppfMap.count) extracted=\(out.count)")
        return out
    }

    // MARK: - TPAK & DDS Decoding

    public static func extractHeadDDS(from ppfData: Data, wantedBasenames: Set<String>) -> [String: Data] {
        var results: [String: Data] = [:]
        if wantedBasenames.isEmpty || ppfData.count < 64 {
            return results
        }

        let mpakMarker = Data("MPAK".utf8)
        let tpakEnd: Int
        if let mpakRange = ppfData.range(of: mpakMarker), mpakRange.lowerBound > 0 {
            tpakEnd = mpakRange.lowerBound
        } else {
            tpakEnd = ppfData.count
        }

        // Build ASCII-lowercased copy of the TPAK prefix for fast case-insensitive byte matching
        var lowBytes = [UInt8](repeating: 0, count: tpakEnd)
        ppfData.withUnsafeBytes { raw in
            guard let src = raw.bindMemory(to: UInt8.self).baseAddress else { return }
            for i in 0..<tpakEnd {
                let b = src[i]
                lowBytes[i] = (b >= 65 && b <= 90) ? (b + 32) : b
            }
        }

        for base in wantedBasenames {
            let baseLow = base.lowercased()
            if let view = modelViews[baseLow] {
                if let drawn = drawModel(ppfData, low: lowBytes, path: baseLow, view: view),
                   let png = encodePNG(width: modelSize, height: modelSize, rgba: drawn) {
                    results[baseLow] = png
                }
                continue
            }
            guard let texture = findTexture(ppfData, low: lowBytes, base: baseLow) else { continue }
            var (width, height, pixels) = texture
            if let crop = atlasCrops[baseLow] {
                guard crop.x + crop.size <= width, crop.y + crop.size <= height else { continue }
                let source = pixels
                let rowWidth = width
                pixels = (crop.y..<(crop.y + crop.size)).flatMap { row -> ArraySlice<UInt8> in
                    let start = (row * rowWidth + crop.x) * 4
                    return source[start..<(start + crop.size * 4)]
                }
                width = crop.size
                height = crop.size
            }
            if let png = encodePNG(width: width, height: height, rgba: pixels) {
                results[baseLow] = png
            }
        }
        return results
    }

    private static func findTexture(_ ppfData: Data, low: [UInt8], base: String) -> (Int, Int, [UInt8])? {
        let tpakEnd = low.count
        let texturesBackslash: [UInt8] = Array("textures\\".utf8)
        let texturesSlash: [UInt8] = Array("textures/".utf8)
        let exactPath = base.hasPrefix("textures/")
        let path = exactPath ? base : "heads/" + base
        for needle in [Array(path.replacingOccurrences(of: "/", with: "\\").utf8), Array(path.utf8)] {
            var scanPos = 0
            while scanPos < tpakEnd, let hit = findBytes(needle, in: low, start: scanPos, end: tpakEnd) {
                scanPos = hit + 1
                let searchStart = max(0, hit - 40)
                let s0 = exactPath ? hit : rfindBytes(texturesBackslash, in: low, start: searchStart, end: hit)
                    ?? rfindBytes(texturesSlash, in: low, start: searchStart, end: hit)
                guard let nameStart = s0, nameStart >= 2 else { continue }

                let slen = Int(readU16LE(ppfData, at: nameStart - 2))
                if slen < 14 || slen > 256 || nameStart + slen + 44 > tpakEnd {
                    continue
                }
                if hit + needle.count != nameStart + slen - 1 || ppfData[nameStart + slen - 1] != 0 {
                    continue
                }

                let hdrOff = nameStart + slen
                let fmt = readU32LE(ppfData, at: hdrOff + 4)
                let f1  = readU32LE(ppfData, at: hdrOff + 8)
                let w   = Int(readU32LE(ppfData, at: hdrOff + 16))
                let h   = Int(readU32LE(ppfData, at: hdrOff + 20))
                if f1 == 1 || w < 16 || h < 16 || w > 512 || h > 512 {
                    continue
                }

                let dataOff = hdrOff + 44
                let rgba: [UInt8]?
                if fmt == 9 || fmt == 10 || fmt == 11 {
                    let bsz = (fmt == 9) ? 8 : 16
                    let needed = max(1, (w + 3) / 4) * max(1, (h + 3) / 4) * bsz
                    if dataOff + needed > tpakEnd { continue }
                    rgba = decodeDXT(data: ppfData, offset: dataOff, width: w, height: h, fmt: fmt)
                } else {
                    rgba = decodeRaw(data: ppfData, offset: dataOff, width: w, height: h, fmt: fmt)
                }
                if let pixels = rgba { return (w, h, pixels) }
            }
        }
        return nil
    }

    // MARK: - Models

    private struct ModelPart {
        var points: [(x: Double, y: Double, z: Double)]
        var uvs: [(u: Double, v: Double)]
        var strip: [Int]
    }

    private static func findModel(_ ppfData: Data, start: Int, path: String) -> Data? {
        for name in [path.replacingOccurrences(of: "/", with: "\\") + "\0", path + "\0"] {
            var from = start
            while from < ppfData.count, let hit = ppfData.range(of: Data(name.utf8), in: from..<ppfData.count) {
                from = hit.lowerBound + 1
                let pos = hit.upperBound + 2
                guard pos + 8 <= ppfData.count, ppfData[(pos + 4)..<(pos + 8)] == Data("CYSP".utf8) else { continue }
                let size = Int(readU32LE(ppfData, at: pos))
                if pos + 4 + size <= ppfData.count {
                    return Data(ppfData[(pos + 4)..<(pos + 4 + size)])
                }
            }
        }
        return nil
    }

    /// Finds each part's points, texture coordinates and triangle strip. Layout: docs/game-files.md
    private static func modelParts(_ plb: Data) -> [ModelPart] {
        func float(_ at: Int) -> Double { Double(Float(bitPattern: readU32LE(plb, at: at))) }
        var parts: [ModelPart] = []
        var pos = 0
        let end = plb.count
        while pos + 40 < end {
            defer { pos += 1 }
            let count = Int(readU32LE(plb, at: pos))
            guard count >= 3, count <= 20000 else { continue }
            let uvHead = pos + 4 + 16 * count
            guard uvHead + 24 < end, readU32LE(plb, at: uvHead) == 0, readU32LE(plb, at: uvHead + 4) == 1 else { continue }
            let scale = float(uvHead + 8)
            guard scale > 0.01, scale < 1000 else { continue }
            let uvEnd = uvHead + 12 + 4 * count
            for strip in [uvEnd, uvEnd + 12 * count] {  // some parts store 12 more bytes per point here
                guard strip + 12 <= end, readU32LE(plb, at: strip) == 0 else { continue }
                let n = Int(readU32LE(plb, at: strip + 4))
                guard n >= 3, n < 200000, strip + 12 + 2 * n <= end else { continue }
                let indices = (0..<n).map { Int(readU16LE(plb, at: strip + 12 + 2 * $0)) }
                guard indices[0] == 0, indices.allSatisfy({ $0 < count }) else { continue }
                func coordinate(_ at: Int) -> Double {
                    Double(Int16(bitPattern: readU16LE(plb, at: at))) * scale / 32767
                }
                parts.append(ModelPart(
                    points: (0..<count).map { i in
                        let at = pos + 4 + 16 * i
                        return (float(at), float(at + 4), float(at + 8))
                    },
                    uvs: (0..<count).map { i in
                        let at = uvHead + 12 + 4 * i
                        return (coordinate(at), coordinate(at + 2))
                    },
                    strip: indices))
                pos = strip + 12 + 2 * n - 1
                break
            }
        }
        return parts
    }

    /// Draws a model with a z-buffer at twice the size, then scales it down.
    private static func drawModel(_ ppfData: Data, low: [UInt8], path: String, view: ModelView) -> [UInt8]? {
        guard let plb = findModel(ppfData, start: low.count, path: path) else { return nil }

        let res = modelSize * 2
        let middle = Double(res) / 2
        let cosY = cos(view.yaw), sinY = sin(view.yaw), cosP = cos(view.pitch), sinP = sin(view.pitch)
        func turn(_ p: (x: Double, y: Double, z: Double)) -> (x: Double, y: Double, z: Double) {
            let z = p.x * sinY + p.z * cosY
            return (p.x * cosY - p.z * sinY, p.y * cosP - z * sinP, p.y * sinP + z * cosP)
        }
        let target = turn(view.lookAt)
        let zoom = Double(res) / (2 * view.half)
        var depth = [Double](repeating: -1e9, count: res * res)
        var color = [UInt8](repeating: 0, count: res * res * 4)

        for (part, name) in zip(modelParts(plb), view.textures) where !name.isEmpty {
            guard let (tw, th, pixels) = findTexture(ppfData, low: low, base: "textures/characters/\(name).dds") else {
                return nil
            }
            let screen = part.points.map { point -> (x: Double, y: Double, z: Double) in
                let p = turn(point)
                return ((p.x - target.x) * zoom + middle, middle - (p.y - target.y) * zoom, p.z)
            }
            for t in 0..<(part.strip.count - 2) {
                let ia = part.strip[t], ib = part.strip[t + 1], ic = part.strip[t + 2]
                let a = screen[ia], b = screen[ib], c = screen[ic]
                let area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y)
                // Skip triangles that are empty or face away
                guard abs(area) >= 1e-6, (area > 0) != (t % 2 == 1) else { continue }
                let ua = part.uvs[ia], ub = part.uvs[ib], uc = part.uvs[ic]

                let last = Double(res - 1)
                let x0 = Int(min(last + 1, max(0, min(a.x, b.x, c.x)))), x1 = Int(max(-1, min(last, max(a.x, b.x, c.x) + 1)))
                let y0 = Int(min(last + 1, max(0, min(a.y, b.y, c.y)))), y1 = Int(max(-1, min(last, max(a.y, b.y, c.y) + 1)))
                guard x0 <= x1, y0 <= y1 else { continue }
                for y in y0...y1 {
                    let py = Double(y) + 0.5 - a.y
                    for x in x0...x1 {
                        let px = Double(x) + 0.5 - a.x
                        let w1 = (px * (c.y - a.y) - (c.x - a.x) * py) / area
                        let w2 = ((b.x - a.x) * py - px * (b.y - a.y)) / area
                        let w0 = 1 - w1 - w2
                        if w0 < -1e-6 || w1 < -1e-6 || w2 < -1e-6 { continue }
                        let z = w0 * a.z + w1 * b.z + w2 * c.z
                        let i = y * res + x
                        if z <= depth[i] { continue }
                        let u = w0 * ua.u + w1 * ub.u + w2 * uc.u
                        let v = w0 * ua.v + w1 * ub.v + w2 * uc.v
                        let tx = Int((u * Double(tw)).rounded(.down)) % tw
                        let ty = Int((v * Double(th)).rounded(.down)) % th
                        let s = ((ty < 0 ? ty + th : ty) * tw + (tx < 0 ? tx + tw : tx)) * 4
                        if pixels[s + 3] < 100 { continue }
                        depth[i] = z
                        color[i * 4] = pixels[s]
                        color[i * 4 + 1] = pixels[s + 1]
                        color[i * 4 + 2] = pixels[s + 2]
                        color[i * 4 + 3] = 255
                    }
                }
            }
        }

        var out = [UInt8](repeating: 0, count: modelSize * modelSize * 4)
        var drewSomething = false
        for y in 0..<modelSize {
            for x in 0..<modelSize {
                let i = (y * 2 * res + x * 2) * 4
                let cells = [i, i + 4, i + res * 4, i + res * 4 + 4].filter { color[$0 + 3] != 0 }
                if cells.isEmpty { continue }
                drewSomething = true
                let o = (y * modelSize + x) * 4
                for channel in 0..<3 {
                    var sum = 0
                    for cell in cells { sum += Int(color[cell + channel]) }
                    out[o + channel] = UInt8(sum / cells.count)
                }
                out[o + 3] = UInt8(cells.count * 255 / 4)
            }
        }
        return drewSomething ? out : nil
    }

    private static func rgb565ToRGB888(_ c: UInt16) -> (UInt8, UInt8, UInt8) {
        let r = UInt8((Int((c >> 11) & 0x1F) * 255) / 31)
        let g = UInt8((Int((c >> 5) & 0x3F) * 255) / 63)
        let b = UInt8((Int(c & 0x1F) * 255) / 31)
        return (r, g, b)
    }

    public static func decodeDXT(data: Data, offset: Int, width: Int, height: Int, fmt: UInt32) -> [UInt8]? {
        let bw = max(1, (width + 3) / 4)
        let bh = max(1, (height + 3) / 4)
        let bsz = (fmt == 9) ? 8 : 16
        if offset + bw * bh * bsz > data.count {
            return nil
        }

        var out = [UInt8](repeating: 0, count: width * height * 4)
        var pos = offset

        for by in 0..<bh {
            for bx in 0..<bw {
                var alphas = [UInt8](repeating: 255, count: 16)
                if fmt == 10 {
                    // DXT3: 64-bit explicit 4-bit alphas
                    let ab = readU64LE(data, at: pos)
                    pos += 8
                    for i in 0..<16 {
                        let a4 = UInt8((ab >> (UInt64(i) * 4)) & 0xF)
                        alphas[i] = (a4 << 4) | a4
                    }
                } else if fmt == 11 {
                    // DXT5: 2 endpoint bytes + 48-bit 3-bit indices
                    let a0 = Int(data[pos])
                    let a1 = Int(data[pos + 1])
                    var bits: UInt64 = 0
                    for k in 0..<6 {
                        bits |= UInt64(data[pos + 2 + k]) << UInt64(k * 8)
                    }
                    pos += 8
                    var lut = [UInt8](repeating: 0, count: 8)
                    lut[0] = UInt8(a0)
                    lut[1] = UInt8(a1)
                    if a0 > a1 {
                        lut[2] = UInt8((6 * a0 + 1 * a1) / 7)
                        lut[3] = UInt8((5 * a0 + 2 * a1) / 7)
                        lut[4] = UInt8((4 * a0 + 3 * a1) / 7)
                        lut[5] = UInt8((3 * a0 + 4 * a1) / 7)
                        lut[6] = UInt8((2 * a0 + 5 * a1) / 7)
                        lut[7] = UInt8((1 * a0 + 6 * a1) / 7)
                    } else {
                        lut[2] = UInt8((4 * a0 + 1 * a1) / 5)
                        lut[3] = UInt8((3 * a0 + 2 * a1) / 5)
                        lut[4] = UInt8((2 * a0 + 3 * a1) / 5)
                        lut[5] = UInt8((1 * a0 + 4 * a1) / 5)
                        lut[6] = 0
                        lut[7] = 255
                    }
                    for i in 0..<16 {
                        alphas[i] = lut[Int((bits >> UInt64(i * 3)) & 0x7)]
                    }
                }

                let c0 = readU16LE(data, at: pos)
                let c1 = readU16LE(data, at: pos + 2)
                let cidx = readU32LE(data, at: pos + 4)
                pos += 8

                let (r0, g0, b0) = rgb565ToRGB888(c0)
                let (r1, g1, b1) = rgb565ToRGB888(c1)
                let cols: [(UInt8, UInt8, UInt8, UInt8)]
                if fmt != 9 || c0 > c1 {
                    cols = [
                        (r0, g0, b0, 255),
                        (r1, g1, b1, 255),
                        (UInt8((2 * Int(r0) + Int(r1)) / 3), UInt8((2 * Int(g0) + Int(g1)) / 3), UInt8((2 * Int(b0) + Int(b1)) / 3), 255),
                        (UInt8((Int(r0) + 2 * Int(r1)) / 3), UInt8((Int(g0) + 2 * Int(g1)) / 3), UInt8((Int(b0) + 2 * Int(b1)) / 3), 255),
                    ]
                } else {
                    cols = [
                        (r0, g0, b0, 255),
                        (r1, g1, b1, 255),
                        (UInt8((Int(r0) + Int(r1)) / 2), UInt8((Int(g0) + Int(g1)) / 2), UInt8((Int(b0) + Int(b1)) / 2), 255),
                        (0, 0, 0, 0),
                    ]
                }

                for py in 0..<4 {
                    let yy = by * 4 + py
                    if yy >= height { break }
                    let rowBase = yy * width * 4
                    for px in 0..<4 {
                        let xx = bx * 4 + px
                        if xx >= width { break }
                        let i = py * 4 + px
                        let ci = Int((cidx >> UInt32(i * 2)) & 0x3)
                        let (r, g, b, ca) = cols[ci]
                        let a = (fmt == 9) ? ca : alphas[i]
                        let dst = rowBase + xx * 4
                        out[dst] = r
                        out[dst + 1] = g
                        out[dst + 2] = b
                        out[dst + 3] = a
                    }
                }
            }
        }
        return out
    }

    public static func decodeRaw(data: Data, offset: Int, width: Int, height: Int, fmt: UInt32) -> [UInt8]? {
        let n = width * height
        var out = [UInt8](repeating: 0, count: n * 4)
        switch fmt {
        case 0: // A8R8G8B8 (little-endian B, G, R, A)
            guard offset + n * 4 <= data.count else { return nil }
            for i in 0..<n {
                let s = offset + i * 4
                let d = i * 4
                out[d]     = data[s + 2]
                out[d + 1] = data[s + 1]
                out[d + 2] = data[s]
                out[d + 3] = data[s + 3]
            }
            return out
        case 1: // R8G8B8 (B, G, R)
            guard offset + n * 3 <= data.count else { return nil }
            for i in 0..<n {
                let s = offset + i * 3
                let d = i * 4
                out[d]     = data[s + 2]
                out[d + 1] = data[s + 1]
                out[d + 2] = data[s]
                out[d + 3] = 255
            }
            return out
        case 2, 3, 4:
            guard offset + n * 2 <= data.count else { return nil }
            for i in 0..<n {
                let px = readU16LE(data, at: offset + i * 2)
                let d = i * 4
                if fmt == 2 {
                    let (r, g, b) = rgb565ToRGB888(px)
                    out[d] = r; out[d + 1] = g; out[d + 2] = b; out[d + 3] = 255
                } else if fmt == 3 {
                    out[d]     = UInt8((Int((px >> 10) & 0x1F) * 255) / 31)
                    out[d + 1] = UInt8((Int((px >> 5) & 0x1F) * 255) / 31)
                    out[d + 2] = UInt8((Int(px & 0x1F) * 255) / 31)
                    out[d + 3] = (px & 0x8000) != 0 ? 255 : 0
                } else {
                    out[d]     = UInt8(Int((px >> 8) & 0xF) * 17)
                    out[d + 1] = UInt8(Int((px >> 4) & 0xF) * 17)
                    out[d + 2] = UInt8(Int(px & 0xF) * 17)
                    out[d + 3] = UInt8(Int((px >> 12) & 0xF) * 17)
                }
            }
            return out
        default:
            return nil
        }
    }

    public static func encodePNG(width: Int, height: Int, rgba: [UInt8]) -> Data? {
        guard width > 0, height > 0, rgba.count >= width * height * 4 else { return nil }
        let colorSpace = CGColorSpaceCreateDeviceRGB()
        let bitmapInfo = CGBitmapInfo(rawValue: CGImageAlphaInfo.last.rawValue)
        let data = Data(rgba)
        guard let provider = CGDataProvider(data: data as CFData),
              let cgImage = CGImage(
                width: width,
                height: height,
                bitsPerComponent: 8,
                bitsPerPixel: 32,
                bytesPerRow: width * 4,
                space: colorSpace,
                bitmapInfo: bitmapInfo,
                provider: provider,
                decode: nil,
                shouldInterpolate: false,
                intent: .defaultIntent
              ) else {
            return nil
        }
        let mutable = NSMutableData()
        guard let dest = CGImageDestinationCreateWithData(
            mutable as CFMutableData,
            UTType.png.identifier as CFString,
            1,
            nil
        ) else {
            return nil
        }
        CGImageDestinationAddImage(dest, cgImage, nil)
        guard CGImageDestinationFinalize(dest) else { return nil }
        return mutable as Data
    }

    // MARK: - Little-Endian & Byte Search Helpers

    private static func readU16LE(_ data: Data, at offset: Int) -> UInt16 {
        UInt16(data[offset]) | (UInt16(data[offset + 1]) << 8)
    }

    private static func readU32LE(_ data: Data, at offset: Int) -> UInt32 {
        UInt32(data[offset])
            | (UInt32(data[offset + 1]) << 8)
            | (UInt32(data[offset + 2]) << 16)
            | (UInt32(data[offset + 3]) << 24)
    }

    private static func readU64LE(_ data: Data, at offset: Int) -> UInt64 {
        var val: UInt64 = 0
        for i in 0..<8 {
            val |= UInt64(data[offset + i]) << UInt64(i * 8)
        }
        return val
    }

    private static func findBytes(_ needle: [UInt8], in haystack: [UInt8], start: Int, end: Int) -> Int? {
        let nLen = needle.count
        guard nLen > 0, end - start >= nLen else { return nil }
        let first = needle[0]
        let limit = end - nLen
        var i = start
        while i <= limit {
            if haystack[i] == first {
                var matched = true
                for j in 1..<nLen {
                    if haystack[i + j] != needle[j] {
                        matched = false
                        break
                    }
                }
                if matched { return i }
            }
            i += 1
        }
        return nil
    }

    private static func rfindBytes(_ needle: [UInt8], in haystack: [UInt8], start: Int, end: Int) -> Int? {
        let nLen = needle.count
        guard nLen > 0, end - start >= nLen else { return nil }
        let first = needle[0]
        var i = end - nLen
        while i >= start {
            if haystack[i] == first {
                var matched = true
                for j in 1..<nLen {
                    if haystack[i + j] != needle[j] {
                        matched = false
                        break
                    }
                }
                if matched { return i }
            }
            if i == start { break }
            i -= 1
        }
        return nil
    }
}
